#pragma once

#include <array>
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
}
