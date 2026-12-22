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

        // Six-point Lagrange. It never gains at any frequency, and loses a
        // tenth of what Cubic does at 5 kHz: for tails that pass through it
        // hundreds of times (docs/ambient.md, "Tank").
        struct Lagrange6
        {
            static constexpr double minimumDelay = 3.0;
            static constexpr std::size_t extraSamples = 4;

            static float read (std::span<const float> buffer, std::size_t writeIndex, double delaySamples)
            {
                const auto mask = buffer.size() - 1;
                const auto whole = static_cast<std::size_t> (delaySamples);
                const auto t = static_cast<float> (delaySamples - static_cast<double> (whole));
                const auto first = writeIndex - whole + 2;
                const auto x = [&] (std::size_t i) { return buffer[(first - i) & mask]; };   // positions -2 .. 3

                const auto a = t + 2.0f, b = t + 1.0f, d = t - 1.0f, e = t - 2.0f, f = t - 3.0f;
                const auto ab = a * b, ef = e * f, td = t * d;
                return b * td * ef * (-1.0f / 120.0f) * x (0)
                     + a * td * ef * (1.0f / 24.0f) * x (1)
                     + ab * d * ef * (-1.0f / 12.0f) * x (2)
                     + ab * t * ef * (1.0f / 12.0f) * x (3)
                     + ab * td * f * (-1.0f / 24.0f) * x (4)
                     + ab * td * e * (1.0f / 120.0f) * x (5);
            }
        };
    }

    static_assert (Interpolator<interpolation::Lagrange6>);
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
