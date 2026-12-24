#pragma once

#include "Combs.h"
#include "DelayLine.h"
#include "Modulators.h"
#include "Moorer.h"
#include "Stages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// The FDN reverb (docs/fdn.md): 16 delay lines fed back through a Hadamard
// matrix, each with a Jot absorption filter, behind the Moorer algorithm's early
// reflections and late delay.

namespace liv::dsp
{
    //==========================================================================
    // Feedback matrix (docs/fdn.md, "Feedback matrix")
    //==========================================================================

    // v = H v / sqrt (N), with H the N x N Hadamard matrix of +1 and -1
    // (Sylvester's order: entry (i, j) is (-1)^popcount (i & j)), done as a
    // fast Walsh-Hadamard transform: N log2 N additions and N multiplies.
    // The result is orthogonal and its own inverse.
    template <std::size_t N>
    void hadamard (std::array<float, N>& v)
    {
        static_assert (N > 0 && (N & (N - 1)) == 0, "the Hadamard size must be a power of 2");

        for (std::size_t half = 1; half < N; half *= 2)
            for (std::size_t start = 0; start < N; start += 2 * half)
                for (std::size_t i = start; i < start + half; ++i)
                {
                    const auto a = v[i], b = v[i + half];
                    v[i] = a + b;
                    v[i + half] = a - b;
                }

        const auto scale = static_cast<float> (1.0 / std::sqrt (static_cast<double> (N)));
        for (auto& x : v)
            x *= scale;
    }

    // One step of the matrix below: how two lines whose numbers differ in one
    // bit mix, as (cos, sin; sin, -cos). 0 degrees keeps them apart, 45 mixes
    // them fully, as the Hadamard matrix does.
    struct Turn
    {
        float cosine = std::numbers::sqrt2_v<float> / 2.0f, sine = std::numbers::sqrt2_v<float> / 2.0f;

        static Turn at (double radians) { return { static_cast<float> (std::cos (radians)), static_cast<float> (std::sin (radians)) }; }
    };

    // One step, for the lines whose numbers differ by `Half`, a power of 2.
    template <std::size_t Half, std::size_t N>
    void turn (std::array<float, N>& v, Turn t)
    {
        static_assert (Half > 0 && (Half & (Half - 1)) == 0 && Half < N && N % (2 * Half) == 0);
        for (std::size_t start = 0; start < N; start += 2 * Half)
            for (std::size_t i = start; i < start + Half; ++i)
            {
                const auto a = v[i], b = v[i + Half];
                v[i] = t.cosine * a + t.sine * b;
                v[i + Half] = t.sine * a - t.cosine * b;
            }
    }

    // The Hadamard matrix with an angle for each step (docs/expanse.md, "The
    // turning matrix"): turns[k] mixes the lines whose numbers differ in bit
    // k. It keeps energy at any angles, so they can move while it runs. With
    // every step at 45 degrees it is `hadamard`. After Coppola, "Fast
    // Parametric Matrices for Lossless Feedback Delay Networks" (DAFx 2026).
    inline void turningMatrix (std::array<float, 16>& v, const std::array<Turn, 4>& turns)
    {
        turn<1> (v, turns[0]);
        turn<2> (v, turns[1]);
        turn<4> (v, turns[2]);
        turn<8> (v, turns[3]);
    }

    // Entry (row, column) of the unscaled Hadamard matrix: +1 or -1.
    constexpr float hadamardSign (std::size_t row, std::size_t column)
    {
        std::size_t bits = row & column, count = 0;
        for (; bits != 0; bits &= bits - 1)
            ++count;
        return count % 2 == 0 ? 1.0f : -1.0f;
    }

    // One row of the unscaled N x N Hadamard matrix.
    template <std::size_t N>
    constexpr std::array<float, N> hadamardRow (std::size_t row)
    {
        std::array<float, N> v {};
        for (std::size_t j = 0; j < N; ++j)
            v[j] = hadamardSign (row, j);
        return v;
    }

    //==========================================================================
    // Absorption filter (docs/fdn.md, "Decay", "Damping")
    //==========================================================================

    // The pole p of a one-pole lowpass with unity gain at DC,
    // H = (1 - p) / (1 - p z^-1), whose gain at `halfDecay` is `g`: with that
    // filter and a decay gain g, a loop loses twice as many decibels per pass
    // at `halfDecay` as at DC, so its decay time there is half. 0 when g is 1
    // or more, or when `halfDecay` is at or above `bypassFrom` or Nyquist.
    inline double absorptionPole (float g, units::Hertz halfDecay, double sampleRate,
                                  units::Hertz bypassFrom = units::Hertz { 20000.0 })
    {
        const auto gg = static_cast<double> (g) * g;
        if (gg >= 1.0 || halfDecay.value >= bypassFrom.value || halfDecay.value >= 0.5 * sampleRate)
            return 0.0;

        const auto c = std::cos (2.0 * std::numbers::pi * halfDecay.value / sampleRate);
        const auto k = 1.0 - gg * c;
        const auto d = 1.0 - gg;
        const auto p = (k - std::sqrt (std::max (0.0, k * k - d * d))) / d;
        return std::clamp (p, 0.0, 0.9999);
    }

