#pragma once

#include "../dsp/Expanse.h"

#include <algorithm>

// Expanse descriptions: data only (docs/expanse.md). Derived for this plugin,
// not taken from a source.

namespace liv::algorithms
{
    inline constexpr dsp::ExpanseDescription expanse {
        .excursion = units::Seconds { 0.008 },
        .largestShare = 0.1,
        // No two are equal, so the lines never move together.
        .speeds = {{ { 0.31 }, { 0.13 }, { 0.37 }, { 0.07 }, { 0.23 }, { 0.40 }, { 0.17 }, { 0.28 },
                     { 0.10 }, { 0.34 }, { 0.20 }, { 0.05 }, { 0.26 }, { 0.15 }, { 0.38 }, { 0.12 } }},
        .smear = {{ {{ { 0.0131 }, { 0.0227 }, { 0.0373 }, { 0.0601 } }},
                    {{ { 0.0139 }, { 0.0211 }, { 0.0397 }, { 0.0577 } }} }},
        .smearCoefficient = { 0.6f },
        // Ambient's (Source/algorithms/Ambients.h).
        .bloom = {{ { {{ { 0.0131 }, { 0.0227 }, { 0.0373 }, { 0.0601 } }}, { 0.6f }, { 4.0 }, 11 },
                    { {{ { 0.0139 }, { 0.0211 }, { 0.0397 }, { 0.0577 } }}, { 0.6f }, { 4.0 }, 12 } }},
        .across = 2.5f,
        .inputScale = 0.25f,
        .outputScale = 2.6f,
        .levelDecay = units::Seconds { 20.0 },
        .levelDelay = units::Seconds { 0.6 },
        .limitKnee = 0.7f,
        .limitCeiling = 1.5f,
        .limitRelease = units::Seconds { 0.3 },
    };

    static_assert (dsp::isValid (expanse));

    // Uneven steps that differ between the sides, so that few echoes meet.
    inline constexpr std::array<std::array<double, dsp::expanseSide>, 2> expanseSpread
        {{ {{ 1.0, 0.8713, 0.7391, 0.6317, 0.5279, 0.4457, 0.3691, 0.3083 }},
           {{ 1.0, 0.9287, 0.8039, 0.6833, 0.5741, 0.4871, 0.4073, 0.3347 }} }};

    // The styles, in the order of params::ExpanseStyle
    // (docs/algorithms-and-styles.md, "Styles").
    inline constexpr std::array expanseStyles {
        // Wide.
        dsp::ExpanseStyle { .ratios = expanseSpread },
        // Gather: echoes that start apart and multiply.
        dsp::ExpanseStyle { .ratios = expanseSpread, .smear = 0.0f },
        // Cluster: short lines beside the main one.
        dsp::ExpanseStyle { .ratios = {{ {{ 1.0, 0.4127, 0.3011, 0.2203, 0.1607, 0.1171, 0.0853, 0.0619 }},
                                         {{ 1.0, 0.4583, 0.3391, 0.2467, 0.1831, 0.1319, 0.0967, 0.0701 }} }},
                            .level = 0.82f },
        // Swell: no attack.
        dsp::ExpanseStyle { .ratios = expanseSpread, .smear = 0.0f, .swell = 2.5 },
        // Twins: echoes in pairs.
        dsp::ExpanseStyle { .ratios = expanseSpread, .twin = 0.375, .twinLevel = 0.8f },
        // Halo: an echo with a reverb round it. The last four of a side are the reverb.
        dsp::ExpanseStyle { .ratios = {{ {{ 1.0, 0.8713, 0.7391, 0.6317, 0.1130, 0.0691, 0.0419, 0.0257 }},
                                         {{ 1.0, 0.9287, 0.8039, 0.6833, 0.0991, 0.0607, 0.0367, 0.0233 }} }},
                            .smear = 0.0f, .halves = true, .send = 0.5f, .reverb = 1.0f, .reverbDecay = 0.25, .level = 0.66f },
    };

    static_assert (std::ranges::all_of (expanseStyles, [] (const auto& s) { return dsp::isValid (s, expanse); }));
}
