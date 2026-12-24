#pragma once

#include "DelayLine.h"
#include "Fdn.h"
#include "AlgorithmCrossfade.h"
#include "Moorer.h"
#include "Stages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// Gerzon's two-stage unitary network (docs/gerzon.md): Studio Sound,
// January 1972, fig. 5, in its two-channel form.

namespace liv::dsp
{
    //==========================================================================
    // Feedback modification (docs/gerzon.md, "Feedback modification")
    //==========================================================================

    // An N-channel unit: N delay lines, then an N x N orthogonal matrix (the
    // unitary circuit U), wrapped in a loop with a gain per channel. In the
    // normalised form, with s = sqrt (1 - g²):
    //
    //   u = M · lines              (the delayed part: read first)
    //   w = s·x + G(u)             (written into the lines)
    //   y = -g·x + s·u
    //
    // With one g for every channel this has the same output as Gerzon's
    // form (w = x + g u, y = -g x + (1 - g²) u). Unlike his, it stays
    // unitary with a different g per channel, since [[-G, S], [S, G]] is
    // orthogonal for any diagonal G. G(u) is each line's absorption filter
    // (docs/fdn.md, "Damping"); with damping off it is g·u.
    //
    // Process a sample in two halves when the unit sits in a loop with no
    // delay of its own (box 5): readDelayed(), then finish (x).
    template <std::size_t N>
    class FeedbackModification
    {
    public:
        using Frame = std::array<float, N>;
        using Matrix = std::array<std::array<float, N>, N>;

        FeedbackModification() = default;

        FeedbackModification (const std::array<units::Seconds, N>& delays, double largestScale)
            : spec (delays), largest (largestScale)
        {
            for (std::size_t i = 0; i < N; ++i)
                matrix[i][i] = 1.0f;
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            for (std::size_t i = 0; i < N; ++i)
                lines[i].prepare (units::toSamples (spec[i] * largest, units::Hertz { sampleRate }) + units::Samples { 4.0 });
            setSize (scale);
            reset();
        }

        void reset()
        {
            for (std::size_t i = 0; i < N; ++i)
            {
                lines[i].reset();
                absorption[i].reset();
            }
            delayed = {};
        }

        // Numbers only: once per block.
        void setSize (double newScale)
        {
            scale = newScale;
            for (std::size_t i = 0; i < N; ++i)
                lengths[i] = std::max (1.0, std::round (spec[i].value * scale * sampleRate));
            applyDecay();
        }

        void setDecay (units::Seconds decayTime, units::Hertz halfDecay)
        {
            decay = decayTime;
            damping = halfDecay;
            applyDecay();
        }

        // Each line's gain, for the tests: one value for every channel.
        void setGains (const Frame& gains)
        {
            for (std::size_t i = 0; i < N; ++i)
                absorption[i].setGain (gains[i]);
            refreshDirect();
        }

        void setMatrix (const Matrix& m) { matrix = m; }

        // The first half: reads the lines through the matrix. Returns the
        // part of the output that doesn't depend on this sample's input, s·u.
        const Frame& readDelayed()
        {
            Frame read {};
            for (std::size_t i = 0; i < N; ++i)
                read[i] = lines[i].template read<interpolation::None> (lengths[i]);
            for (std::size_t i = 0; i < N; ++i)
            {
                float sum = 0.0f;
                for (std::size_t j = 0; j < N; ++j)
                    sum += matrix[i][j] * read[j];
                delayed[i] = sum;
                delayedOut[i] = s[i] * sum;
            }
            return delayedOut;
        }

        // The second half: writes the lines and returns the output.
        Frame finish (const Frame& x)
        {
            Frame y {};
            for (std::size_t i = 0; i < N; ++i)
            {
                lines[i].write (s[i] * x[i] + absorption[i].process (delayed[i]));
                y[i] = -g[i] * x[i] + delayedOut[i];
            }
            return y;
        }

        Frame process (const Frame& x)
        {
            readDelayed();
            return finish (x);
        }

        // Each channel's direct gain: the output's share of this sample's input.
        const Frame& direct() const { return minusG; }
        float gain (std::size_t i) const { return g[i]; }
        double lengthInSamples (std::size_t i) const { return lengths[i]; }

