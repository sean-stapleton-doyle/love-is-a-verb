#pragma once

#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// How the delay lines of a reverb move: each on a slow sine of its own
// (docs/lfos.md, "Rate and Depth in Ambient and Expanse").

namespace liv::dsp
{
    // The most that a moving line may bend the pitch on one pass, as a share
    // of the speed of sound through it: 2%, or 35 cents.
    inline constexpr double largestBend = 0.02;

    template <std::size_t N>
    class LineMotion
    {
    public:
        // `speeds` matter only against each other: Rate is their average.
        LineMotion (const std::array<units::Hertz, N>& speeds, units::Seconds excursion) : furthest (excursion.value)
        {
            auto sum = 0.0;
            for (const auto s : speeds)
                sum += s.value;
            rooms.fill (furthest);
            for (std::size_t i = 0; i < N; ++i)
                ratios[i] = speeds[i].value * static_cast<double> (N) / sum;
        }

        void set (units::Hertz rate, float depth)
        {
            target = { std::max (0.0, rate.value), static_cast<double> (std::clamp (depth, 0.0f, 1.0f)) };
        }

        // The furthest that each line has room to move, either way.
        void setRoom (std::size_t i, units::Seconds room) { rooms[i] = std::max (0.0, room.value); }

        void reset()
        {
            now = target;
            for (std::size_t i = 0; i < N; ++i)
            {
                phases[i] = static_cast<double> (i) / static_cast<double> (N);
                swings[i] = wantedSwing (i);
            }
        }

        // On by `time`, with Rate and Depth `smoothing` of the way to where
        // they are going. A line's swing grows and shrinks no faster than the
        // largest bend, and it speeds up only as far as its swing allows, so
        // that turning either knob doesn't swoop the pitch.
        void advance (units::Seconds time, double smoothing)
        {
            now.rate += smoothing * (target.rate - now.rate);
            now.depth += smoothing * (target.depth - now.depth);
            for (std::size_t i = 0; i < N; ++i)
            {
                const auto speed = ratios[i] * now.rate, allowed = largestBend / (2.0 * std::numbers::pi);
                phases[i] += (speed * swings[i] > allowed ? allowed / swings[i] : speed) * time.value;
                phases[i] -= std::floor (phases[i]);
                swings[i] += std::clamp (wantedSwing (i) - swings[i], -largestBend * time.value, largestBend * time.value);
            }
        }

        units::Seconds offset (std::size_t i) const
        {
            return { std::min (swings[i], rooms[i]) * std::sin (2.0 * std::numbers::pi * phases[i]) };
        }

        double ratio (std::size_t i) const { return ratios[i]; }

    private:
        struct Moving
        {
            double rate = 0.0, depth = 0.0;
        };

        // Depth's share of the furthest a line may go: as far as it has room,
        // or as the largest bend allows at this speed.
        double wantedSwing (std::size_t i) const
        {
            const auto speed = 2.0 * std::numbers::pi * ratios[i] * now.rate;
            const auto reach = std::min (furthest, rooms[i]);
            return now.depth * (reach * speed > largestBend ? largestBend / speed : reach);
        }

        double furthest;
        std::array<double, N> ratios {}, phases {}, swings {}, rooms {};
        Moving now, target;
    };
}
