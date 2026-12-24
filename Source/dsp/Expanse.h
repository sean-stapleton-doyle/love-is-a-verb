#pragma once

#include "Bloom.h"
#include "Fdn.h"
#include "Filters.h"
#include "LineMotion.h"
#include "AlgorithmCrossfade.h"
#include "Saturation.h"
#include "Stages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>

// Expanse (docs/expanse.md): 16 delays of up to 2 s that feed each other,
// from one clean echo to a vast wash.
//
//   L, R → Predelay → Low cut → Entry → 16 lines → absorption_i → s → L, R
//                                          ↑                      │
//                                          └─ swap ← turning matrix
//
// The even lines are the left side's and the odd ones the right side's. The
// matrix mixes the eight lines of a side, by Density, and then the sides swap.
//
// A style (docs/algorithms-and-styles.md, "Styles") is numbers: what the entry
// does (smear, swell or twin), how long the lines are, and whether they split
// into an echo and a reverb that the echo feeds. The code never asks which
// style it has.

namespace liv::dsp
{
    inline constexpr std::size_t expanseSide = fdnLines / 2;

    // What differs between the styles.
    struct ExpanseStyle
    {
        // Each line's length at Warp 1, as a share of Delay: left, right.
        std::array<std::array<double, expanseSide>, 2> ratios;
        float smear = 1.0f;            // how much of Density's smear the entry has
        double swell = 0.0;            // the entry's rise, in Delays; 0 is none
        double twin = 0.0;             // when the input enters again, in Delays; 0 is never
        float twinLevel = 0.0f;        // and how loud
        bool halves = false;           // an echo in one half of the lines, which feeds a reverb in the other
        float send = 0.0f;             // from the echo to the reverb
        float reverb = 0.0f;           // the reverb's level at Density 1
        double reverbDecay = 1.0;      // as a share of Decay
        float level = 1.0f;            // against the others
    };

    // What they share.
    struct ExpanseDescription
    {
        units::Seconds excursion;                      // at Depth 1
        double largestShare;                           // of a line that Depth may move it by
        std::array<units::Hertz, fdnLines> speeds;     // against each other: Rate is their average
        std::array<std::array<units::Seconds, 4>, 2> smear;
        units::Coefficient smearCoefficient;
        std::array<BloomDescription, 2> bloom;         // the swell: left, right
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

    constexpr bool isValid (const ExpanseStyle& s, const ExpanseDescription& d)
    {
        for (const auto& side : s.ratios)
        {
            if (side[0] < 1.0 || side[0] > 1.0)   // the first line is Delay, whatever the Warp
                return false;
            for (std::size_t j = 1; j < expanseSide; ++j)
                if (! (side[j] > 0.0 && side[j] < side[j - 1]))
                    return false;
            // Room for its motion and the interpolator in the shortest line.
            if (! (side.back() * expanseLimits::shortestDelay.value * (1.0 - d.largestShare) > 0.001))
                return false;
        }
        // The entry does one thing at a time, and a half's reverb fades no slower than its echo.
        return (s.swell <= 0.0 || s.twin <= 0.0) && s.swell >= 0.0 && s.twin >= 0.0 && s.twin < 1.0 && s.smear >= 0.0f && s.smear <= 1.0f
            && (! s.halves || (s.smear <= 0.0f && s.swell <= 0.0 && s.send > 0.0f && s.reverbDecay > 0.0 && s.reverbDecay <= 1.0)) && s.level > 0.0f;
    }

    constexpr bool isValid (const ExpanseDescription& d)
    {
        for (const auto r : d.speeds)
            if (! (r.value > 0.0))
                return false;
        return d.excursion.value > 0.0 && d.largestShare > 0.0 && d.largestShare < 1.0 && d.across >= 0.0f
            && d.inputScale > 0.0f && d.outputScale > 0.0f && d.limitKnee > 0.0f && d.limitCeiling > d.limitKnee;
    }

