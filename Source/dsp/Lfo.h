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

    // A shape at a place in its cycle, 0 to 1. Random glides between two values.
    inline double lfoCurve (LfoShape shape, double phase, double from, double to)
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

        double value (LfoShape shape) const { return lfoCurve (shape, phase, from, to); }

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

    // A curve that follows the song (docs/buffer-and-sync.md, "LFOs"). Its
    // place counts cycles from the song's start, and Random's values come from
    // the cycle's number, so the same bar always sounds the same.
    class SongLfo
    {
    public:
        explicit SongLfo (std::uint64_t seedToUse) : seed (seedToUse) {}

        void moveTo (double newPlace) { cycles = newPlace; }
        void advance (double by) { cycles += by; }
        double place() const { return cycles; }

        double phase() const { return cycles - std::floor (cycles); }
        double glideFrom() const { return valueOf (0); }
        double glideTo() const { return valueOf (1); }
        double value (LfoShape shape) const
        {
            return shape == LfoShape::random ? lfoCurve (shape, phase(), glideFrom(), glideTo()) : lfoCurve (shape, phase(), 0.0, 0.0);
        }

    private:
        // The value that the cycle after this many more starts from.
        double valueOf (std::int64_t later) const
        {
            const auto number = static_cast<std::uint64_t> (static_cast<std::int64_t> (std::floor (cycles)) + later);
            Random random { (seed ^ number) * 0x9E3779B97F4A7C15ull };
            random.nextBits();   // neighbouring numbers give unrelated values after one step
            return random.bipolar();
        }

        std::uint64_t seed;
        double cycles = 0.0;
    };

    // Where the song is, for the LFOs that follow it.
    struct SongPlace
    {
        double quarters = 0.0;
        bool playing = false;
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
        double cycle = 0.0;                     // synced: a cycle's length in quarter notes, with rate the same at the tempo. 0 is free
    };

    // An LFO with its Amount and Target. A new Target or Shape waits until
    // the LFO has faded out, over 20 ms, and then fades back in. So does a
    // jump in the song while it is synced, and a change to or from a note.
    class RoutedLfo
    {
    public:
        explicit RoutedLfo (std::uint64_t seed) : lfo (seed), song (seed) {}

        void set (const LfoSettings& s) { wanted = s; }

        void reset()
        {
            lfo.reset();
            song.moveTo (0.0);
            now = wanted;
            fade = 1.0;
            fresh = true;
        }

        // place is where the song is now; a free LFO doesn't need it.
        void advance (units::Seconds time, const SongPlace& place = {})
        {
            now.rate = wanted.rate;
            const auto moves = now.rate.value * time.value;
            if (now.cycle > 0.0)
                song.advance (moves);
            else
                lfo.advance (now.rate, time);

            // Synced, it is where the song is. While the host is stopped it runs on
            // from there. Two steps of slack: rounding isn't a jump.
            auto jumped = false;
            if (now.cycle > 0.0 && wanted.cycle > 0.0 && place.playing)
            {
                const auto there = place.quarters / wanted.cycle;
                if (fresh || std::abs (there - song.place()) <= 2.0 * moves)
                    song.moveTo (there);
                else
                    jumped = true;
            }
            fresh = false;

            now.amount += static_cast<float> (1.0 - std::exp (-time.value / 0.05)) * (wanted.amount - now.amount);

            const auto step = time.value / 0.02;
            const auto changing = now.target != wanted.target || now.shape != wanted.shape || (now.cycle > 0.0) != (wanted.cycle > 0.0) || jumped;
            fade = std::clamp (fade + (changing ? -step : step), 0.0, 1.0);
            if (changing && fade <= 0.0)
            {
                now.target = wanted.target;
                now.shape = wanted.shape;
                now.cycle = wanted.cycle;
                if (now.cycle > 0.0)
                    song.moveTo (place.quarters / now.cycle);
            }
        }

        LfoTarget target() const { return now.target; }

        // Where the curve is, -1 to 1, and how far that moves the target, as
        // a share of its knob's travel: half of it at Amount 1.
        float position() const { return static_cast<float> (fade * (now.cycle > 0.0 ? song.value (now.shape) : lfo.value (now.shape))); }
        float push() const { return 0.5f * now.amount * position(); }

        LfoView view() const
        {
            if (now.cycle > 0.0)
                return { position(), static_cast<float> (song.phase()), static_cast<float> (song.glideFrom()), static_cast<float> (song.glideTo()) };
            return { position(), static_cast<float> (lfo.place()), static_cast<float> (lfo.glideFrom()), static_cast<float> (lfo.glideTo()) };
        }

    private:
        Lfo lfo;
        SongLfo song;
        LfoSettings wanted, now;
        double fade = 1.0;
        bool fresh = true;   // the first step takes the song's place without a fade
    };
}
