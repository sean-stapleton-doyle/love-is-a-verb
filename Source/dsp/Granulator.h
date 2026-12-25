#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Grains.h"
#include "History.h"
#include "MultitapDelay.h"
#include "Saturation.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

// The granulator (docs/domain-model.md, "The granulator"; docs/grains.md;
// docs/grain-wash.md; docs/clouds-rings-beads.md):
//
//   source L, R + limited feedback -> History, one a side
//   History -> the engine, Cloud (grains) or Taps -> DC blocker -> diffuser
//           -> the cloud
//   the cloud -> Tone (low-pass) -> soft limit -> the feedback
//   the cloud, blended with the source by Grain amount
//
// At Grain amount 0 the input passes through untouched.

namespace liv::dsp
{
    // The cloud's fixed capacity: 200 grains/s at 200 ms is a fill factor of
    // 40, so 128 leaves room for the bursts of asynchronous timing.
    inline constexpr std::size_t cloudCapacity = 128;

    // What reads the history.
    enum class Engine { cloud, taps };

    struct GranulatorDescription
    {
        units::Seconds history;    // how much input the grains can reach back into
        units::Hertz dcCutoff;     // the DC blocker after the cloud
        float largestFeedbackGain = 1.5f;   // the gain per pass at Feedback 1
        float feedbackKnee = 0.5f;          // the soft limit on the feedback: where it starts to bend
        float feedbackCeiling = 1.0f;       // and the level it never passes
        units::Seconds feedbackRelease;     // how fast its gain comes back
        std::array<units::Seconds, 4> diffusionLeft;    // the diffuser's allpasses, a side each
        std::array<units::Seconds, 4> diffusionRight;
        units::Coefficient diffusionCoefficient;
    };

    // The parameter ranges the description must cover (docs/grains.md,
    // "Ranges and defaults").
    inline constexpr struct
    {
        units::Seconds longestPosition { 60.0 };          // the longest Buffer (docs/buffer-and-sync.md)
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

        return d.history.value >= furthest
            && d.history.value >= fastest
            && d.dcCutoff.value > 0.0 && d.dcCutoff.value <= 100.0
            && d.largestFeedbackGain > 0.0f
            && d.feedbackKnee > 0.0f && d.feedbackKnee < d.feedbackCeiling
            && d.feedbackRelease.value > 0.0
            && std::ranges::all_of (d.diffusionLeft, [] (units::Seconds t) { return t.value > 0.0; })
            && std::ranges::all_of (d.diffusionRight, [] (units::Seconds t) { return t.value > 0.0; })
            && d.diffusionCoefficient.value > 0.0f && d.diffusionCoefficient.value < 1.0f;
    }

    class Granulator
    {
    public:
        explicit Granulator (const GranulatorDescription& d)
            : desc (d), dcBlocker (d.dcCutoff), dcBlockerRight (d.dcCutoff)
        {
            for (std::size_t i = 0; i < diffuserLeft.size(); ++i)
            {
                diffuserLeft[i] = Allpass<> { { d.diffusionLeft[i], d.diffusionCoefficient } };
                diffuserRight[i] = Allpass<> { { d.diffusionRight[i], d.diffusionCoefficient } };
            }
        }

        // Allocates the history: not on the audio thread.
        void prepare (const ProcessContext& c)
        {
            history.prepare (units::toSamples (desc.history, units::Hertz { c.sampleRate }));
            historyRight.prepare (units::toSamples (desc.history, units::Hertz { c.sampleRate }));
            emitter.prepare (c, history.capacity());
            taps.prepare (c, history.capacity());
            dcBlocker.prepare (c);
            dcBlockerRight.prepare (c);
            limiter.prepare (c.sampleRate, desc.feedbackRelease.value);
            recordFade = static_cast<float> (1.0 / (0.01 * c.sampleRate));
            controlStep = static_cast<float> (1.0 / (0.02 * c.sampleRate));
            for (auto* side : { &diffuserLeft, &diffuserRight })
                for (auto& stage : *side)
                    stage.prepare (c);
            toneLeft.prepare (c);
            toneRight.prepare (c);
            limiter.setShape (desc.feedbackKnee, desc.feedbackCeiling);
            reset();
        }

