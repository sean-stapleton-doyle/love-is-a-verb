#pragma once

#include "DelayLine.h"
#include "Filters.h"
#include "Random.h"
#include "Units.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

// The parametric spring reverb (docs/tape-echo.md, "The springs"), after
// Välimäki, Parker and Abel 2010 as summarised in
// docs/Space_Echo_Design_Research.md, "Spring reverb": a low loop of
// stretched allpasses and a lowpass at the transition frequency, and a
// high loop of plain allpasses, each with a delay and a loop gain.

namespace liv::dsp
{
    struct SpringDescription
    {
        units::Hertz transition;        // F_C: where the low loop's echoes are most delayed
        units::Seconds echoPeriod;      // the low loop's period: delay plus the chain's delay at DC
        units::Seconds decay;           // T60 of both loops
        int lowChain = 100;             // stretched allpasses in the low loop
        int highChain = 200;            // plain allpasses in the high loop
        float lowCoefficient = 0.6f;
        float highCoefficient = -0.6f;
        double highPeriodRatio = 0.5;   // the high loop's period over the low loop's
        float highLevel = 0.25f;        // the high loop's output, -12 dB
        units::Hertz modulationCutoff { 2.0 };
        units::Seconds modulationDepth; // each loop's delay moves by up to this, either way
    };

    namespace spring
    {
        // round (x) for x >= 0, at compile time.
        constexpr long roundUp (double x) { return static_cast<long> (x + 0.5); }

        // k: the stretch, a whole number of samples (docs/tape-echo.md, "The
        // springs"), at least 1.
        constexpr long stretchAt (const SpringDescription& d, double sampleRate)
        {
            const auto k = roundUp (sampleRate / (2.0 * d.transition.value));
            return k < 1 ? 1 : k;
        }

        // The transition frequency the whole stretch gives: fs / 2k.
        constexpr double realisedTransition (const SpringDescription& d, double sampleRate)
        {
            return sampleRate / (2.0 * static_cast<double> (stretchAt (d, sampleRate)));
        }

        // A chain of M allpasses (a + z^-k) / (1 + a z^-k) delays DC by
        // k M (1 - a) / (1 + a) samples.
        constexpr double chainDelayAtDc (long k, int m, float a)
        {
            const auto c = static_cast<double> (a);
            return static_cast<double> (k) * static_cast<double> (m) * (1.0 - c) / (1.0 + c);
        }

        // The delay left over in each loop, in samples, once its chain's
        // delay at DC is taken off the loop's period.
        constexpr double lowDelayAt (const SpringDescription& d, double sampleRate)
        {
            return d.echoPeriod.value * sampleRate - chainDelayAtDc (stretchAt (d, sampleRate), d.lowChain, d.lowCoefficient);
        }

        constexpr double highDelayAt (const SpringDescription& d, double sampleRate)
        {
            return d.echoPeriod.value * d.highPeriodRatio * sampleRate - chainDelayAtDc (1, d.highChain, d.highCoefficient);
        }
    }

    // Checked at compile time (docs/tape-echo.md, "Checks on the description").
    constexpr bool isValid (const SpringDescription& d)
    {
        const auto coefficient = [] (float a) { return a > -1.0f && a < 1.0f; };
        if (! coefficient (d.lowCoefficient) || ! coefficient (d.highCoefficient))
            return false;
        if (d.transition.value <= 0.0 || d.transition.value >= 20000.0)
            return false;
        if (d.decay.value <= 0.0 || d.echoPeriod.value <= 0.0 || d.lowChain < 1 || d.highChain < 1)
            return false;
        if (d.highPeriodRatio <= 0.0 || d.highPeriodRatio > 1.0 || d.highLevel < 0.0f)
            return false;

        // Each loop keeps a delay of its own, longer than its modulation
        // plus the interpolator's reach, at every rate the plugin runs at.
        for (const auto rate : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            const auto room = d.modulationDepth.value * rate + 4.0;
            if (spring::lowDelayAt (d, rate) <= room || spring::highDelayAt (d, rate) <= room)
                return false;
        }
        return true;
    }

    //==========================================================================
    // The chains and the spring
    //==========================================================================

    // M first-order allpasses (a + z^-k) / (1 + a z^-k) in series: the
    // dispersion filter (docs/Space_Echo_Design_Research.md, "Dispersion
    // filter"). Each keeps k samples of its inner state w:
    //   w[n] = x[n] - a w[n-k],  y[n] = a w[n] + w[n-k].
    // Every stage has the same k, so one index into the stages' buffers
    // serves them all.
    class AllpassChain
    {
    public:
        // Allocates. Call from prepare, never from the audio thread.
        void prepare (int stages, long stretch, float coefficient)
        {
            m = static_cast<std::size_t> (std::max (1, stages));
            k = static_cast<std::size_t> (std::max (1L, stretch));
            a = coefficient;
            state.assign (m * k, 0.0f);
            at = 0;
        }

