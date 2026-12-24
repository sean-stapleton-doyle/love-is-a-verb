#pragma once

#include "../dsp/Spectral.h"

// Spectral algorithm descriptions: data only (docs/clouds-rings-beads.md,
// "Spectral algorithm"). Each is checked at compile time.

namespace liv::algorithms
{
    // Frames of at least 80 ms: long enough to hold a chord's notes apart,
    // and 4096 samples at 44.1 and 48 kHz, as in Mutable Instruments Clouds.
    inline constexpr dsp::SpectralDescription spectralCloud {
        .shortestFrame = units::Seconds { 0.08 },
        .longestPredelay = units::Seconds { 0.5 },
        .dampingOff = units::Hertz { 20000.0 },
        .widestShift = 12.0,
        // Four frames a hop apart whose phases don't line up: a quarter of the
        // sum of the windows' fourth powers, 3/8.
        .incoherentPower = 0.375f,
        // Measured with noise, Smear from 0.2 to 30 s.
        .holdExcessDb = 3.5f,
    };

    static_assert (dsp::isValid (spectralCloud));
}
