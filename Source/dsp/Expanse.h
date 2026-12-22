#pragma once

#include "Fdn.h"
#include "Filters.h"
#include "ModeCrossfade.h"
#include "Saturation.h"
#include "Stages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// Expanse (docs/expanse.md): 16 delays of up to 2 s that feed each other,
// from one clean echo to a vast wash.
//
//   L, R → Predelay → Low cut → Smear → 16 lines → absorption_i → s → L, R
//                                          ↑                      │
//                                          └─ swap ← turning matrix
//
// The even lines are the left side's and the odd ones the right side's. The
// matrix mixes the eight lines of a side, by Density, and then the sides swap.

namespace liv::dsp
{
    inline constexpr std::size_t expanseSide = fdnLines / 2;

    struct ExpanseDescription
    {
        // Each line's length at Warp 1, as a share of Delay: left, right.
        std::array<std::array<double, expanseSide>, 2> ratios;
        units::Seconds excursion;                      // at Drift 1
        double largestShare;                           // of a line that Drift may move it by
        std::array<units::Hertz, fdnLines> rates;      // at Drift 1
        std::array<std::array<units::Seconds, 4>, 2> smear;
        units::Coefficient smearCoefficient;
        float across;                                  // how much the output listens across the matrix's still direction
        float inputScale, outputScale;
        units::Seconds levelDecay, levelDelay;         // the Decay and Delay the levels are set at
        float limitKnee, limitCeiling;
        units::Seconds limitRelease;
    };

    namespace expanseLimits
    {
        inline constexpr units::Seconds shortestDelay { 0.05 }, longestDelay { 2.0 };
        inline constexpr units::Seconds longestPredelay { 0.5 };
    }

    constexpr bool isValid (const ExpanseDescription& d)
    {
        for (const auto& side : d.ratios)
        {
            if (side[0] < 1.0 || side[0] > 1.0)   // the first line is Delay, whatever the Warp
                return false;
            for (std::size_t j = 1; j < expanseSide; ++j)
                if (! (side[j] > 0.0 && side[j] < side[j - 1]))
                    return false;
            // Room for Drift and the interpolator in the shortest line.
            if (! (side.back() * expanseLimits::shortestDelay.value * (1.0 - d.largestShare) > 0.001))
                return false;
        }
        for (const auto r : d.rates)
            if (! (r.value > 0.0))
                return false;
        return d.excursion.value > 0.0 && d.largestShare > 0.0 && d.largestShare < 1.0 && d.across >= 0.0f
            && d.inputScale > 0.0f && d.outputScale > 0.0f && d.limitKnee > 0.0f && d.limitCeiling > d.limitKnee;
    }

    struct ExpanseSettings
    {
        units::Seconds predelay {};
        units::Seconds decayTime { 20.0 };
        units::Seconds delay { 0.6 };
        float warp = 0.6f;                      // 0..1
        float density = 0.8f;                   // 0..1
        units::Hertz tone { 6000.0 };           // the half-decay frequency; 20 kHz is open
        units::Hertz lowCut { 100.0 };          // 20 Hz is off
        float drift = 0.4f;                     // 0..1
        float width = 1.0f;                     // 0..1
    };

    // The matrix leaves one direction of a side's eight lines alone: with
    // every step at `angle`, line j's share of it. The sound enters along
    // it, so equal lines make even echoes at any angle.
    inline double expanseStill (std::size_t j, double angle)
    {
        auto share = 1.0;
        for (std::size_t bit = 0; bit < 3; ++bit)
            share *= ((j >> bit) & 1) != 0 ? std::sin (0.5 * angle) : std::cos (0.5 * angle);
        return share;
    }

    class ExpanseReverb
    {
    public:
        explicit ExpanseReverb (const ExpanseDescription& d)
            : desc (d),
              predelay { Delay<interpolation::Linear> { {}, expanseLimits::longestPredelay }, Delay<interpolation::Linear> { {}, expanseLimits::longestPredelay } }
        {
            for (std::size_t side = 0; side < 2; ++side)
                for (std::size_t i = 0; i < smear[side].size(); ++i)
                    smear[side][i] = Allpass<> { { d.smear[side][i], d.smearCoefficient } };
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            const units::Hertz rate { sampleRate };
            for (std::size_t side = 0; side < 2; ++side)
            {
                predelay[side].prepare (c);
                for (auto& s : smear[side])
                    s.prepare (c);
            }
            for (auto& line : lines)
                line.prepare (units::toSamples (expanseLimits::longestDelay + desc.excursion, rate) + units::Samples { 8.0 });

            limiter.prepare (sampleRate, desc.limitRelease.value);
            limiter.setShape (desc.limitKnee, desc.limitCeiling);
            smoothing = 1.0 - std::exp (-tickSamples / (0.05 * sampleRate));
            fadeStep = static_cast<float> (1.0 / (0.1 * sampleRate));
            set (settings);
            reset();
        }