    private:
        void applyDecay()
        {
            for (std::size_t i = 0; i < N; ++i)
                absorption[i].set (units::Seconds { lengths[i] / sampleRate }, decay, damping, sampleRate);
            refreshDirect();
        }

        void refreshDirect()
        {
            for (std::size_t i = 0; i < N; ++i)
            {
                g[i] = absorption[i].decayGain();
                s[i] = std::sqrt (std::max (0.0f, 1.0f - g[i] * g[i]));
                minusG[i] = -g[i];
            }
        }

        std::array<units::Seconds, N> spec {};
        double largest = 1.0, scale = 1.0, sampleRate = 48000.0;
        units::Seconds decay { 2.0 };
        units::Hertz damping { 20000.0 };

        std::array<DelayLine, N> lines;
        std::array<double, N> lengths {};
        std::array<AbsorptionFilter, N> absorption {};
        Matrix matrix {};
        Frame g {}, s {}, minusG {}, delayed {}, delayedOut {};
    };

    // A 2 x 2 rotation by `degrees`: orthogonal for any angle.
    inline std::array<std::array<float, 2>, 2> rotation (double degrees)
    {
        const auto r = degrees * std::numbers::pi / 180.0;
        const auto c = static_cast<float> (std::cos (r)), s = static_cast<float> (std::sin (r));
        return {{ { c, -s }, { s, c } }};
    }
}

namespace liv::dsp
{
    //==========================================================================
    // Description (docs/gerzon.md, "Description")
    //==========================================================================

    // The late tail's decay time (Schroeder, -35 to -55 dB) measured at
    // Size 1 for a grid of inner decay times (every line's own, by Jot's
    // rule) and Balance values (docs/gerzon.md, "Decay"). Inner times run
    // from `firstInner` up by `innerRatio`; Balance from 0 to 1 in eighths.
    inline constexpr std::size_t gerzonInnerSteps = 29;
    inline constexpr std::size_t gerzonBalanceSteps = 9;

    struct GerzonDecayTable
    {
        double firstInner;   // seconds
        double innerRatio;
        std::array<std::array<float, gerzonInnerSteps>, gerzonBalanceSteps> late;   // seconds, [balance][inner]
    };

    struct GerzonDescription
    {
        std::array<units::Seconds, 2> shortDelays;   // box 1, about 20 ms on average
        std::array<units::Seconds, 2> longDelays;    // box 3, about 100 ms on average
        double longAngleDegrees;                     // X
        double largestSpreadDegrees;                 // V at Spread 1
        float smallestBalanceDirect;                 // the network's direct gain at Balance 0
        GerzonDecayTable decay;                      // measured for these delays
    };

    // The inner decay time that gives a late tail of `target`, and the late
    // tail that time really gives. Below the table's floor for this Balance
    // (the outer loop alone, ringing with gain D) the tail can't be shorter;
    // above its top it can't be longer. Size scales every time, so the table
    // at Size 1 serves every Size: the network at Size k with inner time t
    // is the one at Size 1 with inner time t / k, slowed by k.
    struct GerzonDecay
    {
        units::Seconds inner, late;
    };

    inline GerzonDecay gerzonDecayFor (const GerzonDecayTable& table, units::Seconds target, float balance, double size)
    {
        const auto wanted = target.value / size;
        const auto position = static_cast<double> (std::clamp (balance, 0.0f, 1.0f)) * (gerzonBalanceSteps - 1);
        const auto lower = std::min (static_cast<std::size_t> (position), gerzonBalanceSteps - 2);
        const auto between = position - static_cast<double> (lower);

        // One Balance row: the log of the inner time, and the late time it gives.
        const auto solve = [&] (std::size_t row, double& logInner, double& late)
        {
            // Rising envelope: the floor wobbles a little before the tail
            // starts to follow the inner time.
            std::array<double, gerzonInnerSteps> rising {};
            double highest = 0.0;
            for (std::size_t k = 0; k < gerzonInnerSteps; ++k)
                rising[k] = highest = std::max (highest, static_cast<double> (table.late[row][k]));

            const auto logOf = [&] (double k) { return std::log (table.firstInner) + k * std::log (table.innerRatio); };
            if (wanted <= rising.front())
            {
                logInner = logOf (0.0);
                late = rising.front();
                return;
            }
            for (std::size_t k = 0; k + 1 < gerzonInnerSteps; ++k)
                if (wanted <= rising[k + 1] && rising[k + 1] > rising[k])
                {
                    const auto t = (wanted - rising[k]) / (rising[k + 1] - rising[k]);
                    logInner = logOf (static_cast<double> (k) + std::clamp (t, 0.0, 1.0));
                    late = wanted;
                    return;
                }
            logInner = logOf (static_cast<double> (gerzonInnerSteps - 1));
            late = rising.back();
        };

        double logA = 0.0, lateA = 0.0, logB = 0.0, lateB = 0.0;
        solve (lower, logA, lateA);
        solve (lower + 1, logB, lateB);
        const auto logInner = logA + between * (logB - logA);
        const auto late = lateA + between * (lateB - lateA);
        return { units::Seconds { std::exp (logInner) * size }, units::Seconds { late * size } };
    }

