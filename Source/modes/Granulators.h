#pragma once

#include "../dsp/Granulator.h"

// Granulator descriptions: data only (docs/domain-model.md, "Descriptions
// and processors"). Each is checked at compile time.

namespace liv::modes
{
    // The granulator. 12 s of history covers the furthest source position
    // (6 s + 2 s of spray) with a 2 s grain read backwards, which falls a
    // further 4 s behind (docs/grains.md, "Longer grains and reach"). The envelope settings are the
    // shapes' defaults: Gaussian width 1/6, Tukey taper 0.5, expodec attack
    // 2% and rate 5.
    inline constexpr dsp::GranulatorDescription granulator {
        .history = units::Seconds { 12.0 },
        .dcCutoff = units::Hertz { 20.0 },
        .envelopes = {},
        .largestFeedbackGain = 1.5f,
        .feedbackKnee = 0.5f,
        .feedbackCeiling = 1.0f,
        .feedbackRelease = units::Seconds { 0.2 },
    };

    static_assert (dsp::isValid (granulator));
}