    // How much longer than Decay a style's sound lasts: its swell, or its twin's gap.
    inline units::Seconds expanseEntryLength (const ExpanseStyle& s, units::Seconds delay, const ExpanseDescription& d)
    {
        return { std::min (s.swell * delay.value, d.bloom[0].longest.value) + s.twin * delay.value };
    }

    struct ExpanseSettings
    {
        int style = 0;                          // its place in the list
        units::Seconds predelay {};
        units::Seconds decayTime { 20.0 };
        units::Seconds delay { 0.6 };
        float warp = 0.6f;                      // 0..1
        float density = 0.8f;                   // 0..1
        units::Hertz tone { 6000.0 };           // the half-decay frequency; 20 kHz is open
        units::Hertz lowCut { 100.0 };          // 20 Hz is off
        units::Hertz rate { 0.156 };            // the lines' motion (docs/lfos.md): its average speed
        float depth = 0.2f;                     // 0..1
        float width = 1.0f;                     // 0..1
    };

    // The angles of the matrix's three steps within a side. The first two
    // steps mix each half of the lines within itself; the third joins the halves.
    struct ExpanseAngles
    {
        double first = 0.0, second = 0.0, joint = 0.0;
    };

    // The matrix leaves one direction of a side's eight lines alone: with
    // every step at one angle, line j's share of it. The sound enters along
    // it, so equal lines make even echoes at any angle.
    inline double expanseStill (std::size_t j, const ExpanseAngles& a)
    {
        auto share = 1.0;
        for (std::size_t bit = 0; bit < 3; ++bit)
        {
            const auto angle = bit == 2 ? a.joint : j < expanseSide / 2 ? a.first : a.second;
            share *= ((j >> bit) & 1) != 0 ? std::sin (0.5 * angle) : std::cos (0.5 * angle);
        }
        return share;
    }

    class ExpanseReverb
    {
    public:
        // The styles have to outlive it: they are constants, in Source/algorithms/Expanses.h.
        ExpanseReverb (const ExpanseDescription& d, std::span<const ExpanseStyle> list)
            : desc (d), styles (list), style (list.front()),
              predelay { Delay<interpolation::Linear> { {}, expanseLimits::longestPredelay }, Delay<interpolation::Linear> { {}, expanseLimits::longestPredelay } },
              bloom { Bloom { d.bloom[0] }, Bloom { d.bloom[1] } },
              motion (d.speeds, d.excursion)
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
                bloom[side].prepare (c);
                twin[side].prepare (units::toSamples (expanseLimits::longestDelay, rate) + units::Samples { 4.0 });
            }
            for (auto& line : lines)
                line.prepare (units::toSamples (expanseLimits::longestDelay + desc.excursion, rate) + units::Samples { 8.0 });

            limiter.prepare (sampleRate, desc.limitRelease.value);
            limiter.setShape (desc.limitKnee, desc.limitCeiling);
            smoothing = 1.0 - std::exp (-tickSamples / (0.05 * sampleRate));
            fadeStep = static_cast<float> (1.0 / (0.1 * sampleRate));
            gateStep = static_cast<float> (tickSamples / (0.02 * sampleRate));
            set (settings);
            reset();
        }

        void reset()
        {
            for (std::size_t side = 0; side < 2; ++side)
            {
                predelay[side].reset();
                cut[side].reset();
            }
            place = wantedPlace;
            style = styles[place];
            clearEntry();
            // The lines are up to 34 MB: too much to clear on the audio
            // thread. What was written before now is never read instead.
            written = 0.0;
            states = {};
            limiter.reset();
            tick = 0;
            fade = 1.0f;
            now = target;
            now.level = static_cast<double> (style.level);
            changing = false;
            split = style.halves ? 1.0 : 0.0;
            next.gate = 1.0f;
            next.send = style.halves ? 1.0f : 0.0f;
            current = old = wantedLengths();
            twinNow = twinOld = wantedTwin();
            makeRoom();
            motion.reset();
            aim();
            values = next;
        }

