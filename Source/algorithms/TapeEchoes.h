#pragma once

#include "../dsp/TapeDescription.h"

// Tape echo descriptions: data only (docs/domain-model.md, "Descriptions and
// processors"; docs/tape-echo.md, "Description"). Checked at compile time.

namespace liv::algorithms
{
    using namespace units::literals;

    // A three-head tape echo after the RE-201 as the research describes it
    // (docs/Space_Echo_Design_Research.md). The head delays at the fastest
    // speed are the plugin manual's; the slowest speed is set so that head 1
    // reaches 177 ms, the top of its range (docs/tape-echo.md, "Speeds and
    // heads"). Flutter depths, the loss slope κ and every spring value
    // except the published chain lengths are starting points to tune by ear.
    inline constexpr dsp::TapeEchoDescription tapeEcho {
        .headDelaysAtFastest = {{ 69_ms, 131_ms, 189_ms }},
        .fastestSpeed = 0.40,
        .slowestSpeed = 0.40 * 69.0 / 177.0,
        .tapeLength = 1_s,
        .motorUp = 0.5_s,
        .motorDown = 0.9_s,
        .capstanRadius = 0.002,
        .pinchRollerRadius = 0.008,
        .largestFlutter = 0.0015,
        .largestDrift = 0.003,
        .driftCutoff = 1_Hz,
        .lossPerSpeed = 30000.0,
        .recordLow = 80_Hz,
        .recordHigh = 8000_Hz,
        .bassCorner = 300_Hz,
        .trebleCorner = 2000_Hz,
        .curveGain = 0.63f,
        .largestLoopGain = 1.5f,
        .limitKnee = 0.7f,
        .limitCeiling = 1.0f,
        .limitRelease = 0.2_s,
        .springs = {{
            { .transition = 3500_Hz, .echoPeriod = 40_ms, .decay = 2_s, .modulationDepth = units::samplesAt (8, 48000) },
            { .transition = 4300_Hz, .echoPeriod = 55_ms, .decay = 2_s, .modulationDepth = units::samplesAt (8, 48000) },
        }},
    };

    static_assert (dsp::isValid (tapeEcho));
}