        void reset()
        {
            for (std::size_t side = 0; side < 2; ++side)
            {
                predelay[side].reset();
                cut[side].reset();
                for (auto& s : smear[side])
                    s.reset();
            }
            // The lines are up to 34 MB: too much to clear on the audio
            // thread. What was written before now is never read instead.
            written = 0.0;
            states = {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                phases[i] = static_cast<double> (i) / fdnLines;
            limiter.reset();
            tick = 0;
            fade = 1.0f;
            now = target;
            current = old = wantedLengths();
            aim();
            values = next;
        }

        // Once per block. Only changes numbers: each then moves with a 50 ms
        // time constant, but Delay and Warp, which crossfade over 100 ms.
        void set (const ExpanseSettings& s)
        {
            settings = s;
            for (auto& p : predelay)
                p.setLength (s.predelay);
            const auto unit = [] (float x) { return static_cast<double> (std::clamp (x, 0.0f, 1.0f)); };
            target.decay = std::log (std::max (0.05, s.decayTime.value));
            target.tone = std::log (std::clamp (s.tone.value, 20.0, 20000.0));
            target.lowCut = std::log (std::clamp (s.lowCut.value, 20.0, 2000.0));
            target.density = unit (s.density);
            target.drift = unit (s.drift);
            target.width = unit (s.width);
            delay = std::clamp (s.delay.value, expanseLimits::shortestDelay.value, expanseLimits::longestDelay.value);
            warp = unit (s.warp);
        }

        WetParts processParts (float left, float right)
        {
            if (tick == 0)
                control();
            const auto t = static_cast<float> (tick + 1) / static_cast<float> (tickSamples);
            tick = (tick + 1) % tickSamples;
            const auto at = [t] (float a, float b) { return a + t * (b - a); };

            std::array<float, 2> in { left, right };
            const auto plain = at (values.plain, next.plain), smeared = at (values.smeared, next.smeared);
            for (std::size_t side = 0; side < 2; ++side)
            {
                const auto x = static_cast<float> (cut[side].process (static_cast<double> (predelay[side].process (in[side]))));
                auto y = x;
                for (auto& s : smear[side])
                    y = s.process (y);
                in[side] = plain * x + smeared * y;
            }

            std::array<float, fdnLines> v {};
            std::array<float, 2> out {};
            const auto fading = fade < 1.0f;
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                const auto moved = static_cast<double> (at (values.offset[i], next.offset[i]));
                auto x = read (i, current[i] + moved);
                if (fading)
                {
                    const auto before = read (i, old[i] + moved);
                    x = before + fade * (x - before);
                }
                const auto pole = at (values.pole[i], next.pole[i]);
                states[i] = x + pole * (states[i] - x);
                v[i] = at (values.gain[i], next.gain[i]) * states[i];
                out[i % 2] += at (values.hear[i], next.hear[i]) * v[i];
            }
            if (fading)
                fade = std::min (1.0f, fade + fadeStep);

            const Turn mixing { at (values.mixing.cosine, next.mixing.cosine), at (values.mixing.sine, next.mixing.sine) };
            turn<2> (v, mixing);
            turn<4> (v, mixing);
            turn<8> (v, mixing);

            auto peak = 0.0f;
            std::array<float, fdnLines> w {};
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                w[i] = v[i ^ 1] + at (values.enter[i], next.enter[i]) * in[i % 2];
                peak = std::max (peak, std::abs (w[i]));
            }
            const auto limited = limiter.gainFor (peak);
            for (std::size_t i = 0; i < fdnLines; ++i)
                lines[i].write (limited * w[i]);
            written += 1.0;

            const auto same = at (values.same, next.same), cross = at (values.cross, next.cross);
            return { 0.0f, same * out[0] + cross * out[1], same * out[1] + cross * out[0] };
        }

        // The loudest signal in the lines of late, against the limit's knee.
        float tankLevel() const { return limiter.lastLevel(); }

    private:
        static constexpr int tickSamples = 32;

        // The settings as they move: times and frequencies as logarithms.
        struct Moving
        {
            double decay = 0.0, tone = 0.0, lowCut = 0.0, density = 0.0, drift = 0.0, width = 0.0;
        };

        // What the samples use, at one tick.
        struct Values
        {
            std::array<float, fdnLines> gain {}, pole {}, enter {}, hear {}, offset {};
            Turn mixing;
            float plain = 1.0f, smeared = 0.0f, same = 1.0f, cross = 0.0f;
        };

        // Nothing, from before the last reset.
        float read (std::size_t i, double position) const
        {
            return position + 3.0 <= written ? lines[i].read<interpolation::Lagrange6> (position) : 0.0f;
        }

