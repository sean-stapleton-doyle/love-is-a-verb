#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Filters.h"
#include "Pan.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// The multitap delay (docs/clouds-rings-beads.md, "Taps"): 1 to 8 evenly
// spaced taps on the granulator's history, in place of its grains. After the
// delay of Mutable Instruments Beads (Copyright 2017 Emilie Gillet, MIT
// licence; beads/dsp/multitap_delay.h and tap.h), whose pitch shifter this
// follows: two heads half a window apart, crossfaded.

namespace liv::dsp
{
    struct TapSettings
    {
        units::Seconds time { 0.3 };   // between taps
        int count = 3;                 // 1 .. 8
        float pitch = 0.0f;            // semitones
        float filter = 0.0f;           // -1 low-pass .. 0 off .. 1 high-pass
        float width = 0.7f;            // 0 centred .. 1 hard left and right in turn
    };

    inline constexpr int largestTapCount = 8;

    // Each tap is 2 dB quieter than the one before.
    inline double tapFall (int index) { return std::pow (10.0, -0.1 * index); }

    // The filter's cutoffs: the low-pass falls from 20 kHz to 200 Hz, the
    // high-pass rises from 20 Hz to 5 kHz.
    inline units::Hertz tapLowpassCutoff (float filter)  { return { 20000.0 * std::pow (0.01, static_cast<double> (std::max (0.0f, -filter))) }; }
    inline units::Hertz tapHighpassCutoff (float filter) { return { 20.0 * std::pow (250.0, static_cast<double> (std::max (0.0f, filter))) }; }

    class MultitapDelay
    {
    public:
        void prepare (const ProcessContext& c, units::Samples historyCapacity)
        {
            sampleRate = c.sampleRate;
            window = std::round (0.06 * sampleRate);
            join = std::round (0.01 * sampleRate);
            fadeStep = static_cast<float> (1.0 / (0.05 * sampleRate));
            controlStep = static_cast<float> (1.0 / (0.02 * sampleRate));
            // The furthest a tap can sit: what else a read can add is the
            // shifter's window, the loop's join, and the head's move during
            // a crossfade.
            furthest = historyCapacity.value - window - 2.0 * join - std::ceil (0.05 * sampleRate) - 4.0;
            set (settings);
            reset();
        }

        void reset()
        {
            current = old = Heads { wantedBase, false, 0.0, 0.0, 0.0 };
            fade = 1.0f;
            gains = targets;
            shift = wantedShift;
            phase = 0.0;
            lowMix = settings.filter < 0.0f ? 1.0f : 0.0f;
            highMix = settings.filter > 0.0f ? 1.0f : 0.0f;
            for (auto* filters : { &low, &high })
                for (auto& f : *filters)
                    f.reset();
        }

        // Once per block. Only changes numbers.
        void set (const TapSettings& s)
        {
            settings = s;

            // Whole samples, so that a plain tap reads the history's own
            // samples and repeats don't dull. At least 20 ms, twice the join.
            wantedBase = std::clamp (std::round (s.time.value * sampleRate), 2.0 * join, std::max (2.0 * join, furthest));

            audible = std::clamp (s.count, 1, largestTapCount);
            audible = std::clamp (static_cast<int> (furthest / wantedBase), 1, audible);

            // Heard at a constant power, whatever their count.
            auto power = 0.0;
            for (int i = 0; i < audible; ++i)
                power += tapFall (i) * tapFall (i);
            for (int i = 0; i < largestTapCount; ++i)
            {
                const auto g = i < audible ? tapFall (i) / std::sqrt (power) : 0.0;
                const auto p = panGains (i % 2 == 0 ? -s.width : s.width);
                const auto scaled = [g] (float x) { return static_cast<float> (g) * x; };
                targets[static_cast<std::size_t> (i)] = { scaled (p.leftFromLeft), scaled (p.leftFromRight), scaled (p.rightFromLeft), scaled (p.rightFromRight) };
            }

            speed = std::exp2 (static_cast<double> (s.pitch) / 12.0);
            // Within 1% of the original speed one plain read; fully shifted from 2%.
            wantedShift = static_cast<float> (std::clamp (100.0 * (std::abs (speed - 1.0) - 0.01), 0.0, 1.0));

            const auto top = 0.45 * sampleRate;
            const auto lowpass = biquad::lowpass ({ std::min (top, tapLowpassCutoff (s.filter).value) }, sampleRate);
            const auto highpass = biquad::highpass (tapHighpassCutoff (s.filter), sampleRate);
            for (auto& f : low)
                f.set (lowpass);
            for (auto& f : high)
                f.set (highpass);
        }

