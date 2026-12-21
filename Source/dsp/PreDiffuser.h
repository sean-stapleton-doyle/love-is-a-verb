#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Envelopes.h"
#include "Grains.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

// The granular pre-diffuser (docs/domain-model.md, "The granular
// pre-diffuser"):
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

    struct PreDiffuserDescription
    {
        units::Seconds history;    // how much input the grains can reach back into
        units::Hertz dcCutoff;     // the DC blocker after the cloud
        EnvelopeShapes envelopes;  // the settings of each envelope shape
    };

    // The parameter ranges the description must cover (docs/domain-model.md,
    // "Description and parameters").
    inline constexpr struct
    {
        units::Seconds longestPosition { 1.0 };
        units::Seconds longestPositionSpray { 1.0 };
        units::Seconds shortestDuration { 0.005 };
        units::Seconds longestDuration { 0.2 };
        double widestPitch = 24.0;   // semitones, pitch plus pitch spray
    } preDiffuserLimits;

    // True when a history this long lets every setting in range be played
    // as set: the furthest source position, with a grain at the lowest rate
    // falling further behind as it plays, and the highest rate needing
    // (r - 1) x duration of history to read from.
    constexpr bool isValid (const PreDiffuserDescription& d)
    {
        const auto& lim = preDiffuserLimits;
        // 2^(±24/12): the lowest and highest playback rates.
        const auto lowestRate = 0.25, highestRate = 4.0;
        const auto furthest = lim.longestPosition.value + lim.longestPositionSpray.value
                            + lim.longestDuration.value * (1.0 - lowestRate);
        const auto fastest = lim.longestDuration.value * (highestRate - 1.0);

        const auto& e = d.envelopes;
        return d.history.value >= furthest
            && d.history.value >= fastest
            && d.dcCutoff.value > 0.0 && d.dcCutoff.value <= 100.0
            && e.gaussian.width > 0.0f && e.gaussian.width <= 0.5f
            && e.tukey.taper > 0.0f && e.tukey.taper <= 1.0f
            && e.expodec.attack > 0.0f && e.expodec.attack < 0.5f
            && e.expodec.rate > 0.0f;
    }

    class PreDiffuser
    {
    public:
        explicit PreDiffuser (const PreDiffuserDescription& d)
            : desc (d), cloud (d.envelopes), dcBlocker (d.dcCutoff), dcBlockerRight (d.dcCutoff) {}

        // Allocates the history: not on the audio thread.
        void prepare (const ProcessContext& c)
        {
            history.prepare (units::toSamples (desc.history, units::Hertz { c.sampleRate }));
            emitter.prepare (c, history.capacity());
            dcBlocker.prepare (c);
            dcBlockerRight.prepare (c);
            reset();
        }

        void reset (std::uint64_t seed = Random::defaultSeed)
        {
            history.reset();
            emitter.reset (seed);
            cloud.reset();
            dcBlocker.reset();
            dcBlockerRight.reset();
        }

        // Once per block. Only changes numbers.
        void set (const EmitterSettings& s)
        {
            emitter.set (s);

            // Grains overlap fill-factor times on average and are
            // uncorrelated, so their sum grows with its square root. The
            // square root of 2 undoes the equal-power pan's 3 dB at the centre.
            const auto fill = s.density.value * s.duration.value;
            cloudGain = static_cast<float> (std::numbers::sqrt2 / std::sqrt (std::max (1.0, fill)));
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
            if (amount > 0.0f)
            {
                GrainSpec spec;
                if (emitter.next (spec))
                    cloud.spawn (spec);
            }

            // Read, then write.
            float left = 0.0f, right = 0.0f;
            cloud.process (history, left, right);
            history.write (0.5f * (inLeft + inRight));
            const auto wetLeft = cloudGain * dcBlocker.process (left);
            const auto wetRight = cloudGain * dcBlockerRight.process (right);

            if (amount <= 0.0f)
            {
                outLeft = inLeft;
                outRight = inRight;
                return;
            }
            outLeft = (1.0f - amount) * inLeft + amount * wetLeft;
            outRight = (1.0f - amount) * inRight + amount * wetRight;
        }

        std::size_t liveGrains() const { return cloud.liveCount(); }
        std::uint64_t droppedGrains() const { return cloud.dropped(); }
        std::uint64_t refusedGrains() const { return emitter.refused(); }

        const PreDiffuserDescription& description() const { return desc; }

    private:
        PreDiffuserDescription desc;
        DelayLine history;
        Emitter<> emitter;
        Cloud<cloudCapacity> cloud;
        DcBlocker dcBlocker;        // the left channel
        DcBlocker dcBlockerRight;
        float cloudGain = 1.0f;
    };
}
