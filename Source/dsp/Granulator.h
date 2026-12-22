#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Envelopes.h"
#include "Grains.h"
#include "Saturation.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

// The granulator (docs/domain-model.md, "The granulator"; docs/grains.md):
//
//   mono input -> History (delay line)
//   History -> Cloud (grains) -> mono sum -> DC blocker
//   blended with the mono input by Grain amount -> the plate's predelay
//
// At Grain amount 0 the input passes through untouched, so the plugin is
// bit-identical to the plate alone.

namespace liv::dsp
{
    // The cloud's fixed capacity: 200 grains/s at 200 ms is a fill factor of
    // 40, so 128 leaves room for the bursts of asynchronous timing.
    inline constexpr std::size_t cloudCapacity = 128;

    struct GranulatorDescription
    {
        units::Seconds history;    // how much input the grains can reach back into
        units::Hertz dcCutoff;     // the DC blocker after the cloud
        EnvelopeShapes envelopes;  // the settings of each envelope shape
        float largestFeedbackGain = 1.5f;   // the gain per pass at Feedback 1
        float feedbackKnee = 0.5f;          // the soft limit on the feedback: where it starts to bend
        float feedbackCeiling = 1.0f;       // and the level it never passes
        units::Seconds feedbackRelease;     // how fast its gain comes back
    };

    // The parameter ranges the description must cover (docs/grains.md,
    // "Ranges and defaults").
    inline constexpr struct
    {
        units::Seconds longestPosition { 6.0 };
        units::Seconds longestPositionSpray { 2.0 };
        units::Seconds shortestDuration { 0.005 };
        units::Seconds longestDuration { 2.0 };
        double widestPitch = 24.0;   // semitones, pitch plus pitch spray
    } granulatorLimits;

    // True when a history this long reaches as far as the settings ask: the
    // furthest source position with the longest grain read backwards at the
    // original pitch, which falls 2 x its duration further behind as it plays
    // (docs/grains.md, "Longer grains and reach"). It also covers a grain at
    // the lowest forward rate falling behind, and the highest rate needing
    // (r - 1) x duration of history to read from. Rarer grains, such as long
    // ones reversed at four times speed, are moved closer by the emitter.
    constexpr bool isValid (const GranulatorDescription& d)
    {
        const auto& lim = granulatorLimits;
        // 2^(±24/12): the lowest and highest playback rates.
        const auto lowestRate = 0.25, highestRate = 4.0;
        const auto reach = lim.longestPosition.value + lim.longestPositionSpray.value;
        const auto furthest = reach + lim.longestDuration.value * std::max (1.0 - lowestRate, 1.0 - (-1.0));
        const auto fastest = lim.longestDuration.value * (highestRate - 1.0);

        const auto& e = d.envelopes;
        return d.history.value >= furthest
            && d.history.value >= fastest
            && d.dcCutoff.value > 0.0 && d.dcCutoff.value <= 100.0
            && e.gaussian.width > 0.0f && e.gaussian.width <= 0.5f
            && e.tukey.taper > 0.0f && e.tukey.taper <= 1.0f
            && e.expodec.attack > 0.0f && e.expodec.attack < 0.5f
            && e.expodec.rate > 0.0f
            && d.largestFeedbackGain > 0.0f
            && d.feedbackKnee > 0.0f && d.feedbackKnee < d.feedbackCeiling
            && d.feedbackRelease.value > 0.0;
    }

    class Granulator
    {
    public:
        explicit Granulator (const GranulatorDescription& d)
            : desc (d), cloud (d.envelopes), dcBlocker (d.dcCutoff), dcBlockerRight (d.dcCutoff)
        {
            // Each envelope's RMS: the share of a grain's power a pass keeps.
            for (std::size_t i = 0; i < envelopeShapeCount; ++i)
            {
                const auto table = tableFor (static_cast<EnvelopeShape> (i), d.envelopes);
                constexpr int points = 1024;
                auto sum = 0.0;
                for (int k = 0; k <= points; ++k)
                    sum += std::pow (static_cast<double> (table.at (static_cast<float> (k) / points)), 2.0);
                envelopeRms[i] = std::sqrt (sum / (points + 1));
            }
        }

        // Allocates the history: not on the audio thread.
        void prepare (const ProcessContext& c)
        {
            history.prepare (units::toSamples (desc.history, units::Hertz { c.sampleRate }));
            emitter.prepare (c, history.capacity());
            dcBlocker.prepare (c);
            dcBlockerRight.prepare (c);
            limiter.prepare (c.sampleRate, desc.feedbackRelease.value);
            recordFade = static_cast<float> (1.0 / (0.01 * c.sampleRate));
            limiter.setShape (desc.feedbackKnee, desc.feedbackCeiling);
            reset();
        }

        void reset (std::uint64_t seed = Random::defaultSeed)
        {
            history.reset();
            emitter.reset (seed);
            cloud.reset();
            dcBlocker.reset();
            dcBlockerRight.reset();
            limiter.reset();
            recordLevel = frozen ? 0.0f : 1.0f;
        }

        // Freeze (docs/grains.md, "Freeze"): the recording fades to silence
        // over 10 ms, then the write head stops, so positions are measured
        // from the moment of freezing. Off, the head starts again and the
        // recording fades in from silence. Both sides of the seam are
        // silent, so a grain reading across it doesn't click.
        void setFreeze (bool freeze) { frozen = freeze; }
        bool isFrozen() const { return frozen; }

        // While muted, the recording fades to silence but the head keeps
        // moving. The processor mutes it around an Order change, which can
        // change what the history records, so that the seam between the two
        // sources is silent (docs/grains.md, "Order changes").
        void setMuted (bool mute) { muted = mute; }