        // Once per block. Only changes numbers: each then moves with a 50 ms
        // time constant, but Delay and Warp, which crossfade over 100 ms.
        void set (const ExpanseSettings& s)
        {
            settings = s;
            wantedPlace = s.style >= 0 && static_cast<std::size_t> (s.style) < styles.size() ? static_cast<std::size_t> (s.style) : 0;
            for (auto& p : predelay)
                p.setLength (s.predelay);
            const auto unit = [] (float x) { return static_cast<double> (std::clamp (x, 0.0f, 1.0f)); };
            target.decay = std::log (std::max (0.05, s.decayTime.value));
            target.tone = std::log (std::clamp (s.tone.value, 20.0, 20000.0));
            target.lowCut = std::log (std::clamp (s.lowCut.value, 20.0, 2000.0));
            target.density = unit (s.density);
            motion.set (s.rate, s.depth);
            target.width = unit (s.width);
            delay = std::clamp (s.delay.value, expanseLimits::shortestDelay.value, expanseLimits::longestDelay.value);
            warp = unit (s.warp);
            setSwell();
        }

        WetParts processParts (float left, float right)
        {
            if (tick == 0)
                control();
            const auto t = static_cast<float> (tick + 1) / static_cast<float> (tickSamples);
            tick = (tick + 1) % tickSamples;
            const auto at = [t] (float a, float b) { return a + t * (b - a); };

            std::array<float, 2> in { left, right };
            // The way in closes on both sides of the entry: a cleared one mustn't
            // hear a sound begin in the middle of a wave.
            const auto gate = eased (at (values.gate, next.gate));
            for (std::size_t side = 0; side < 2; ++side)
                in[side] = gate * enter (side, gate * static_cast<float> (cut[side].process (static_cast<double> (predelay[side].process (in[side])))), t);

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

            // Halved, each echo goes into the reverb, smeared; nothing comes back.
            std::array<float, 2> sent {};
            if (style.halves)
            {
                const auto open = eased (at (values.send, next.send));
                for (std::size_t side = 0; side < 2; ++side)
                {
                    sent[side] = open * v[side];
                    for (auto& s : smear[side])
                        sent[side] = s.process (sent[side]);
                    sent[side] *= style.send * open;
                }
            }

            const auto step = [&at] (const Turn& a, const Turn& b) { return Turn { at (a.cosine, b.cosine), at (a.sine, b.sine) }; };
            const auto first = step (values.first, next.first), second = step (values.second, next.second);
            std::array<float, fdnLines / 2> half {};
            for (std::size_t h = 0; h < 2; ++h)
            {
                const auto from = v.begin() + static_cast<std::ptrdiff_t> (h * half.size());
                std::copy_n (from, half.size(), half.begin());
                turn<2> (half, h == 0 ? first : second);
                turn<4> (half, h == 0 ? first : second);
                std::copy_n (half.begin(), half.size(), from);
            }
            turn<8> (v, step (values.joint, next.joint));

            auto peak = 0.0f;
            std::array<float, fdnLines> w {};
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                w[i] = v[i ^ 1] + at (values.enter[i], next.enter[i]) * in[i % 2] + (i >= fdnLines / 2 ? sent[i % 2] : 0.0f);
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
            double decay = 0.0, tone = 0.0, lowCut = 0.0, density = 0.0, width = 0.0, level = 1.0;
        };

        // What the samples use, at one tick.
        struct Values
        {
            std::array<float, fdnLines> gain {}, pole {}, enter {}, hear {}, offset {};
            Turn first, second, joint;
            float plain = 1.0f, smeared = 0.0f, same = 1.0f, cross = 0.0f;
            float gate = 1.0f, send = 0.0f;            // of the entry into the lines, and of the echo into the reverb
        };

        // A fade without corners.
        static float eased (float x) { return x * x * (3.0f - 2.0f * x); }

