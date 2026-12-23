#pragma once

#include "Random.h"
#include "Units.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

// Slow curves that move other controls (docs/lfos.md, "The LFOs").

namespace liv::dsp
{
    enum class LfoShape { sine, triangle, random };

    // The controls an LFO can move. The order is the parameter's.
    enum class LfoTarget { off, mix, tone, lowCut, width, echoDensity, shimmer, grainPosition, grainDensity, grainPitch };
    inline constexpr std::size_t lfoTargetCount = 10;

    // One curve between -1 and 1. Every shape starts from 0.
    class Lfo
    {
    public:
        explicit Lfo (std::uint64_t seedToUse) : seed (seedToUse), random (seedToUse) {}

        void reset()
        {
            random.reseed (seed);
            phase = 0.0;
            from = 0.0;
            to = random.bipolar();
        }

        void advance (units::Hertz rate, units::Seconds time)
        {
            phase += rate.value * time.value;
            while (phase >= 1.0)
            {
                phase -= 1.0;
                from = to;
                to = random.bipolar();
            }
        }

        double value (LfoShape shape) const
        {
            switch (shape)
            {
                case LfoShape::triangle:
                    return phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0;
                case LfoShape::random:   // level at both ends, so the joins have no corner
                    return from + (to - from) * (0.5 - 0.5 * std::cos (std::numbers::pi * phase));
                case LfoShape::sine:
                    break;
            }
            return std::sin (2.0 * std::numbers::pi * phase);
        }

        // For the page: where in its cycle it is, 0 to 1, and the two values
        // that Random glides between.
        double place() const { return phase; }
        double glideFrom() const { return from; }
        double glideTo() const { return to; }

    private:
        std::uint64_t seed;
        Random random;
        double phase = 0.0, from = 0.0, to = 0.0;
    };

    // An LFO as the page draws it.
    struct LfoView
    {
        float value = 0.0f, phase = 0.0f, from = 0.0f, to = 0.0f;
    };

    struct LfoSettings
    {
        units::Hertz rate { 0.05 };
        LfoShape shape = LfoShape::sine;
        float amount = 0.25f;                   // -1..1
        LfoTarget target = LfoTarget::off;
    };

    // An LFO with its Amount and Target. A new Target or Shape waits until
    // the LFO has faded out, over 20 ms, and then fades back in.
    class RoutedLfo
    {
    public:
        explicit RoutedLfo (std::uint64_t seed) : lfo (seed) {}

        void set (const LfoSettings& s) { wanted = s; }

        void reset()
        {
            lfo.reset();
            now = wanted;
            fade = 1.0;
        }

        void advance (units::Seconds time)
        {
            now.rate = wanted.rate;
            lfo.advance (now.rate, time);
            now.amount += static_cast<float> (1.0 - std::exp (-time.value / 0.05)) * (wanted.amount - now.amount);

            const auto step = time.value / 0.02;
            const auto changing = now.target != wanted.target || now.shape != wanted.shape;
            fade = std::clamp (fade + (changing ? -step : step), 0.0, 1.0);
            if (changing && fade <= 0.0)
            {
                now.target = wanted.target;
                now.shape = wanted.shape;
            }
        }

        LfoTarget target() const { return now.target; }

        // Where the curve is, -1 to 1, and how far that moves the target, as
        // a share of its knob's travel: half of it at Amount 1.
        float position() const { return static_cast<float> (fade * lfo.value (now.shape)); }
        float push() const { return 0.5f * now.amount * position(); }

        LfoView view() const
        {
            return { position(), static_cast<float> (lfo.place()), static_cast<float> (lfo.glideFrom()), static_cast<float> (lfo.glideTo()) };
        }

    private:
        Lfo lfo;
        LfoSettings wanted, now;
        double fade = 1.0;
    };
}