    // Shares the Moorer algorithm's limits: Size, predelay, buffer lengths and
    // the shortest loop.
    constexpr bool isValid (const GerzonDescription& d)
    {
        const auto fits = [] (units::Seconds t)
        {
            return t.value * moorerLimits::smallestSize >= moorerLimits::shortestComb.value
                && t.value < moorerLimits::longestTime.value;
        };

        for (const auto& unit : { d.shortDelays, d.longDelays })
        {
            if (! fits (unit[0]) || ! fits (unit[1]))
                return false;
            const auto apart = unit[0].value - unit[1].value;
            if (apart < 1.0e-9 && apart > -1.0e-9)
                return false;
        }

        for (const auto& s : d.shortDelays)
            for (const auto& l : d.longDelays)
                if (! (s.value < l.value))
                    return false;

        const auto angle = [] (double a) { return a >= 0.0 && a <= 90.0; };
        return angle (d.longAngleDegrees) && angle (d.largestSpreadDegrees)
            && d.smallestBalanceDirect >= 0.0f && d.smallestBalanceDirect < 1.0f;
    }

    //==========================================================================
    // Settings: what the adapter sets from the parameters, once per block.
    //==========================================================================

    struct GerzonSettings
    {
        units::Seconds predelay {};
        units::Seconds decayTime { 2.0 };       // time to fall 60 dB at DC
        units::Hertz damping { 20000.0 };       // the half-decay frequency; 20 kHz is off
        double size = 1.0;                      // 0.5..1.5, scales every delay
        float spread = 0.5f;                    // 0..1: V's angle, 0 to the largest
        float balance = 1.0f;                   // 0 Gerzon's 36% reverb .. 1 all reverb
        float width = 1.0f;                     // 0 same on both channels .. 1 as the network gives
    };

    //==========================================================================
    // Processor (docs/gerzon.md, "Signal flow")
    //
    //   L, R → Predelay → box 5 (gain h) around [ box 2 (gain f) around U, V(Spread)
    //                                             → box 4 (gain g) around W, X ] → Width → L, R
    //==========================================================================

    class GerzonNetwork
    {
    public:
        using Frame = std::array<float, 2>;

        explicit GerzonNetwork (const GerzonDescription& description)
            : desc (description),
              predelayLeft ({}, moorerLimits::longestPredelay),
              predelayRight ({}, moorerLimits::longestPredelay),
              shortUnit (desc.shortDelays, moorerLimits::largestSize),
              longUnit (desc.longDelays, moorerLimits::largestSize)
        {
            longUnit.setMatrix (rotation (desc.longAngleDegrees));
        }

        void prepare (const ProcessContext& c)
        {
            predelayLeft.prepare (c);
            predelayRight.prepare (c);
            shortUnit.prepare (c);
            longUnit.prepare (c);
            sizeApplied = false;
            decayApplied = false;
            set (settings);
            reset();
        }

        void reset()
        {
            predelayLeft.reset();
            predelayRight.reset();
            shortUnit.reset();
            longUnit.reset();
        }