        // The most a pass round the feedback can gain, at any frequency: the
        // taps' pans as 2 x 2 matrices, added as if all the taps came back in
        // step, and the larger eigenvalue of the sum.
        double gainPerPass() const
        {
            PanGains m { 0.0f, 0.0f, 0.0f, 0.0f };
            for (const auto& g : targets)
            {
                m.leftFromLeft += g.leftFromLeft;
                m.leftFromRight += g.leftFromRight;
                m.rightFromLeft += g.rightFromLeft;
                m.rightFromRight += g.rightFromRight;
            }
            const auto difference = static_cast<double> (m.leftFromLeft - m.rightFromRight);
            const auto across = static_cast<double> (m.leftFromRight) * static_cast<double> (m.rightFromLeft);
            return 0.5 * (static_cast<double> (m.leftFromLeft + m.rightFromRight) + std::sqrt (difference * difference + 4.0 * across));
        }

        // The taps' sum for this sample. Read, then write, as the grains do:
        // headStep is 1, or 0 when no sample will be written because the
        // history is frozen. Then the taps read round a loop of the last
        // count x time, or a fixed delay would read one sample for ever.
        void process (const DelayLine& historyLeft, const DelayLine& historyRight, float& left, float& right, double headStep)
        {
            const auto stopped = headStep <= 0.0;
            const Heads wanted { wantedBase, stopped, stopped ? wantedBase * audible : 0.0, 0.0, 0.0 };
            if (fade >= 1.0f && ! wanted.sameAs (current))
            {
                old = current;
                current = wanted;
                if (old.loops && current.loops)   // the new loop carries on from the same place
                    current.played = old.played, current.moved = old.moved;
                fade = 0.0f;
            }

            for (std::size_t i = 0; i < gains.size(); ++i)
            {
                approach (gains[i].leftFromLeft, targets[i].leftFromLeft);
                approach (gains[i].leftFromRight, targets[i].leftFromRight);
                approach (gains[i].rightFromLeft, targets[i].rightFromLeft);
                approach (gains[i].rightFromRight, targets[i].rightFromRight);
            }
            approach (shift, wantedShift);

            Frame out = tapsAt (current, historyLeft, historyRight);
            if (fade < 1.0f)
            {
                fade = std::min (1.0f, fade + fadeStep);
                const auto before = tapsAt (old, historyLeft, historyRight);
                out.left = before.left + fade * (out.left - before.left);
                out.right = before.right + fade * (out.right - before.right);
                old.advance (headStep);
            }
            current.advance (headStep);

            phase += (1.0 - speed) / window;
            phase -= std::floor (phase);

            approach (lowMix, settings.filter < 0.0f ? 1.0f : 0.0f);
            approach (highMix, settings.filter > 0.0f ? 1.0f : 0.0f);
            left = filtered (0, out.left);
            right = filtered (1, out.right);
        }

    private:
        struct Frame { float left = 0.0f, right = 0.0f; };

        // Where the taps read. Looping, `played` is how far round the loop
        // they have gone and `moved` how far the write head has moved since
        // it stopped (it moves again as a loop fades out after Freeze).
        struct Heads
        {
            double base = 0.0;
            bool loops = false;
            double loop = 0.0;
            double played = 0.0;
            double moved = 0.0;

            bool sameAs (const Heads& o) const { return loops == o.loops && std::abs (base - o.base) + std::abs (loop - o.loop) < 0.5; }   // whole samples

            void advance (double headStep)
            {
                played += 1.0;
                moved += headStep;
                if (loops && played >= loop)
                    played -= loop;
                if (! loops && headStep >= 1.0 && std::abs (played - moved) < 0.5)
                    played = moved = 0.0;
            }
        };