        void reset (std::uint64_t seed = Random::defaultSeed)
        {
            history.reset();
            historyRight.reset();
            emitter.reset (seed);
            cloud.reset();
            taps.reset();
            tapsLevel = 0.0f;
            dcBlocker.reset();
            dcBlockerRight.reset();
            limiter.reset();
            for (auto* side : { &diffuserLeft, &diffuserRight })
                for (auto& stage : *side)
                    stage.reset();
            toneLeft.reset();
            toneRight.reset();
            recordLevel = frozen ? 0.0f : 1.0f;
            freezeLevel = frozen ? 1.0f : 0.0f;
            diffusion = wantedDiffusion;
            sendFeedback = feedback;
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

        // The cutoff of the low-pass on the feedback (docs/grain-wash.md,
        // "Tone"). 20 kHz and above leaves the feedback unfiltered.
        void setTone (units::Hertz cutoff)
        {
            toneLeft.setCutoff (cutoff);
            toneRight.setCutoff (cutoff);
        }

        // The share of the cloud that goes through the diffuser, 0..1
        // (docs/grain-wash.md, "Diffusion"). It moves there over up to 20 ms.
        void setDiffusion (float d) { wantedDiffusion = std::clamp (d, 0.0f, 1.0f); }

        // The share of the cloud the caller sends into the algorithm while the
        // history is frozen: Feedback, faded with Freeze over 10 ms
        // (docs/grain-wash.md, "Freeze send"). It ignores setMuted.
        float freezeSend() const { return freezeLevel * sendFeedback; }

        // The host's tempo and position; before set, once per block.
        void setTransport (const Transport& t) { emitter.setTransport (t); }

        // What reads the history (docs/clouds-rings-beads.md, "Taps"). The
        // taps fade in and out over 20 ms; a cloud that is left gives no new
        // grains and its live ones finish.
        void setEngine (Engine e) { engine = e; }

        void setTaps (const TapSettings& s)
        {
            taps.set (s);
            tapsFeedbackScale = static_cast<float> (static_cast<double> (desc.largestFeedbackGain) / std::max (taps.gainPerPass(), 0.05));
        }

        // Once per block. Only changes numbers.
        void set (const EmitterSettings& s)
        {
            emitter.set (s);

            // Grains overlap fill-factor times on average and are
            // uncorrelated, so their sum grows with its square root. A
            // centred grain reads each side at full level, so a centred
            // grain of a mono source is as loud as the source. A full cloud
            // drops new grains, so no more than its capacity overlap.
            const auto fill = std::min (emitter.fill(), static_cast<double> (cloudCapacity));
            cloudGain = static_cast<float> (1.0 / std::sqrt (std::max (1.0, fill)));

            // A pass through the cloud keeps the envelope's RMS of the
            // signal, and the pan's crossfeed adds to it. Feedback is scaled
            // by both, so the mean gain per pass is the same whatever the
            // shape and spray: largestFeedbackGain at Feedback 1. Above 1 the
            // soft limit holds the level. A few random grains a pass make the
            // typical level fall even where the mean holds, so 1 per pass
            // isn't enough to sustain (docs/grains.md, "Feedback").
            const auto keeps = emitter.grainEnvelope().rms() * std::sqrt (panPowerPerPass (emitter.panSpray()));
            feedbackScale = static_cast<float> (static_cast<double> (desc.largestFeedbackGain) / std::max (keeps, 0.05));
        }

        // The power a pass around the loop keeps, from the pan alone. A pan
        // with gains s and k (Grains.h) turns the two sides' total power P
        // and their correlation C into P + 2 s C and k C + s k P / 2. Over a
        // uniform spray the means of s, k and s k make that a 2 x 2 matrix.
        // Its larger eigenvalue is the gain the loop settles to, whether the
        // source was mono or wide.
        static double panPowerPerPass (float panSpray)
        {
            const auto h = static_cast<double> (std::clamp (panSpray, 0.0f, 1.0f)) * std::numbers::pi / 2.0;
            if (h < 1.0e-6)
                return 1.0;
            const auto s = (1.0 - std::cos (h)) / h;
            const auto k = std::sin (h) / h;
            const auto sk = std::sin (h) * std::sin (h) / (2.0 * h);
            return 0.5 * (1.0 + k + std::sqrt ((1.0 - k) * (1.0 - k) + 4.0 * s * sk));
        }

        // One sample of a mono input. amount is Grain amount, 0..1; the
        // caller smooths it. The average of processStereo's outputs.
        float process (float mono, float amount)
        {
            float left = 0.0f, right = 0.0f;
            processStereo (mono, mono, amount, left, right);
            return 0.5f * (left + right);
        }

        // One sample of a stereo input (docs/gerzon.md, "Stereo input";
        // docs/grain-wash.md, "Stereo history"). The history records each
        // side; each channel gets the cloud's own side.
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
        // (docs/grains.md, "Signal flow"). Each side of the history records
        // its side of the source, plus the limited feedback while on; while
        // off no grain is born, the live ones finish, and only the source is
        // recorded.
        void processCloud (float sourceLeft, float sourceRight, bool on, float& cloudLeft, float& cloudRight)
        {
            // Whether this sample is recorded decides how far the head moves,
            // which the grains' reads must follow.
            recordLevel = frozen || muted ? std::max (0.0f, recordLevel - recordFade) : std::min (1.0f, recordLevel + recordFade);
            freezeLevel = approach (freezeLevel, frozen ? 1.0f : 0.0f, recordFade);
            sendFeedback = approach (sendFeedback, feedback, controlStep);
            diffusion = approach (diffusion, wantedDiffusion, controlStep);
            const auto records = ! (frozen && recordLevel <= 0.0f);
            const auto headStep = records ? 1.0 : 0.0;
            emitter.setHeadStep (headStep);

            if (on && engine == Engine::cloud)
            {
                GrainSpec spec;
                if (emitter.next (spec))
                    cloud.spawn (spec);
            }
            else
            {
                emitter.rest();
            }

            // Read, then write: the feedback is this sample's cloud, which
            // read the history at least the interpolator's minimum delay back.
            float left = 0.0f, right = 0.0f;
            cloud.process (history, historyRight, left, right, headStep);
            left *= cloudGain;
            right *= cloudGain;

            const auto wantsTaps = on && engine == Engine::taps;
            if (wantsTaps && tapsLevel <= 0.0f)
                taps.reset();
            tapsLevel = approach (tapsLevel, wantsTaps ? 1.0f : 0.0f, controlStep);
            if (tapsLevel > 0.0f)
            {
                float tapLeft = 0.0f, tapRight = 0.0f;
                taps.process (history, historyRight, tapLeft, tapRight, headStep);
                left += tapsLevel * tapLeft;
                right += tapsLevel * tapRight;
            }

            cloudLeft = diffuse (diffuserLeft, dcBlocker.process (left));
            cloudRight = diffuse (diffuserRight, dcBlockerRight.process (right));

            if (! records)
                return;

            auto recordLeft = sourceLeft, recordRight = sourceRight;
            if (on && feedback > 0.0f)
            {
                const auto gain = feedback * (feedbackScale + tapsLevel * (tapsFeedbackScale - feedbackScale));
                auto backLeft = gain * filtered (toneLeft, cloudLeft);
                auto backRight = gain * filtered (toneRight, cloudRight);
                limiter.processStereo (backLeft, backRight);
                recordLeft += backLeft;
                recordRight += backRight;
            }
            history.write (recordLevel * recordLeft);
            historyRight.write (recordLevel * recordRight);
        }

        std::size_t liveGrains() const { return cloud.liveCount(); }
        // 0 the left side, 1 the right.
        const History& historyLine (int side = 0) const { return side == 0 ? history : historyRight; }
        std::uint64_t droppedGrains() const { return cloud.dropped(); }
        std::uint64_t refusedGrains() const { return emitter.refused(); }

        const GranulatorDescription& description() const { return desc; }

    private:
        using Diffuser = std::array<Allpass<>, 4>;

        static float approach (float from, float to, float step)
        {
            return from < to ? std::min (to, from + step) : std::max (to, from - step);
        }

        // The allpasses run even at Diffusion 0, so turning it up doesn't
        // start from silence; at 0 the signal itself is untouched.
        float diffuse (Diffuser& stages, float x) const
        {
            auto y = x;
            for (auto& stage : stages)
                y = stage.process (y);
            return diffusion > 0.0f ? x + diffusion * (y - x) : x;
        }

        // At the top of Tone the feedback is the cloud's own samples:
        // state + (x - state) would round.
        static float filtered (OnePoleLowpass& tone, float x)
        {
            const auto y = tone.process (x);
            return tone.coefficient() >= 1.0f ? x : y;
        }

        GranulatorDescription desc;
        History history;            // the left side
        History historyRight;
        Emitter<> emitter;
        Cloud<cloudCapacity> cloud;
        Engine engine = Engine::cloud;
        MultitapDelay taps;
        float tapsLevel = 0.0f;     // fades the taps in and out
        float tapsFeedbackScale = 1.0f;
        DcBlocker dcBlocker;        // the left channel
        DcBlocker dcBlockerRight;
        float cloudGain = 1.0f;
        SoftLimiter limiter;        // on the feedback
        Diffuser diffuserLeft, diffuserRight;
        OnePoleLowpass toneLeft, toneRight;     // in the feedback only
        float diffusion = 0.0f, wantedDiffusion = 0.0f;
        float controlStep = 1.0f / 960.0f;      // a control's move a sample: 20 ms end to end
        float freezeLevel = 0.0f;               // 0 recording .. 1 frozen, over 10 ms
        float sendFeedback = 0.0f;              // Feedback, ramped for the Freeze send
        float feedback = 0.0f;
        float feedbackScale = 1.0f; // makes Feedback the gain per pass
        bool frozen = false;
        bool muted = false;
        float recordLevel = 1.0f;   // fades the recording in and out around Freeze
        float recordFade = 1.0f / 480.0f;
    };
}