        // What the sound goes through before the lines.
        float enter (std::size_t side, float x, float t)
        {
            if (style.swell > 0.0)
                return bloom[side].process (x);
            if (style.twin > 0.0)
            {
                twin[side].write (x);
                if (side == 0)
                    twinWritten += 1.0;
                const auto again = [&] (double position) { return position + 1.0 <= twinWritten ? twin[side].read<interpolation::None> (position + 1.0) : 0.0f; };
                auto y = again (twinNow);
                if (fade < 1.0f)
                {
                    const auto before = again (twinOld);
                    y = before + fade * (y - before);
                }
                x = (x + style.twinLevel * y) / std::sqrt (1.0f + style.twinLevel * style.twinLevel);
            }
            if (style.halves)   // the smear is the reverb's
                return x;
            auto y = x;
            for (auto& s : smear[side])
                y = s.process (y);
            return (values.plain + t * (next.plain - values.plain)) * x + (values.smeared + t * (next.smeared - values.smeared)) * y;
        }

        void setSwell()
        {
            for (auto& b : bloom)
                b.setLength ({ std::min (style.swell * delay, desc.bloom[0].longest.value) });
        }

        void clearEntry()
        {
            for (auto& side : smear)
                for (auto& s : side)
                    s.reset();
            if (style.halves)
            {
                reverb = style.reverb;
                reverbDecay = style.reverbDecay;
            }
            setSwell();
            for (auto& b : bloom)
                b.reset();
            twinWritten = 0.0;
        }

        // Nothing, from before the last reset.
        float read (std::size_t i, double position) const
        {
            return position + 3.0 <= written ? lines[i].read<interpolation::Lagrange6> (position) : 0.0f;
        }

        std::array<double, fdnLines> wantedLengths() const
        {
            std::array<double, fdnLines> l {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                l[i] = std::round (delay * std::pow (style.ratios[i % 2][i / 2], warp) * sampleRate);
            return l;
        }

        double wantedTwin() const { return std::round (style.twin * delay * sampleRate); }

        // A new style: the way into the lines closes over 20 ms, the entry is
        // cleared and switched, and the way opens again while the lines
        // crossfade. What rings in them stays. A change during a change waits.
        void changeStyle()
        {
            if (wantedPlace != place && ! changing && fade >= 1.0f && next.gate >= 1.0f && (style.halves ? split >= 1.0 : split <= 0.0))
                changing = true;
            if (changing && fade >= 1.0f && values.gate <= 0.0f && next.gate <= 0.0f && next.send <= 0.0f)
            {
                place = wantedPlace;
                style = styles[place];
                clearEntry();
                changing = false;
            }

            // The send is open only while the halves are wholly apart: with
            // them joined it would be feedback.
            const auto towards = [] (float x, float to, float by) { return x < to ? std::min (to, x + by) : std::max (to, x - by); };
            const auto apart = style.halves ? 1.0 : 0.0;
            if (next.send <= 0.0f)
                split = static_cast<double> (towards (static_cast<float> (split), static_cast<float> (apart), 0.2f * gateStep));
            next.gate = towards (next.gate, changing ? 0.0f : 1.0f, gateStep);
            next.send = towards (next.send, style.halves && ! changing && split >= 1.0 ? 1.0f : 0.0f, gateStep);
        }

        // Every 32 samples: one step of each setting, and of the lines' motion.
        void control()
        {
            values = next;
            changeStyle();

            const auto towards = [this] (double& x, double to) { x += smoothing * (to - x); };
            towards (now.decay, target.decay);
            towards (now.tone, target.tone);
            towards (now.lowCut, target.lowCut);
            towards (now.density, target.density);
            towards (now.width, target.width);
            towards (now.level, static_cast<double> (style.level));

            // A new Delay or Warp; a change during a fade waits for its end.
            if (fade >= 1.0f)
                if (const auto wanted = wantedLengths(); wanted != current || (style.twin > 0.0 && std::abs (wantedTwin() - twinNow) > 0.5))
                {
                    old = current;
                    current = wanted;
                    twinOld = twinNow;
                    twinNow = wantedTwin();
                    fade = 0.0f;
                }

            makeRoom();
            motion.advance ({ tickSamples / sampleRate }, smoothing);
            aim();
        }

        // A line moves by no more than its share, during a crossfade too.
        void makeRoom()
        {
            for (std::size_t i = 0; i < fdnLines; ++i)
                motion.setRoom (i, { desc.largestShare * std::min (old[i], current[i]) / sampleRate });
        }

        void aim()
        {
            const units::Seconds decay { std::exp (now.decay) };
            const units::Hertz tone { std::exp (now.tone) };
            // Halved, the echo's lines don't mix, the reverb's mix fully and the halves don't meet.
            const auto angle = now.density * 0.25 * std::numbers::pi;
            const ExpanseAngles angles { (1.0 - split) * angle, angle + split * (0.25 * std::numbers::pi - angle), (1.0 - split) * angle };
            next.first = Turn::at (angles.first);
            next.second = Turn::at (angles.second);
            next.joint = Turn::at (angles.joint);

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
                    still[j] = expanseStill (j, angles);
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
                    const auto isReverb = j >= expanseSide / 2;
                    const units::Seconds lasts { decay.value * (isReverb ? 1.0 - split * (1.0 - reverbDecay) : 1.0) };
                    const auto gain = decayGainForLoop (units::Seconds { length / sampleRate }, lasts);
                    next.gain[i] = gain;
                    next.pole[i] = static_cast<float> (absorptionPole (gain, tone, sampleRate, units::Hertz { 19999.0 }));
                    next.enter[i] = static_cast<float> (input * (isReverb ? (1.0 - split) * still[j] : still[j]));
                    const auto mixed = still[j] + across * other[j];
                    const auto apart = isReverb ? static_cast<double> (reverb) * std::sin (now.density * 0.5 * std::numbers::pi) * static_cast<double> (hadamardSign (1, j)) : still[j];
                    next.hear[i] = static_cast<float> (static_cast<double> (desc.outputScale) * now.level * (mixed + split * (apart - mixed)));
                    next.offset[i] = static_cast<float> (sampleRate * motion.offset (i).value);
                }
            }

