#pragma once

#include "../dsp/Ambient.h"

// Ambient descriptions: data only (docs/ambient.md). Derived for this
// plugin, not taken from a source.

namespace liv::algorithms
{
    // Sixteen lines from 60 to 230 ms, spaced geometrically and moved up to a
    // prime number of samples at 48 kHz. No two speeds are equal, so the lines
    // never move together.
    inline constexpr dsp::AmbientDescription ambientSpace {
        .delays = {{
            units::samplesAt (2887, 48000), units::samplesAt (3163, 48000),
            units::samplesAt (3449, 48000), units::samplesAt (3769, 48000),
            units::samplesAt (4127, 48000), units::samplesAt (4507, 48000),
            units::samplesAt (4931, 48000), units::samplesAt (5393, 48000),
            units::samplesAt (5897, 48000), units::samplesAt (6451, 48000),
            units::samplesAt (7057, 48000), units::samplesAt (7717, 48000),
            units::samplesAt (8443, 48000), units::samplesAt (9239, 48000),
            units::samplesAt (10099, 48000), units::samplesAt (11047, 48000),
        }},
        .excursion = units::Seconds { 0.008 },
        .speeds = {{ { 0.31 }, { 0.13 }, { 0.37 }, { 0.07 }, { 0.23 }, { 0.40 }, { 0.17 }, { 0.28 },
                     { 0.10 }, { 0.34 }, { 0.20 }, { 0.05 }, { 0.26 }, { 0.15 }, { 0.38 }, { 0.12 } }},
        .bloom = {{ { {{ { 0.0131 }, { 0.0227 }, { 0.0373 }, { 0.0601 } }}, { 0.6f }, { 4.0 }, 11 },
                    { {{ { 0.0139 }, { 0.0211 }, { 0.0397 }, { 0.0577 } }}, { 0.6f }, { 4.0 }, 29 } }},
        .shimmerWindow = units::Seconds { 0.12 },
        .shimmerLowpass = units::Hertz { 5000.0 },
        .shimmerHighpass = units::Hertz { 30.0 },
        .ownSide = 0.6f,
        .inputScale = 0.1f,
        .outputScale = 1.0f,
        .levelDecay = units::Seconds { 12.0 },
        .latency = units::Seconds { 0.3 },
        .limitKnee = 0.7f,
        .limitCeiling = 1.5f,
        .limitRelease = units::Seconds { 0.3 },
    };

    static_assert (dsp::isValid (ambientSpace));
}