        // Call once per block, from the audio thread: changes numbers only.
        void set (const GerzonSettings& s)
        {
            settings = s;
            predelayLeft.setLength (s.predelay);
            predelayRight.setLength (s.predelay);

            const auto size = std::clamp (s.size, moorerLimits::smallestSize, moorerLimits::largestSize);
            if (! sizeApplied || std::abs (size - appliedSize) > 1.0e-6)
            {
                appliedSize = size;
                sizeApplied = true;
                shortUnit.setSize (size);
                longUnit.setSize (size);
            }

            // Decay sets the late tail: the inner time comes from the measured
            // table, since the outer loop lengthens it (docs/gerzon.md, "Decay").
            const auto balance = std::clamp (s.balance, 0.0f, 1.0f);
            const auto moved = [] (double x, double y) { return std::abs (x - y) > 1.0e-9; };
            if (! decayApplied || moved (s.decayTime.value, appliedDecay.value) || moved (balance, appliedBalance) || moved (size, decaySize))
            {
                decay = gerzonDecayFor (desc.decay, s.decayTime, balance, size);
                appliedDecay = s.decayTime;
                appliedBalance = balance;
                decaySize = size;
                decayApplied = true;
            }
            shortUnit.setDecay (decay.inner, s.damping);
            longUnit.setDecay (decay.inner, s.damping);
            shortUnit.setMatrix (rotation (desc.largestSpreadDegrees * std::clamp (s.spread, 0.0f, 1.0f)));

            // Balance sets the network's direct gain D; h is solved from it
            // for each channel: h = (a - D) / (1 - a D), a = f g.
            const auto direct = desc.smallestBalanceDirect * (1.0f - balance);
            for (std::size_t i = 0; i < 2; ++i)
            {
                a[i] = shortUnit.gain (i) * longUnit.gain (i);
                h[i] = (a[i] - direct) / (1.0f - a[i] * direct);
                sh[i] = std::sqrt (std::max (0.0f, 1.0f - h[i] * h[i]));
            }

            const auto w = std::clamp (s.width, 0.0f, 1.0f);
            same = 0.5f * (1.0f + w);
            cross = 0.5f * (1.0f - w);
        }

        // One stereo sample; returns the wet output only. The outer loop has
        // no delay of its own, so it is solved (docs/gerzon.md, "Solving the
        // outer loop"): both units' delayed parts are read first.
        WetParts processParts (float inLeft, float inRight)
        {
            const Frame x { predelayLeft.process (inLeft), predelayRight.process (inRight) };

            const auto e1 = shortUnit.readDelayed();
            const auto e2 = longUnit.readDelayed();

            Frame w5 {};
            for (std::size_t i = 0; i < 2; ++i)
            {
                // The cascade's output is a·w5 + e: the units' direct paths
                // (-f, then -g) and their delayed parts.
                const auto e = e2[i] - longUnit.gain (i) * e1[i];
                w5[i] = (sh[i] * x[i] + h[i] * e) / (1.0f - h[i] * a[i]);
            }

            const auto c = longUnit.finish (shortUnit.finish (w5));
            const Frame y { -h[0] * x[0] + sh[0] * c[0], -h[1] * x[1] + sh[1] * c[1] };

            return { 0.0f, same * y[0] + cross * y[1], same * y[1] + cross * y[0] };
        }

        void process (float inLeft, float inRight, float& outLeft, float& outRight)
        {
            const auto p = processParts (inLeft, inRight);
            outLeft = p.left;
            outRight = p.right;
        }

        // The late tail's decay time: Decay, unless below this Balance's floor
        // or above the table's top.
        units::Seconds estimatedDecayTime() const { return decay.late; }

        // The inner decay time every line is set to.
        units::Seconds innerDecayTime() const { return decay.inner; }

        // The network's direct gain on channel i: the output's share of this sample's input.
        float directGain (std::size_t i) const { return (a[i] - h[i]) / (1.0f - a[i] * h[i]); }

        const GerzonDescription& description() const { return desc; }

    private:
        GerzonDescription desc;
        GerzonSettings settings;

        Delay<interpolation::Linear> predelayLeft, predelayRight;
        FeedbackModification<2> shortUnit, longUnit;

        Frame a { 0.5f, 0.5f }, h { 0.5f, 0.5f }, sh { 0.866f, 0.866f };
        double appliedSize = 1.0;
        bool sizeApplied = false;
        GerzonDecay decay { units::Seconds { 2.0 }, units::Seconds { 2.0 } };
        units::Seconds appliedDecay {};
        float appliedBalance = -1.0f;
        double decaySize = 1.0;
        bool decayApplied = false;
        float same = 1.0f, cross = 0.0f;
    };
}
