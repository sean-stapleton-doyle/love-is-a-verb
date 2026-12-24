#pragma once

#include "../dsp/Expanse.h"

// Expanse descriptions: data only (docs/expanse.md). Derived for this plugin,
// not taken from a source.

namespace liv::algorithms
{
    inline constexpr dsp::ExpanseDescription expanseWide {
        // Uneven steps that differ between the sides, so that few echoes meet.
        .ratios = {{ {{ 1.0, 0.8713, 0.7391, 0.6317, 0.5279, 0.4457, 0.3691, 0.3083 }},
                     {{ 1.0, 0.9287, 0.8039, 0.6833, 0.5741, 0.4871, 0.4073, 0.3347 }} }},
        .excursion = units::Seconds { 0.008 },
        .largestShare = 0.1,
        // No two are equal, so the lines never move together.
        .speeds = {{ { 0.31 }, { 0.13 }, { 0.37 }, { 0.07 }, { 0.23 }, { 0.40 }, { 0.17 }, { 0.28 },
                     { 0.10 }, { 0.34 }, { 0.20 }, { 0.05 }, { 0.26 }, { 0.15 }, { 0.38 }, { 0.12 } }},
        .smear = {{ {{ { 0.0131 }, { 0.0227 }, { 0.0373 }, { 0.0601 } }},
                    {{ { 0.0139 }, { 0.0211 }, { 0.0397 }, { 0.0577 } }} }},
        .smearCoefficient = { 0.6f },
        .across = 2.5f,
        .inputScale = 0.25f,
        .outputScale = 2.6f,
        .levelDecay = units::Seconds { 20.0 },
        .levelDelay = units::Seconds { 0.6 },
        .limitKnee = 0.7f,
        .limitCeiling = 1.5f,
        .limitRelease = units::Seconds { 0.3 },
    };

    static_assert (dsp::isValid (expanseWide));
}
