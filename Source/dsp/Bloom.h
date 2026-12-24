#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Random.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// The swell (docs/ambient.md, "Bloom"), one side of it: four allpasses, then
// a delay line read by 48 taps whose gains rise in a straight line. The
// gains' squares add to 1, so its length doesn't change the level.

namespace liv::dsp
{
    inline constexpr std::size_t bloomTaps = 48;
    inline constexpr std::size_t bloomStages = 4;

    struct BloomDescription
    {
        std::array<units::Seconds, bloomStages> diffusion;
        units::Coefficient coefficient;
        units::Seconds longest;       // swell
        std::uint64_t seed;           // of the taps' signs and jitter
    };

    class Bloom
    {
    public:
        explicit Bloom (const BloomDescription& d) : desc (d)
        {
            for (std::size_t i = 0; i < bloomStages; ++i)
                stages[i] = Allpass<> { { d.diffusion[i], d.coefficient } };

            // Fixed for good: where each tap sits in its own slot, and its sign.
            Random random { d.seed };
            for (std::size_t i = 0; i < bloomTaps; ++i)
            {
                jitter[i] = i + 1 < bloomTaps ? 0.8 * random.uniform() : 0.0;   // the last ends the swell
                signs[i] = random.uniform() < 0.5 ? -1.0f : 1.0f;
            }
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            for (auto& s : stages)
                s.prepare (c);
            line.prepare (units::toSamples (desc.longest, units::Hertz { sampleRate }) + units::Samples { 4.0 });
            fadeStep = static_cast<float> (1.0 / (0.1 * sampleRate));
            reset();
        }

        void reset()
        {
            for (auto& s : stages)
                s.reset();
            written = 0.0;   // clearing the line would take too long: what is older is never read
            current = tapsFor (wanted);
            fade = 1.0f;
        }

        // How long the taps take to reach their loudest. The old taps fade to
        // the new over 100 ms; a change during a fade waits for its end.
        void setLength (units::Seconds t) { wanted = std::clamp (t.value, 0.0, desc.longest.value); }

        float process (float x)
        {
            if (fade >= 1.0f && std::abs (wanted - current.length) > 1.0e-4)
            {
                old = current;
                current = tapsFor (wanted);
                fade = 0.0f;
            }

            for (auto& s : stages)
                x = s.process (x);
            line.write (x);   // write, then read: a tap at 1 is the sample itself
            written += 1.0;

            auto y = sum (current);
            if (fade < 1.0f)
            {
                fade = std::min (1.0f, fade + fadeStep);
                const auto before = sum (old);
                y = before + fade * (y - before);
            }
            return y;
        }

    private:
        struct Taps
        {
            double length = 0.0;
            std::size_t count = 1;
            std::array<double, bloomTaps> at {};
            std::array<float, bloomTaps> gain {};
        };

        Taps tapsFor (double seconds) const
        {
            Taps t;
            t.length = seconds;
            if (seconds < 0.02)   // at once
            {
                t.at[0] = 1.0;
                t.gain[0] = 1.0f;
                return t;
            }

            t.count = bloomTaps;
            auto power = 0.0;
            for (std::size_t i = 0; i < bloomTaps; ++i)
            {
                const auto along = (static_cast<double> (i + 1) - jitter[i]) / static_cast<double> (bloomTaps);
                t.at[i] = 1.0 + std::round (along * seconds * sampleRate);
                t.gain[i] = signs[i] * static_cast<float> (along);
                power += along * along;
            }
            for (auto& g : t.gain)
                g *= static_cast<float> (1.0 / std::sqrt (power));
            return t;
        }

        float sum (const Taps& t) const
        {
            auto y = 0.0f;
            for (std::size_t i = 0; i < t.count && t.at[i] <= written; ++i)   // in order of age
                y += t.gain[i] * line.read<interpolation::None> (t.at[i]);
            return y;
        }

        BloomDescription desc;
        std::array<Allpass<>, bloomStages> stages;
        std::array<double, bloomTaps> jitter {};
        std::array<float, bloomTaps> signs {};
        DelayLine line;
        double sampleRate = 48000.0, wanted = 0.0, written = 0.0;
        Taps current, old;
        float fade = 1.0f, fadeStep = 1.0f / 4800.0f;
    };

    static_assert (SampleProcessor<Bloom>);
}
