#pragma once

#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// The host's tempo and position, and times given as note lengths
// (docs/clouds-rings-beads.md, "Timing" and "Taps"). Plain data: the
// processor fills it from the host once a block.

namespace liv::dsp
{
    struct Transport
    {
        double tempo = 120.0;     // beats (quarter notes) a minute; the last one known
        double position = 0.0;    // of the block's first sample, in quarter notes
        bool playing = false;     // false as well when the host gives no position
        double bar = 4.0;         // how many quarter notes a bar holds: 3.5 in 7/8

        double quartersPerSecond() const { return tempo / 60.0; }
    };

    // Note lengths, in quarter notes. T is a triplet, D dotted.
    namespace notes
    {
        inline constexpr double half = 2.0;
        inline constexpr double quarterDotted = 1.5;
        inline constexpr double quarter = 1.0;
        inline constexpr double quarterTriplet = 2.0 / 3.0;
        inline constexpr double eighthDotted = 0.75;
        inline constexpr double eighth = 0.5;
        inline constexpr double eighthTriplet = 1.0 / 3.0;
        inline constexpr double sixteenth = 0.25;
        inline constexpr double sixteenthTriplet = 1.0 / 6.0;
        inline constexpr double thirtySecond = 0.125;
    }

    // When grains are born: at random or evenly, Density times a second, or
    // on each multiple of a note length. The order is the parameter's.
    enum class Timing { random, even, half, quarter, quarterTriplet, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtySecond };

    // Each Timing's note length in quarter notes; 0 for the first two.
    inline constexpr std::array<double, 10> timingNotes {
        0.0, 0.0, notes::half, notes::quarter, notes::quarterTriplet, notes::eighth,
        notes::eighthTriplet, notes::sixteenth, notes::sixteenthTriplet, notes::thirtySecond
    };

    constexpr double noteOf (Timing t) { return timingNotes[static_cast<std::size_t> (t)]; }

    // The time between taps: free, or a note length.
    enum class TapSync { free, half, quarterDotted, quarter, quarterTriplet, eighthDotted, eighth, eighthTriplet, sixteenth };

    inline constexpr std::array<double, 9> tapSyncNotes {
        0.0, notes::half, notes::quarterDotted, notes::quarter, notes::quarterTriplet,
        notes::eighthDotted, notes::eighth, notes::eighthTriplet, notes::sixteenth
    };

    constexpr double noteOf (TapSync s) { return tapSyncNotes[static_cast<std::size_t> (s)]; }

    // The note lengths of every other time control (docs/buffer-and-sync.md,
    // "Sync"). The order is the parameters'. A later one goes on the end.
    enum class Sync
    {
        free, thirtySecond, sixteenthTriplet, sixteenth, sixteenthDotted, eighthTriplet, eighth, eighthDotted,
        quarterTriplet, quarter, quarterDotted, halfTriplet, half, halfDotted,
        oneBar, twoBars, fourBars, eightBars, sixteenBars, thirtyTwoBars
    };
    inline constexpr std::size_t syncCount = 20;

    // In quarter notes; 0 for Free. `bar` is how many a bar holds.
    constexpr double noteOf (Sync s, double bar)
    {
        constexpr std::array<double, 14> lengths {
            0.0, notes::thirtySecond, notes::sixteenthTriplet, notes::sixteenth, 0.375, notes::eighthTriplet, notes::eighth,
            notes::eighthDotted, notes::quarterTriplet, notes::quarter, notes::quarterDotted, 4.0 / 3.0, notes::half, 3.0
        };
        const auto i = static_cast<std::size_t> (s);
        return i < lengths.size() ? lengths[i] : i < syncCount ? bar * static_cast<double> (1 << (i - lengths.size())) : 0.0;
    }

    // The times a control can take.
    struct TimeLimits
    {
        units::Seconds shortest, longest;
    };

    // A note's length made to fit: halved or doubled until it does, so that it
    // stays on the beat. Every control's range is wider than two to one, so
    // one always fits. ui/src/sync.ts does the same.
    constexpr units::Seconds fitted (units::Seconds length, const TimeLimits& limits)
    {
        constexpr auto slack = 1.0e-9;   // a note exactly at an end fits
        while (length.value > limits.longest.value * (1.0 + slack))
            length.value *= 0.5;
        while (length.value > 0.0 && length.value < limits.shortest.value * (1.0 - slack))
            length.value *= 2.0;
        return length;
    }

    // The nearest multiple of a note, 0 included, that isn't past the end.
    inline units::Seconds snapped (units::Seconds time, units::Seconds note, units::Seconds end)
    {
        const auto most = std::floor (end.value / note.value * (1.0 + 1.0e-9));
        return { note.value * std::min (std::round (time.value / note.value), most) };
    }
}
