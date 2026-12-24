#pragma once

#include "../dsp/Resonator.h"

// Resonator descriptions: data only (docs/clouds-rings-beads.md, "Resonator
// algorithm"). Each is checked at compile time.

namespace liv::algorithms
{
    inline constexpr dsp::ResonatorDescription resonatorBank {
        .longestPredelay = units::Seconds { 0.5 },
        .highestPartial = 0.45,
        .darkest = 0.85,
        .pinkLevel = 0.55,
        .largestGain = 400.0,
        .limitKnee = 0.5f,
        .limitCeiling = 1.0f,
        .limitRelease = units::Seconds { 0.2 },
    };

    static_assert (dsp::isValid (resonatorBank));
}
