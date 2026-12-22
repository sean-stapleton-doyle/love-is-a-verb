#pragma once

#include "Bloom.h"
#include "Fdn.h"
#include "Filters.h"
#include "ModeCrossfade.h"
#include "PitchShifter.h"
#include "Saturation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// The ambient reverb (docs/ambient.md): a slow swell into a wide tank of 16
// drifting lines, with a pitch shifter inside its loop.
//
//   L, R → Predelay → Low cut → Bloom → 16 lines → absorption_i → s → L, R
//                                          ↑                      │
//                                          └── Shimmer ← Hadamard ┘
//
// Left enters by the even lines and right by the odd, and each comes out
// louder on its own side; the matrix mixes them from the second pass on.
//
// Hold with Play over (docs/expanse.md, "Play over") turns one step of the
// matrix to 0 degrees, which splits the tank into two halves of eight lines:
// one holds, and the other goes on hearing, climbing and fading.

namespace liv::dsp
{
    struct AmbientDescription
    {
        std::array<units::Seconds, fdnLines> delays;
        units::Seconds excursion;                      // at Drift 1
        std::array<units::Hertz, fdnLines> rates;      // at Drift 1
        std::array<BloomDescription, 2> bloom;         // left, right
        units::Seconds shimmerWindow;
        units::Hertz shimmerLowpass;                   // before each shifter
        units::Hertz shimmerHighpass;                  // after it: what Octave down leaves below hearing
        float ownSide;                                 // 0 both sides alike .. 1 only its own
        float inputScale, outputScale;
        units::Seconds levelDecay;                     // the Decay the levels are set at
        units::Seconds latency;                        // from the last tap to the tail's loudest
        float limitKnee, limitCeiling;
        units::Seconds limitRelease;
    };

    namespace ambientLimits
    {
        inline constexpr double smallestSize = 0.5, largestSize = 1.5;
        inline constexpr units::Seconds longestPredelay { 0.5 };
    }

    constexpr bool isValid (const AmbientDescription& d)
    {
        for (std::size_t i = 0; i < fdnLines; ++i)
        {
            if (! (d.delays[i].value * ambientLimits::smallestSize > d.excursion.value + 0.001))
                return false;
            if (i > 0 && ! (d.delays[i - 1].value < d.delays[i].value))
                return false;
            if (! (d.rates[i].value > 0.0))
                return false;
        }
        return d.excursion.value > 0.0 && d.shimmerWindow.value > 0.0 && d.ownSide >= 0.0f && d.ownSide <= 1.0f
            && d.inputScale > 0.0f && d.outputScale > 0.0f && d.limitKnee > 0.0f && d.limitCeiling > d.limitKnee;
    }

    enum class Interval { octaveUp, fifthUp, octaveAndFifth, octaveDown };

    struct AmbientSettings
    {
        units::Seconds predelay {};
        units::Seconds decayTime { 12.0 };
        units::Seconds bloom { 0.8 };
        float shimmer = 0.25f;                  // 0..1
        Interval interval = Interval::octaveUp;
        units::Hertz tone { 5000.0 };           // the half-decay frequency; 20 kHz is open
        units::Hertz lowCut { 100.0 };          // 20 Hz is off
        float drift = 0.5f;                     // 0..1
        double size = 1.0;                      // 0.5..1.5
        float width = 1.0f;                     // 0..1
        bool hold = false;
        bool playOver = false;                  // while held, half the tank stays live
    };

    class AmbientReverb
    {
    public:
        explicit AmbientReverb (const AmbientDescription& d)
            : desc (d),
              predelay { Delay<interpolation::Linear> { {}, ambientLimits::longestPredelay }, Delay<interpolation::Linear> { {}, ambientLimits::longestPredelay } },
              bloom { Bloom { d.bloom[0] }, Bloom { d.bloom[1] } },
              shifters { PitchShifter { d.shimmerWindow }, PitchShifter { d.shimmerWindow } }
        {
            const auto own = std::sqrt (1.0f + d.ownSide), across = std::sqrt (1.0f - d.ownSide);
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                const auto left = i % 2 == 0;
                leftTaps[i] = (left ? own : across) * hadamardSign (4, i);
                rightTaps[i] = (left ? across : own) * hadamardSign (8, i);
            }
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            const units::Hertz rate { sampleRate };
            for (std::size_t side = 0; side < 2; ++side)
            {
                predelay[side].prepare (c);
                bloom[side].prepare (c);
                shifters[side].prepare (c);
                const auto low = biquad::lowpass ({ std::min (desc.shimmerLowpass.value, 0.45 * sampleRate) }, sampleRate);
                shimmerLow[side].set (low);
                shimmerHigh[side].set (biquad::highpass (desc.shimmerHighpass, sampleRate));
            }
            for (auto& line : lines)
                line.prepare (units::toSamples (desc.delays.back() * ambientLimits::largestSize + desc.excursion, rate) + units::Samples { 8.0 });