    // One line's absorption: a one-pole lowpass with unity gain at DC, then
    // the decay gain. Set from the line's length, so every line falls at the
    // same rate per second at DC and at the half-decay frequency.
    class AbsorptionFilter
    {
    public:
        void reset() { state = 0.0f; }

        // `lineLength` is the loop's length as it runs, in seconds.
        void set (units::Seconds lineLength, units::Seconds decayTime, units::Hertz halfDecay, double sampleRate)
        {
            gain = decayGainForLoop (lineLength, decayTime);
            pole = static_cast<float> (absorptionPole (gain, halfDecay, sampleRate));
        }

        float process (float x)
        {
            state = x + pole * (state - x);   // y = (1 - p) x + p y[n-1]
            return gain * state;
        }

        // The filter's gain at frequency f, decay gain included.
        double magnitudeAt (units::Hertz f, double sampleRate) const
        {
            const auto w = 2.0 * std::numbers::pi * f.value / sampleRate;
            const auto p = static_cast<double> (pole);
            return gain * (1.0 - p) / std::sqrt (1.0 - 2.0 * p * std::cos (w) + p * p);
        }

        // A gain with no damping, for tests that set the loop gains directly.
        void setGain (float g)
        {
            gain = g;
            pole = 0.0f;
        }

        float decayGain() const { return gain; }
        float coefficient() const { return pole; }

    private:
        float gain = 0.0f, pole = 0.0f, state = 0.0f;
    };
}

namespace liv::dsp
{
    //==========================================================================
    // Description (docs/fdn.md, "Description")
    //==========================================================================

    inline constexpr std::size_t fdnLines = 16;

    struct FdnDescription
    {
        std::array<EarlyTap, moorerEarlyTaps> early;
        std::array<units::Seconds, fdnLines> delays;
        units::Seconds excursion;                  // at Modulation depth 1
        std::array<double, fdnLines> rateRatios;   // line i runs at Rate x ratio
    };

    // The FDN shares the Moorer algorithm's limits: Size, predelay and buffer
    // lengths, and the shortest loop.
    constexpr bool isValid (const FdnDescription& d)
    {
        if (! earlyTapsValid (d.early))
            return false;

        const auto shortest = d.delays.front().value * moorerLimits::smallestSize;
        if (! (d.excursion.value > 0.0) || ! (d.excursion.value < shortest))
            return false;

        for (std::size_t i = 0; i < fdnLines; ++i)
        {
            const auto t = d.delays[i].value;
            if (t * moorerLimits::smallestSize < moorerLimits::shortestComb.value)
                return false;
            if (t + d.excursion.value >= moorerLimits::longestTime.value)
                return false;
            if (i > 0 && ! (d.delays[i - 1].value < t))   // rising, so no two are equal
                return false;
            if (! (d.rateRatios[i] > 0.0))
                return false;
        }
        return true;
    }

    //==========================================================================
    // Settings: what the adapter sets from the parameters, once per block.
    //==========================================================================

    struct FdnSettings
    {
        units::Seconds predelay {};
        units::Seconds decayTime { 2.0 };       // time to fall 60 dB at DC
        units::Hertz damping { 20000.0 };       // the half-decay frequency; 20 kHz is off
        double size = 1.0;                      // 0.5..1.5, scales every time
        float modulationDepth = 0.5f;           // 0..1 of the excursion
        units::Hertz modulationRate { 1.0 };
        float early = 1.0f;                     // 0..1, gain of the early reflections
        float width = 1.0f;                     // 0 same on both channels .. 1 each its own taps
    };

    //==========================================================================
    // Processor (docs/fdn.md, "Signal flow")
    //
    //   mono → Predelay → Early reflections ──────────────────── × Early ─┐
    //                   → Late delay → b_i → 16 lines → absorption_i → s │
    //                                   ↑                   │            │
    //                                   └──── Hadamard ←────┘            │
    //                     left = cL · s, right = cR · s ──────── Width ──┴→ L, R
    //==========================================================================

    class FdnReverb
    {
    public:
        explicit FdnReverb (const FdnDescription& description)
            : desc (description),
              predelay ({}, moorerLimits::longestPredelay),
              early (desc.early, moorerLimits::largestSize),
              late ({}, desc.early.back().time * moorerLimits::largestSize)
        {
            for (std::size_t i = 0; i < fdnLines; ++i)
                modulators[i] = SineModulator ({}, {}, static_cast<double> (i) / fdnLines);
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            predelay.prepare (c);
            early.prepare (c);
            late.prepare (c);

            const auto longest = units::toSamples (desc.delays.back() * moorerLimits::largestSize + desc.excursion,
                                                   units::Hertz { sampleRate });
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                lines[i].prepare (longest + units::Samples { 4.0 });
                modulators[i].prepare (c);
            }

            sizeApplied = false;
            set (settings);
            reset();
        }

