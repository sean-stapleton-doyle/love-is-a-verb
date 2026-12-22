#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Units.h"

#include <cmath>

// A pitch shifter of its own (docs/ambient.md, "Shimmer"): two read heads
// half a window apart, moving through the last window of the input at the
// shifted speed and crossfaded with weights that add to 1, so its output is
// never louder than its loudest input. The grains' taps shift the same way
// (MultitapDelay.h), after Mutable Instruments Beads.

namespace liv::dsp
{
    class PitchShifter
    {
    public:
        PitchShifter() = default;
        explicit PitchShifter (units::Seconds windowLength) : length (windowLength) {}

        void prepare (const ProcessContext& c)
        {
            window = units::toSamples (length, units::Hertz { c.sampleRate }).value;
            line.prepare (units::Samples { window + Read::minimumDelay + static_cast<double> (Read::extraSamples) });
            reset();
        }

        void reset()
        {
            line.reset();
            phase = 0.0;
        }

        // The heads carry on from where they are, so a new pitch doesn't click.
        void setPitch (double semitones) { speed = std::exp2 (semitones / 12.0); }

        float process (float x)
        {
            const auto other = phase < 0.5 ? phase + 0.5 : phase - 0.5;
            const auto weight = static_cast<float> (1.0 - std::abs (2.0 * phase - 1.0));
            const auto a = line.read<Read> (Read::minimumDelay + phase * window);
            const auto b = line.read<Read> (Read::minimumDelay + other * window);
            line.write (x);

            phase += (1.0 - speed) / window;
            phase -= std::floor (phase);
            return weight * a + (1.0f - weight) * b;
        }

    private:
        using Read = interpolation::Cubic;

        units::Seconds length { 0.12 };
        DelayLine line;
        double window = 5760.0, speed = 1.0, phase = 0.0;
    };

    static_assert (SampleProcessor<PitchShifter>);
}