        std::array<double, fdnLines> wantedLengths() const
        {
            std::array<double, fdnLines> l {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                l[i] = std::round (delay * std::pow (desc.ratios[i % 2][i / 2], warp) * sampleRate);
            return l;
        }

        // Every 32 samples: one step of each setting, and of each line's drift.
        void control()
        {
            values = next;

            const auto towards = [this] (double& x, double to) { x += smoothing * (to - x); };
            towards (now.decay, target.decay);
            towards (now.tone, target.tone);
            towards (now.lowCut, target.lowCut);
            towards (now.density, target.density);
            towards (now.drift, target.drift);
            towards (now.width, target.width);

            // A new Delay or Warp; a change during a fade waits for its end.
            if (fade >= 1.0f)
                if (const auto wanted = wantedLengths(); wanted != current)
                {
                    old = current;
                    current = wanted;
                    fade = 0.0f;
                }

            // Half speed at Drift 0, so that a little drift is slow too.
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                phases[i] += desc.rates[i].value * (0.5 + 0.5 * now.drift) * tickSamples / sampleRate;
                phases[i] -= std::floor (phases[i]);
            }
            aim();
        }

        void aim()
        {
            const units::Seconds decay { std::exp (now.decay) };
            const units::Hertz tone { std::exp (now.tone) };
            const auto angle = now.density * 0.25 * std::numbers::pi;
            next.mixing = Turn::at (angle);

            // A steady sound builds up more in a longer tail and in shorter
            // lines. The input makes up for half of that, in decibels.
            const auto input = static_cast<double> (desc.inputScale)
                             * std::pow (desc.levelDecay.value / decay.value * delay / desc.levelDelay.value, 0.25);

            for (std::size_t side = 0; side < 2; ++side)
            {
                // A second direction to listen in, at right angles to the
                // still one, so that equal lines are silent in it.
                std::array<double, expanseSide> still {}, other {};
                auto along = 0.0, power = 0.0;
                for (std::size_t j = 0; j < expanseSide; ++j)
                {
                    still[j] = expanseStill (j, angle);
                    other[j] = static_cast<double> (hadamardSign (side == 0 ? 3 : 5, j));
                    along += other[j] * still[j];
                }
                for (std::size_t j = 0; j < expanseSide; ++j)
                {
                    other[j] -= along * still[j];
                    power += other[j] * other[j];
                }
                const auto across = static_cast<double> (desc.across) * std::sin (2.0 * angle) / std::sqrt (power);

                for (std::size_t j = 0; j < expanseSide; ++j)
                {
                    const auto i = 2 * j + side;
                    const auto length = old[i] + static_cast<double> (fade) * (current[i] - old[i]);
                    const auto gain = decayGainForLoop (units::Seconds { length / sampleRate }, decay);
                    next.gain[i] = gain;
                    next.pole[i] = static_cast<float> (absorptionPole (gain, tone, sampleRate, units::Hertz { 19999.0 }));
                    next.enter[i] = static_cast<float> (input * still[j]);
                    next.hear[i] = static_cast<float> (static_cast<double> (desc.outputScale) * (still[j] + across * other[j]));
                    next.offset[i] = static_cast<float> (now.drift * std::min (desc.excursion.value * sampleRate, desc.largestShare * std::min (old[i], current[i]))
                                                         * std::sin (2.0 * std::numbers::pi * phases[i]));
                }
            }

            next.plain = static_cast<float> (std::cos (now.density * 0.5 * std::numbers::pi));
            next.smeared = static_cast<float> (std::sin (now.density * 0.5 * std::numbers::pi));
            next.same = static_cast<float> (0.5 * (1.0 + now.width));
            next.cross = static_cast<float> (0.5 * (1.0 - now.width));

            // Off is 20 Hz, not nothing: DC would pile up in a long tail.
            const auto highpass = biquad::highpass (units::Hertz { std::exp (now.lowCut) }, sampleRate);
            for (auto& f : cut)
                f.set (highpass);
        }

        ExpanseDescription desc;
        ExpanseSettings settings;
        double sampleRate = 48000.0;

        std::array<Delay<interpolation::Linear>, 2> predelay;
        std::array<Biquad, 2> cut;
        std::array<std::array<Allpass<>, 4>, 2> smear;
        std::array<DelayLine, fdnLines> lines;
        std::array<float, fdnLines> states {};
        SoftLimiter limiter;

        Moving target, now;
        Values values, next;
        double delay = 0.6, warp = 0.6;
        std::array<double, fdnLines> current {}, old {}, phases {};
        double written = 0.0;                          // samples since the last reset
        float fade = 1.0f, fadeStep = 1.0f / 4800.0f;
        int tick = 0;
        double smoothing = 0.01;
    };
}