            limiter.prepare (sampleRate, desc.limitRelease.value);
            limiter.setShape (desc.limitKnee, desc.limitCeiling);
            smoothing = 1.0 - std::exp (-tickSamples / (0.05 * sampleRate));
            holdStep = 1.0 / std::max (1.0, 0.05 * sampleRate / tickSamples);
            glide = 0.05 * tickSamples;
            set (settings);
            reset();
        }

        void reset()
        {
            for (std::size_t side = 0; side < 2; ++side)
            {
                predelay[side].reset();
                bloom[side].reset();
                shifters[side].reset();
                shimmerLow[side].reset();
                shimmerHigh[side].reset();
                cut[side].reset();
            }
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                lines[i].reset();
                states[i] = 0.0f;
                phases[i] = static_cast<double> (i) / fdnLines;
            }
            limiter.reset();
            tick = 0;
            now = target;
            aim (now);
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                lengths[i] = wantedLength (i);
                positions[i] = lengths[i] + offset (i);
            }
            values = next;
            nextPositions = positions;
        }

        // Once per block. Only changes numbers; every setting then moves to
        // its new value with a 50 ms time constant, in steps of 32 samples
        // joined by straight lines, so the block size can't be heard.
        void set (const AmbientSettings& s)
        {
            settings = s;
            for (auto& p : predelay)
                p.setLength (s.predelay);
            // The diffuser and the lines add their own to the swell, so the
            // taps are shorter by nearly that much: by all of it for a long
            // Bloom, and by less for a short one, down to no taps at 0.
            const auto own = desc.latency.value, wanted = std::max (0.0, s.bloom.value);
            for (auto& b : bloom)
                b.setLength (units::Seconds { std::sqrt (wanted * wanted + own * own) - own });

            const auto unit = [] (float x) { return static_cast<double> (std::clamp (x, 0.0f, 1.0f)); };
            target.decay = std::log (std::max (0.05, s.decayTime.value));
            target.tone = std::log (std::clamp (s.tone.value, 20.0, 20000.0));
            target.lowCut = std::log (std::clamp (s.lowCut.value, 20.0, 2000.0));
            target.shimmer = unit (s.shimmer);
            target.drift = unit (s.drift);
            target.width = unit (s.width);
            target.hold = s.hold ? 1.0 : 0.0;
            target.split = s.hold && s.playOver ? 1.0 : 0.0;
            size = std::clamp (s.size, ambientLimits::smallestSize, ambientLimits::largestSize);

            const auto up = s.interval == Interval::octaveDown ? -12.0 : 12.0;
            shifters[0].setPitch (s.interval == Interval::fifthUp ? 7.0 : up);
            shifters[1].setPitch (s.interval == Interval::fifthUp || s.interval == Interval::octaveAndFifth ? 7.0 : up);
        }

        WetParts processParts (float left, float right)
        {
            if (tick == 0)
                control();
            const auto t = static_cast<float> (tick + 1) / static_cast<float> (tickSamples);
            tick = (tick + 1) % tickSamples;
            const auto at = [t] (float a, float b) { return a + t * (b - a); };

            // The input closes for Hold on both sides of the bloom: nothing
            // new gets in, and what was played over a hold isn't heard after.
            // With Play over it closes for the held half only.
            const auto gate = at (values.input, next.input);
            const auto open = at (values.open, next.open);
            std::array<float, 2> in { left, right };
            for (std::size_t side = 0; side < 2; ++side)
            {
                const auto x = open * predelay[side].process (in[side]);
                in[side] = gate * bloom[side].process (static_cast<float> (cut[side].process (static_cast<double> (x))));
            }

            std::array<float, fdnLines> v {};
            auto outLeft = 0.0f, outRight = 0.0f;
            const auto makeUp = at (values.makeUp, next.makeUp);
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                const auto position = positions[i] + static_cast<double> (t) * (nextPositions[i] - positions[i]);
                const auto x = lines[i].read<interpolation::Lagrange6> (position);
                const auto pole = at (values.pole[i], next.pole[i]);
                states[i] = x + pole * (states[i] - x);
                v[i] = at (values.gain[i], next.gain[i]) * states[i];
                const auto heard = inLiveHalf (i) ? v[i] : makeUp * v[i];
                outLeft += leftTaps[i] * heard;
                outRight += rightTaps[i] * heard;
            }

            const std::array shares { at (values.heldShare, next.heldShare), at (values.liveShare, next.liveShare) };
            turningMatrix (v, { Turn {}, { at (values.apart.cosine, next.apart.cosine), at (values.apart.sine, next.apart.sine) }, Turn {}, Turn {} });
            shimmer (v, at (values.stay, next.stay), at (values.climb, next.climb), shares);

            auto peak = 0.0f;
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                v[i] += shares[inLiveHalf (i)] * inputSigns[i] * in[i % 2];
                peak = std::max (peak, std::abs (v[i]));
            }
            // What is played over a hold can't press the held half down.
            const auto limited = limiter.gainFor (peak);
            const auto limitedHeld = 1.0f + at (values.joined, next.joined) * (limited - 1.0f);
            for (std::size_t i = 0; i < fdnLines; ++i)
                lines[i].write ((inLiveHalf (i) ? limited : limitedHeld) * v[i]);

            const auto same = desc.outputScale * at (values.same, next.same);
            const auto cross = desc.outputScale * at (values.cross, next.cross);
            return { 0.0f, same * outLeft + cross * outRight, same * outRight + cross * outLeft };
        }

        // The loudest signal in the tank of late, against the limit's knee.
        float tankLevel() const { return limiter.lastLevel(); }
        const AmbientDescription& description() const { return desc; }

    private:
        static constexpr int tickSamples = 32;

        // The settings as they move: times and frequencies as logarithms.
        struct Moving
        {
            double decay = 0.0, tone = 0.0, lowCut = 0.0, shimmer = 0.0, drift = 0.0, width = 0.0, hold = 0.0, split = 0.0;
        };

        // What the samples use, at one tick.
        struct Values
        {
            std::array<float, fdnLines> gain {}, pole {};
            float input = 0.0f, open = 1.0f, stay = 1.0f, climb = 0.0f, same = 1.0f, cross = 0.0f;
            Turn apart;                                // the step that splits the tank
            float heldShare = 1.0f, liveShare = 1.0f;  // of the input and of Shimmer; the squares add to 2
            float makeUp = 1.0f;                       // the held half has half of the sound
            float joined = 1.0f;                       // 1 one tank .. 0 two halves
        };

        // The halves differ in bit 1 of a line's number: each has left and
        // right lines, and lengths from the whole spread.
        static constexpr std::size_t inLiveHalf (std::size_t i) { return (i >> 1) & 1; }

        static constexpr auto inputSigns = hadamardRow<fdnLines> (2);
        static constexpr auto shimmerSigns = hadamardRow<fdnLines> (6);

        double wantedLength (std::size_t i) const { return desc.delays[i].value * size * sampleRate; }

        double offset (std::size_t i) const
        {
            return now.drift * desc.excursion.value * sampleRate * std::sin (2.0 * std::numbers::pi * phases[i]);
        }

        // Every 32 samples: one step of each setting, and of each line's drift.
        void control()
        {
            values = next;
            positions = nextPositions;

            const auto towards = [this] (double& x, double to) { x += smoothing * (to - x); };
            towards (now.decay, target.decay);
            towards (now.tone, target.tone);
            towards (now.lowCut, target.lowCut);
            towards (now.shimmer, target.shimmer);
            towards (now.drift, target.drift);
            towards (now.width, target.width);
            const auto step = [this] (double& x, double to) { x = x < to ? std::min (to, x + holdStep) : std::max (to, x - holdStep); };
            step (now.hold, target.hold);
            step (now.split, target.split);

            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                // A new Size stretches the lines, at up to 5% of the speed of
                // sound through them, rather than jumping.
                lengths[i] += std::clamp (wantedLength (i) - lengths[i], -glide, glide);
                // Half speed at Drift 0, so that a little drift is slow too.
                phases[i] += desc.rates[i].value * (0.5 + 0.5 * now.drift) * tickSamples / sampleRate;
                phases[i] -= std::floor (phases[i]);
                nextPositions[i] = lengths[i] + offset (i);
            }
            aim (now);
        }

        void aim (const Moving& m)
        {
            const units::Seconds decay { std::exp (m.decay) };
            const units::Hertz tone { std::exp (m.tone) };
            const auto held = 1.0 - m.hold;                    // how free the held half is
            const auto free = 1.0 - m.hold * (1.0 - m.split);  // and the live half, or the whole tank without Play over

            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                const auto gain = decayGainForLoop (units::Seconds { lengths[i] / sampleRate }, decay);
                const auto own = inLiveHalf (i) ? free : held;
                next.gain[i] = static_cast<float> (1.0 - own * (1.0 - static_cast<double> (gain)));
                next.pole[i] = static_cast<float> (own * absorptionPole (gain, tone, sampleRate, units::Hertz { 19999.0 }));
            }

            // A steady sound builds up more in a longer tail. The input makes
            // up for half of that, in decibels.
            next.input = static_cast<float> (free * static_cast<double> (desc.inputScale) * std::pow (desc.levelDecay.value / decay.value, 0.25));
            next.open = static_cast<float> (free);
            const auto angle = free * m.shimmer * 0.5 * std::numbers::pi;
            next.stay = static_cast<float> (std::cos (angle));
            next.climb = static_cast<float> (std::sin (angle));
            next.same = static_cast<float> (0.5 * (1.0 + m.width));
            next.cross = static_cast<float> (0.5 * (1.0 - m.width));

            const auto splitAngle = (1.0 - m.split) * 0.25 * std::numbers::pi;
            next.apart = Turn::at (splitAngle);
            next.heldShare = static_cast<float> (std::numbers::sqrt2 * std::sin (splitAngle));
            next.liveShare = static_cast<float> (std::numbers::sqrt2 * std::cos (splitAngle));
            next.makeUp = static_cast<float> (1.0 + m.split * (std::numbers::sqrt2 - 1.0));
            next.joined = static_cast<float> (1.0 - m.split);

            // Off is 20 Hz, not nothing: DC would pile up in a long tail.
            const auto highpass = biquad::highpass (units::Hertz { std::exp (m.lowCut) }, sampleRate);
            for (auto& f : cut)
                f.set (highpass);
        }

        // Two of the tank's 16 directions, one on each side's lines, turn
        // towards their own shifted copies. What climbs is taken from what
        // stays (docs/ambient.md, "Shimmer").
        void shimmer (std::array<float, fdnLines>& v, float stay, float climb, const std::array<float, 2>& shares)
        {
            constexpr auto unit = 0.35355339f;   // 1 / sqrt (8 lines a side)
            std::array<float, 2> p {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                p[i % 2] += unit * shares[inLiveHalf (i)] * shimmerSigns[i] * v[i];

            for (std::size_t side = 0; side < 2; ++side)
            {
                const auto low = static_cast<float> (shimmerLow[side].process (static_cast<double> (p[side])));
                const auto high = static_cast<float> (shimmerHigh[side].process (static_cast<double> (shifters[side].process (low))));
                p[side] = unit * (stay * p[side] + climb * high - p[side]);
            }
            for (std::size_t i = 0; i < fdnLines; ++i)
                v[i] += shares[inLiveHalf (i)] * shimmerSigns[i] * p[i % 2];
        }

        AmbientDescription desc;
        AmbientSettings settings;
        double sampleRate = 48000.0;

        std::array<Delay<interpolation::Linear>, 2> predelay;
        std::array<Biquad, 2> cut;
        std::array<Bloom, 2> bloom;
        std::array<DelayLine, fdnLines> lines;
        std::array<float, fdnLines> states {}, leftTaps {}, rightTaps {};
        std::array<Biquad, 2> shimmerLow, shimmerHigh;
        std::array<PitchShifter, 2> shifters;
        SoftLimiter limiter;

        Moving target, now;
        Values values, next;
        double size = 1.0;
        std::array<double, fdnLines> lengths {}, phases {}, positions {}, nextPositions {};
        int tick = 0;
        double smoothing = 0.01, holdStep = 0.01, glide = 1.6;
    };
}