        // Grain feedback, 0..1 (docs/grains.md, "Feedback"); the caller
        // smooths it.
        void setFeedback (float f) { feedback = std::clamp (f, 0.0f, 1.0f); }

        // Once per block. Only changes numbers.
        void set (const EmitterSettings& s)
        {
            emitter.set (s);

            // Grains overlap fill-factor times on average and are
            // uncorrelated, so their sum grows with its square root. The
            // square root of 2 undoes the equal-power pan's 3 dB at the centre.
            // A full cloud drops new grains, so no more than its capacity
            // overlap.
            const auto fill = std::min (s.density.value * s.duration.value, static_cast<double> (cloudCapacity));
            cloudGain = static_cast<float> (std::numbers::sqrt2 / std::sqrt (std::max (1.0, fill)));

            // A pass through the cloud keeps the envelope's RMS of the
            // signal, and the mono sum of a grain panned at angle a keeps
            // (cos a + sin a) / sqrt 2 of it; over a uniform pan spray p its
            // mean power is (1 + sinc (p pi / 2)) / 2. Feedback is scaled up
            // by both, so that the mean gain per pass is the same whatever
            // the shape and spray: largestFeedbackGain at Feedback 1. Above 1
            // the soft limit holds the level. A few random grains a pass make
            // the typical level fall even where the mean holds, so 1 per pass
            // isn't enough to sustain (docs/grains.md, "Feedback").
            const auto half = static_cast<double> (std::clamp (s.panSpray, 0.0f, 1.0f)) * std::numbers::pi / 2.0;
            const auto panPower = half > 1.0e-6 ? 0.5 * (1.0 + std::sin (half) / half) : 1.0;
            const auto keeps = envelopeRms[static_cast<std::size_t> (s.shape)] * std::sqrt (panPower);
            feedbackScale = static_cast<float> (static_cast<double> (desc.largestFeedbackGain) / std::max (keeps, 0.05));
        }

        // One sample of a mono input. amount is Grain amount, 0..1; the
        // caller smooths it. The average of processStereo's outputs.
        float process (float mono, float amount)
        {
            float left = 0.0f, right = 0.0f;
            processStereo (mono, mono, amount, left, right);
            return 0.5f * (left + right);
        }

        // One sample of a stereo input (docs/gerzon.md, "Stereo input"). The
        // history records the mono sum; each channel gets the cloud's own
        // side, with its pan spray. A DC blocker per channel: as the blocker
        // is linear, the average of the two is the blocked average, so the
        // mono modes hear what they heard before.
        void processStereo (float inLeft, float inRight, float amount, float& outLeft, float& outRight)
        {
            float wetLeft = 0.0f, wetRight = 0.0f;
            processCloud (inLeft, inRight, amount > 0.0f, wetLeft, wetRight);

            if (amount <= 0.0f)
            {
                outLeft = inLeft;
                outRight = inRight;
                return;
            }
            outLeft = (1.0f - amount) * inLeft + amount * wetLeft;
            outRight = (1.0f - amount) * inRight + amount * wetRight;
        }

        // One sample of the cloud alone, for a caller that blends it itself
        // (docs/grains.md, "Signal flow"). The history records the source's
        // mono sum, plus the limited feedback while on; while off no grain
        // is born, the live ones finish, and only the source is recorded.
        void processCloud (float sourceLeft, float sourceRight, bool on, float& cloudLeft, float& cloudRight)
        {
            // Whether this sample is recorded decides how far the head moves,
            // which the grains' reads must follow.
            recordLevel = frozen || muted ? std::max (0.0f, recordLevel - recordFade) : std::min (1.0f, recordLevel + recordFade);
            const auto records = ! (frozen && recordLevel <= 0.0f);
            const auto headStep = records ? 1.0 : 0.0;
            emitter.setHeadStep (headStep);

            if (on)
            {
                GrainSpec spec;
                if (emitter.next (spec))
                    cloud.spawn (spec);
            }

            // Read, then write: the feedback is this sample's cloud, which
            // read the history at least the interpolator's minimum delay back.
            float left = 0.0f, right = 0.0f;
            cloud.process (history, left, right, headStep);
            cloudLeft = cloudGain * dcBlocker.process (left);
            cloudRight = cloudGain * dcBlockerRight.process (right);

            if (! records)
                return;

            auto record = 0.5f * (sourceLeft + sourceRight);
            if (on && feedback > 0.0f)
                record += limiter.process (feedback * feedbackScale * 0.5f * (cloudLeft + cloudRight));
            history.write (recordLevel * record);
        }

        std::size_t liveGrains() const { return cloud.liveCount(); }
        const DelayLine& historyLine() const { return history; }
        std::uint64_t droppedGrains() const { return cloud.dropped(); }
        std::uint64_t refusedGrains() const { return emitter.refused(); }

        const GranulatorDescription& description() const { return desc; }

    private:
        GranulatorDescription desc;
        DelayLine history;
        Emitter<> emitter;
        Cloud<cloudCapacity> cloud;
        DcBlocker dcBlocker;        // the left channel
        DcBlocker dcBlockerRight;
        float cloudGain = 1.0f;
        SoftLimiter limiter;        // on the feedback
        float feedback = 0.0f;
        float feedbackScale = 1.0f; // makes Feedback the gain per pass
        bool frozen = false;
        bool muted = false;
        float recordLevel = 1.0f;   // fades the recording in and out around Freeze
        float recordFade = 1.0f / 480.0f;
        std::array<double, envelopeShapeCount> envelopeRms {};
    };
}