            next.plain = static_cast<float> (std::cos (now.density * static_cast<double> (style.smear) * 0.5 * std::numbers::pi));
            next.smeared = static_cast<float> (std::sin (now.density * static_cast<double> (style.smear) * 0.5 * std::numbers::pi));
            next.same = static_cast<float> (0.5 * (1.0 + now.width));
            next.cross = static_cast<float> (0.5 * (1.0 - now.width));

            // Off is 20 Hz, not nothing: DC would pile up in a long tail.
            const auto highpass = biquad::highpass (units::Hertz { std::exp (now.lowCut) }, sampleRate);
            for (auto& f : cut)
                f.set (highpass);
        }

        ExpanseDescription desc;
        std::span<const ExpanseStyle> styles;
        ExpanseStyle style;                            // the one that plays
        std::size_t place = 0, wantedPlace = 0;        // in the list
        bool changing = false;
        float reverb = 0.0f;                           // the halved style's, kept while its halves join again
        double reverbDecay = 1.0;
        double split = 0.0;                            // how far apart the halves are, 0 to 1
        ExpanseSettings settings;
        double sampleRate = 48000.0;

        std::array<Delay<interpolation::Linear>, 2> predelay;
        std::array<Biquad, 2> cut;
        std::array<std::array<Allpass<>, 4>, 2> smear;
        std::array<Bloom, 2> bloom;
        std::array<DelayLine, 2> twin;
        double twinNow = 0.0, twinOld = 0.0, twinWritten = 0.0;
        std::array<DelayLine, fdnLines> lines;
        std::array<float, fdnLines> states {};
        SoftLimiter limiter;

        Moving target, now;
        Values values, next;
        double delay = 0.6, warp = 0.6;
        LineMotion<fdnLines> motion;
        std::array<double, fdnLines> current {}, old {};
        double written = 0.0;                          // samples since the last reset
        float fade = 1.0f, fadeStep = 1.0f / 4800.0f, gateStep = 1.0f / 30.0f;
        int tick = 0;
        double smoothing = 0.01;
    };
}