        void approach (float& value, float to) const
        {
            value = value < to ? std::min (to, value + controlStep) : std::max (to, value - controlStep);
        }

        // Both histories at `delay` behind where the heads started.
        Frame readAt (const Heads& h, double delay, const DelayLine& l, const DelayLine& r) const
        {
            using I = interpolation::Cubic;
            const auto capacity = l.capacity().value;
            if (! h.loops)
            {
                const auto d = std::clamp (delay + h.moved - h.played, I::minimumDelay, capacity);
                return { l.read<I> (d), r.read<I> (d) };
            }

            // The loop leaves out the last 10 ms, where the recording fades
            // to silence. At its end it crosses over to the 10 ms before its
            // start, so that the join is smooth.
            auto a = delay - h.played;
            while (a <= join)
                a += h.loop;
            while (a > join + h.loop)
                a -= h.loop;
            const auto d = std::min (a + h.moved, capacity);
            Frame x { l.read<I> (d), r.read<I> (d) };
            if (a < 2.0 * join)
            {
                const auto w = static_cast<float> ((a - join) / join);
                const auto e = std::min (a + h.loop + h.moved, capacity);
                x.left = w * x.left + (1.0f - w) * l.read<I> (e);
                x.right = w * x.right + (1.0f - w) * r.read<I> (e);
            }
            return x;
        }

        Frame tapsAt (const Heads& h, const DelayLine& l, const DelayLine& r) const
        {
            Frame sum;
            const auto otherPhase = phase < 0.5 ? phase + 0.5 : phase - 0.5;
            const auto weight = static_cast<float> (1.0 - std::abs (2.0 * phase - 1.0));   // the two add to 1
            // The window sits evenly round the tap, as far as the tap's time allows.
            const auto centre = std::min (0.5 * window, h.base - interpolation::Cubic::minimumDelay);

            for (std::size_t i = 0; i < gains.size(); ++i)
            {
                const auto& g = gains[i];
                const auto delay = static_cast<double> (i + 1) * h.base;
                if ((g.leftFromLeft <= 0.0f && g.rightFromRight <= 0.0f) || delay > furthest)
                    continue;

                Frame x;
                if (shift < 1.0f)
                    x = readAt (h, delay, l, r);
                if (shift > 0.0f)
                {
                    const auto a = readAt (h, delay - centre + phase * window, l, r);
                    const auto b = readAt (h, delay - centre + otherPhase * window, l, r);
                    const auto shiftedLeft = weight * a.left + (1.0f - weight) * b.left;
                    const auto shiftedRight = weight * a.right + (1.0f - weight) * b.right;
                    x.left += shift * (shiftedLeft - x.left);
                    x.right += shift * (shiftedRight - x.right);
                }
                sum.left += g.leftFromLeft * x.left + g.leftFromRight * x.right;
                sum.right += g.rightFromLeft * x.left + g.rightFromRight * x.right;
            }
            return sum;
        }

        // Both filters run all the time, so neither starts from silence; at
        // Filter 0 the signal is untouched.
        float filtered (std::size_t side, float x)
        {
            const auto l = static_cast<float> (low[side].process (static_cast<double> (x)));
            const auto h = static_cast<float> (high[side].process (static_cast<double> (x)));
            auto y = x;
            if (lowMix > 0.0f)
                y += lowMix * (l - x);
            if (highMix > 0.0f)
                y += highMix * (h - x);
            return y;
        }

        TapSettings settings;
        double sampleRate = 48000.0;
        double window = 2880.0;      // the pitch shifter's, in samples: 60 ms
        double join = 480.0;         // the loop's crossfade: 10 ms
        double furthest = 1.0e5;
        double wantedBase = 14400.0;
        int audible = 3;
        Heads current, old;
        float fade = 1.0f, fadeStep = 1.0f / 2400.0f;
        float controlStep = 1.0f / 960.0f;
        std::array<PanGains, largestTapCount> gains {}, targets {};
        double speed = 1.0, phase = 0.0;
        float shift = 0.0f, wantedShift = 0.0f;
        std::array<Biquad, 2> low, high;
        float lowMix = 0.0f, highMix = 0.0f;
    };
}
