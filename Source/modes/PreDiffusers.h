#pragma once

#include "../dsp/PreDiffuser.h"

// Pre-diffuser descriptions: data only (docs/domain-model.md, "Descriptions
// and processors"). Each is checked at compile time.

namespace liv::modes
{
    // The first granular pre-diffuser. 2.5 s of history covers the furthest
    // source position (1 s + 1 s of spray) with a 200 ms grain at two octaves
    // down falling a further 150 ms behind. The envelope settings are the
    // shapes' defaults: Gaussian width 1/6, Tukey taper 0.5, expodec attack
    // 2% and rate 5.
    inline constexpr dsp::PreDiffuserDescription granularPreDiffuser {
        .history = units::Seconds { 2.5 },
        .dcCutoff = units::Hertz { 20.0 },
        .envelopes = {},
    };

    static_assert (dsp::isValid (granularPreDiffuser));
}
