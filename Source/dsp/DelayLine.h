#pragma once

#include "Concepts.h"
#include "Units.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

// The delay line, its read positions and the interpolators
// (docs/domain-model.md, "Shared").
//
// Convention: read, then write. Within one sample, read the line at a delay of
// d samples, then write the new sample. A read at d = 1 returns the sample
// written on the previous call, so a plain delay of D samples is
// `y = read (D); write (x);`.

namespace liv::dsp
{
    namespace interpolation
    {
        // Rounds the position down to a whole sample.
        struct None
        {
            static constexpr double minimumDelay = 1.0;
            static constexpr std::size_t extraSamples = 1;

            static float read (std::span<const float> buffer, std::size_t writeIndex, double delaySamples)
            {
                const auto mask = buffer.size() - 1;
                const auto d = static_cast<std::size_t> (delaySamples);
                return buffer[(writeIndex - d) & mask];
            }
        };

        // Straight line between the two neighbouring samples. Cheap; acts as a
        // gentle lowpass that varies with the fraction, which Dattorro notes
        // adds damping to a modulated delay.
        struct Linear
        {
            static constexpr double minimumDelay = 1.0;
            static constexpr std::size_t extraSamples = 2;

            static float read (std::span<const float> buffer, std::size_t writeIndex, double delaySamples)
            {
                const auto mask = buffer.size() - 1;
                const auto whole = static_cast<std::size_t> (delaySamples);
                const auto frac = static_cast<float> (delaySamples - static_cast<double> (whole));
                const auto a = buffer[(writeIndex - whole) & mask];
                const auto b = buffer[(writeIndex - whole - 1) & mask];
                return a + frac * (b - a);
            }
        };

        // Four-point cubic Hermite. Flatter than linear in the passband, used
        // for grains read at other playback rates.
        struct Cubic
        {
            static constexpr double minimumDelay = 2.0;
            static constexpr std::size_t extraSamples = 3;

            static float read (std::span<const float> buffer, std::size_t writeIndex, double delaySamples)
            {
                const auto mask = buffer.size() - 1;
                const auto whole = static_cast<std::size_t> (delaySamples);
                const auto t = static_cast<float> (delaySamples - static_cast<double> (whole));
                const auto xm1 = buffer[(writeIndex - whole + 1) & mask];
                const auto x0  = buffer[(writeIndex - whole) & mask];
                const auto x1  = buffer[(writeIndex - whole - 1) & mask];
                const auto x2  = buffer[(writeIndex - whole - 2) & mask];
                const auto c1 = 0.5f * (x1 - xm1);
                const auto c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
                const auto c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
                return ((c3 * t + c2) * t + c1) * t + x0;
            }
        };
    }

    static_assert (Interpolator<interpolation::None>);
    static_assert (Interpolator<interpolation::Linear>);
    static_assert (Interpolator<interpolation::Cubic>);

    class DelayLine
    {
    public:
        // Allocates. Call from prepare, never from the audio thread.
        void prepare (units::Samples maxDelay)
        {
            const auto needed = static_cast<std::size_t> (std::ceil (maxDelay.value)) + 4;
            std::size_t size = 1;
            while (size < needed)
                size <<= 1;

            buffer.assign (size, 0.0f);
            mask = size - 1;
            writeIndex = 0;
        }

        void reset()
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            writeIndex = 0;
        }

        // The longest delay any interpolator can read without wrapping.
        units::Samples capacity() const { return { static_cast<double> (buffer.size()) - 4.0 }; }

        template <Interpolator I = interpolation::Linear>
        float read (double delaySamples) const
        {
            assert (delaySamples >= I::minimumDelay);
            assert (delaySamples + static_cast<double> (I::extraSamples) <= static_cast<double> (buffer.size()));
            return I::read (buffer, writeIndex, delaySamples);
        }

        void write (float x)
        {
            buffer[writeIndex] = x;
            writeIndex = (writeIndex + 1) & mask;
        }

    private:
        std::vector<float> buffer;
        std::size_t mask = 0;
        std::size_t writeIndex = 0;
    };

    // A read position with a gain, fixed for the life of the processor
    // apart from modulation.
    struct Tap
    {
        units::Samples position;
        units::Gain gain { 1.0f };

        template <Interpolator I = interpolation::Linear>
        float read (const DelayLine& line) const { return gain.value * line.read<I> (position.value); }
    };
}