        void reset()
        {
            predelay.reset();
            early.reset();
            late.reset();
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                lines[i].reset();
                absorption[i].reset();
                modulators[i].reset();
            }
        }

        // Call once per block, from the audio thread: changes numbers only.
        void set (const FdnSettings& s)
        {
            settings = s;
            predelay.setLength (s.predelay);

            const auto size = std::clamp (s.size, moorerLimits::smallestSize, moorerLimits::largestSize);
            if (! sizeApplied || std::abs (size - appliedSize) > 1.0e-6)
                applySize (size);

            const auto depth = static_cast<double> (std::clamp (s.modulationDepth, 0.0f, 1.0f));
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                // The loop's length as it runs: whole samples.
                absorption[i].set (units::Seconds { lengths[i] / sampleRate }, s.decayTime, s.damping, sampleRate);
                modulators[i].setRate (units::Hertz { s.modulationRate.value * desc.rateRatios[i] });
                modulators[i].setExcursion (desc.excursion * depth);
            }

            earlyGain = std::clamp (s.early, 0.0f, 1.0f);
            const auto w = std::clamp (s.width, 0.0f, 1.0f);
            same = 0.5f * (1.0f + w);
            cross = 0.5f * (1.0f - w);
        }

        // One sample of an input already summed to mono; returns the wet output only.
        void processMono (float mono, float& outLeft, float& outRight)
        {
            const auto p = processParts (mono);
            outLeft = p.early + p.left;
            outRight = p.early + p.right;
        }

        // The same, with the early reflections apart from the late reverb.
        WetParts processParts (float mono)
        {
            const auto x = predelay.process (mono);
            const auto er = earlyGain * early.process (x);
            const auto in = inputScale * late.process (x);

            // Read every line (a pass is exactly its length), then absorb.
            std::array<float, fdnLines> s {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                s[i] = absorption[i].process (lines[i].read<interpolation::Linear> (lengths[i] + modulators[i].next()));

            float wetLeft = 0.0f, wetRight = 0.0f;
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                wetLeft += leftTaps[i] * s[i];
                wetRight += rightTaps[i] * s[i];
            }

            hadamard (s);
            for (std::size_t i = 0; i < fdnLines; ++i)
                lines[i].write (s[i] + inputSigns[i] * in);

            wetLeft *= outputScale;
            wetRight *= outputScale;
            return { er, same * wetLeft + cross * wetRight, same * wetRight + cross * wetLeft };
        }

        // Each line's gain is set from the decay time, so it is the decay time.
        units::Seconds estimatedDecayTime() const { return settings.decayTime; }

        // When the first late echo leaves the processor, after the predelay:
        // the late delay plus the shortest line, which is the last tap time.
        units::Seconds firstLateEcho() const { return early.last(); }

        // The energy held in the lines, for the lossless test.
        double storedEnergy() const
        {
            double sum = 0.0;
            for (std::size_t i = 0; i < fdnLines; ++i)
                for (std::size_t k = 1; k <= static_cast<std::size_t> (lengths[i]); ++k)
                {
                    const auto y = static_cast<double> (lines[i].read (static_cast<double> (k)));
                    sum += y * y;
                }
            return sum;
        }

        double lineLengthInSamples (std::size_t i) const { return lengths[i]; }
        const AbsorptionFilter& absorptionOf (std::size_t i) const { return absorption[i]; }
        const FdnDescription& description() const { return desc; }

    private:
        // b: alternating signs; cL and cR: two other rows of the Hadamard
        // matrix, orthogonal to each other (docs/fdn.md, "Signal flow").
        static constexpr auto inputSigns = hadamardRow<fdnLines> (1);
        static constexpr auto leftTaps = hadamardRow<fdnLines> (2);
        static constexpr auto rightTaps = hadamardRow<fdnLines> (3);

        // The input's energy is spread over the lines; the output's scale sets
        // the tail's loudness against the plate (docs/fdn.md, "Signal flow").
        static constexpr float inputScale = 0.25f;
        static constexpr float outputScale = 1.0f;

        void applySize (double size)
        {
            appliedSize = size;
            sizeApplied = true;

            early.setSize (size);
            for (std::size_t i = 0; i < fdnLines; ++i)
                lengths[i] = std::max (2.0, std::round (desc.delays[i].value * size * sampleRate));

            // So that the shortest line's first echo lands on the last tap.
            late.setLength (units::Seconds { std::max (0.0, (desc.early.back().time.value - desc.delays.front().value) * size) });
        }

        FdnDescription desc;
        FdnSettings settings;
        double sampleRate = 48000.0;

        Delay<interpolation::Linear> predelay;
        EarlyReflections<moorerEarlyTaps> early;
        Delay<interpolation::Linear> late;

        std::array<DelayLine, fdnLines> lines;
        std::array<double, fdnLines> lengths {};
        std::array<AbsorptionFilter, fdnLines> absorption {};
        std::array<SineModulator, fdnLines> modulators {};

        double appliedSize = 1.0;
        bool sizeApplied = false;
        float earlyGain = 1.0f, same = 1.0f, cross = 0.0f;
    };
}
