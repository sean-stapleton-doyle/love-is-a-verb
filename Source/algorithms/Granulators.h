#pragma once

#include "../dsp/Granulator.h"

// Granulator descriptions: data only (docs/domain-model.md, "Descriptions
// and processors"). Each is checked at compile time.

namespace liv::algorithms
{
    // The diffuser's delays and coefficient are those of Mutable Instruments
    // Clouds (Copyright 2014 Emilie Gillet, MIT licence;
    // clouds/dsp/fx/diffuser.h), given there in samples at 32 kHz.
    constexpr units::Seconds clouds (double samples) { return { samples / 32000.0 }; }

    // The granulator. 66 s of history covers the longest Buffer (60 s) with
    // 2 s of spray and a 2 s grain read backwards, which falls a further 4 s
    // behind (docs/buffer-and-sync.md, "Buffer").
    inline constexpr dsp::GranulatorDescription granulator {
        .history = units::Seconds { 66.0 },
        .dcCutoff = units::Hertz { 20.0 },
        .largestFeedbackGain = 1.5f,
        .feedbackKnee = 0.5f,
        .feedbackCeiling = 1.0f,
        .feedbackRelease = units::Seconds { 0.2 },
        .diffusionLeft = {{ clouds (126.0), clouds (180.0), clouds (269.0), clouds (444.0) }},
        .diffusionRight = {{ clouds (151.0), clouds (205.0), clouds (245.0), clouds (405.0) }},
        .diffusionCoefficient = units::Coefficient { 0.625f },
    };

    static_assert (dsp::isValid (granulator));
}