        // Empties the chain, or fills it with the steady state of a
        // constant input `dc`: w = dc / (1 + a) in every stage.
        void reset (float dc = 0.0f)
        {
            std::fill (state.begin(), state.end(), dc / (1.0f + a));
            at = 0;
        }

        float process (float x)
        {
            for (std::size_t i = 0; i < m; ++i)
            {
                auto& slot = state[i * k + at];
                const auto old = slot;
                const auto w = x - a * old;
                x = a * w + old;
                slot = w;
            }
            at = at + 1 == k ? 0 : at + 1;
            return x;
        }

    private:
        std::vector<float> state;
        std::size_t m = 1, k = 1, at = 0;
        float a = 0.0f;
    };

    // One spring: a low loop (a delay, the stretched chain, the loop gain,
    // a lowpass at the transition) and a high loop (a delay, the plain
    // chain, the loop gain), each delay wandering slowly at random
    // (docs/tape-echo.md, "The springs").
    class Spring
    {
    public:
        explicit Spring (std::uint64_t instanceSeed = Random::defaultSeed) : random (instanceSeed), seed (instanceSeed) {}

        // Allocates. Call from prepare, never from the audio thread.
        void prepare (double rate, const SpringDescription& d)
        {
            const auto k = spring::stretchAt (d, rate);
            lowChain.prepare (d.lowChain, k, d.lowCoefficient);
            highChain.prepare (d.highChain, 1, d.highCoefficient);
            lowpass.set (biquad::lowpass (units::Hertz { spring::realisedTransition (d, rate) }, rate));

            lowDelay = spring::lowDelayAt (d, rate);
            highDelay = spring::highDelayAt (d, rate);
            depth = d.modulationDepth.value * rate;
            lowLine.prepare (units::Samples { lowDelay + depth + 4.0 });
            highLine.prepare (units::Samples { highDelay + depth + 4.0 });

            lowGain = static_cast<float> (std::pow (10.0, -3.0 * d.echoPeriod.value / d.decay.value));
            highGain = static_cast<float> (std::pow (10.0, -3.0 * d.echoPeriod.value * d.highPeriodRatio / d.decay.value));
            highLevel = d.highLevel;

            // The wander: uniform noise through a lowpass, scaled so that
            // its standard deviation is half the depth (as in the drift of
            // Tape.h, by the filter's equivalent noise bandwidth).
            for (auto* w : { &lowWander, &highWander })
                w->set (biquad::lowpass (d.modulationCutoff, rate));
            const auto enbw = d.modulationCutoff.value * (std::numbers::pi / 4.0) / std::sin (std::numbers::pi / 4.0);
            wanderScale = 0.5 * depth / std::sqrt ((1.0 / 3.0) * 2.0 * enbw / rate);
            reset();
        }

        // Takes effect at the next reset.
        void setSeed (std::uint64_t instanceSeed) { seed = instanceSeed; }

        void reset()
        {
            lowChain.reset (floor);
            highChain.reset (floor);
            lowpass.reset();
            lowLine.reset();
            highLine.reset();
            lowWander.reset();
            highWander.reset();
            random.reseed (seed);
            lowBack = highBack = 0.0f;
        }

        float process (float x)
        {
            const auto wander = [this] (Biquad& w) { return std::clamp (wanderScale * w.process (random.bipolar()), -depth, depth); };

            lowLine.write (x + lowBack);
            const auto low = static_cast<float> (lowpass.process (lowChain.process (floor + lowLine.read (lowDelay + wander (lowWander)))));
            lowBack = lowGain * low;

            highLine.write (x + highBack);
            const auto high = highChain.process (floor + highLine.read (highDelay + wander (highWander)));
            highBack = highGain * high;

            return low + highLevel * high;
        }

    private:
        // An impulse's leading edge through M allpasses is a^M of it:
        // 0.6^200 is about 1e-45, below single precision's normal range. A
        // constant far below hearing at each chain's input, with the chains
        // starting from its steady state, passes the allpasses unchanged
        // and keeps every stage normal, so the springs stay quick without
        // the host's flush to zero.
        static constexpr float floor = 1.0e-18f;

        AllpassChain lowChain, highChain;
        Biquad lowpass, lowWander, highWander;
        DelayLine lowLine, highLine;
        double lowDelay = 1.0, highDelay = 1.0, depth = 0.0, wanderScale = 0.0;
        float lowGain = 0.0f, highGain = 0.0f, highLevel = 0.0f;
        float lowBack = 0.0f, highBack = 0.0f;
        Random random;
        std::uint64_t seed;
    };
}
