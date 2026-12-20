#pragma once

#include <cmath>
#include <cstdint>

// A small seeded generator (xorshift64*), owned by the processor that uses it,
// so that a render with a given seed repeats exactly in tests
// (docs/domain-model.md, "Real-time rules", rule 4). Not for cryptography.

namespace liv::dsp
{
    class Random
    {
    public:
        static constexpr std::uint64_t defaultSeed = 0x9E3779B97F4A7C15ull;

        explicit Random (std::uint64_t seed = defaultSeed) { reseed (seed); }

        // A seed of 0 would stick at 0, so it becomes the default seed.
        void reseed (std::uint64_t seed) { state = seed != 0 ? seed : defaultSeed; }

        std::uint64_t nextBits()
        {
            state ^= state >> 12;
            state ^= state << 25;
            state ^= state >> 27;
            return state * 0x2545F4914F6CDD1Dull;
        }

        // Uniform in [0, 1).
        double uniform() { return static_cast<double> (nextBits() >> 11) * 0x1.0p-53; }

        // Uniform in [-1, 1).
        double bipolar() { return 2.0 * uniform() - 1.0; }

        // Exponentially distributed with the given mean: the gaps between the
        // events of a Poisson process, which is what asynchronous timing is.
        double exponential (double mean) { return -mean * std::log (1.0 - uniform()); }

    private:
        std::uint64_t state {};
    };
}
