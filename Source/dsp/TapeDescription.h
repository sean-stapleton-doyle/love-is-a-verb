#pragma once

#include "Spring.h"
#include "Units.h"

#include <array>
#include <cstddef>

// The tape echo's description (docs/tape-echo.md, "Description"): data the
// transport, the tape, the filters and the springs are prepared from. The
// research behind every number is in docs/Space_Echo_Design_Research.md.

namespace liv::dsp
{
    //==========================================================================
    // Description (docs/tape-echo.md, "Description")
    //==========================================================================

    inline constexpr std::size_t tapeHeadCount = 3;

    struct TapeEchoDescription
    {
        std::array<units::Seconds, tapeHeadCount> headDelaysAtFastest;   // each head's delay at the fastest speed
        double fastestSpeed = 0.40;      // m/s
        double slowestSpeed = 0.156;     // m/s
        units::Seconds tapeLength;       // how much the tape's buffers hold
        units::Seconds motorUp, motorDown;
        double capstanRadius = 0.002;    // m
        double pinchRollerRadius = 0.008;
        double largestFlutter = 0.0015;  // each part's fundamental at Wow and flutter 1, a fraction of speed
        double largestDrift = 0.003;     // the drift's standard deviation at Wow and flutter 1
        units::Hertz driftCutoff;
        double lossPerSpeed = 30000.0;   // κ: the playback loss's cutoff per m/s
        units::Hertz recordLow, recordHigh;
        units::Hertz bassCorner, trebleCorner;
        float curveGain = 0.63f;         // g: 3% third harmonic for a full-scale sine at Tape drive 0 dB
        float largestLoopGain = 1.5f;    // β at Intensity 1
        float limitKnee = 0.7f;          // the echo's soft limit: the level where it starts to bend
        float limitCeiling = 1.0f;       // and the level it never passes
        units::Seconds limitRelease;     // how fast the gain comes back
        std::array<SpringDescription, 2> springs;
    };

    // Distance from the record head to head k, in metres.
    constexpr double headDistance (const TapeEchoDescription& d, std::size_t head)
    {
        return d.headDelaysAtFastest[head].value * d.fastestSpeed;
    }

    // Checked at compile time (docs/tape-echo.md, "Checks on the description").
    constexpr bool isValid (const TapeEchoDescription& d)
    {
        for (std::size_t k = 0; k < tapeHeadCount; ++k)
            if (d.headDelaysAtFastest[k].value <= 0.0 || (k > 0 && ! (d.headDelaysAtFastest[k - 1] < d.headDelaysAtFastest[k])))
                return false;

        if (d.slowestSpeed <= 0.0 || ! (d.slowestSpeed < d.fastestSpeed))
            return false;

        // The longest delay at the slowest speed, with 2% for flutter, fits
        // the tape.
        const auto longest = headDistance (d, tapeHeadCount - 1) / d.slowestSpeed;
        if (longest * 1.02 >= d.tapeLength.value)
            return false;

        if (d.motorUp.value <= 0.0 || d.motorDown.value <= 0.0 || d.capstanRadius <= 0.0 || d.pinchRollerRadius <= 0.0)
            return false;
        if (d.largestFlutter < 0.0 || d.largestDrift < 0.0 || d.driftCutoff.value <= 0.0)
            return false;

        if (d.recordLow.value <= 0.0 || ! (d.recordLow.value < d.recordHigh.value) || d.recordHigh.value >= 20000.0)
            return false;
        if (d.lossPerSpeed <= 0.0 || d.lossPerSpeed * d.fastestSpeed >= 20000.0)
            return false;
        if (d.bassCorner.value <= 0.0 || ! (d.bassCorner.value < d.trebleCorner.value) || d.trebleCorner.value >= 20000.0)
            return false;
        if (d.curveGain <= 0.0f || d.largestLoopGain <= 0.0f)
            return false;
        if (d.limitKnee <= 0.0f || ! (d.limitKnee < d.limitCeiling) || d.limitRelease.value <= 0.0)
            return false;

        for (const auto& s : d.springs)
            if (! isValid (s))
                return false;
        return true;
    }
}
