#pragma once

#include "../dsp/Plate.h"

// Plate descriptions: data only (docs/domain-model.md, "Descriptions and
// processors"). Each is checked at compile time.

namespace liv::algorithms
{
    using dsp::PlateLoop;
    using dsp::PlateStage;
    using units::Coefficient;
    using units::Gain;
    using units::samplesAt;

    // The rate Dattorro published his delay lengths at.
    inline constexpr double dattorroRate = 29761.0;

    constexpr units::Seconds at (double samples) { return samplesAt (samples, dattorroRate); }

    // Dattorro 1997, "Effect Design Part 1", fig. 1 and table 2.
    // Loop A is his left half (delays 4453 and 3720), loop B his right half
    // (4217 and 3163). Tap names in the paper: n24_30 = A delay 1,
    // n31_33 = A allpass, n33_39 = A delay 2, n48_54 = B delay 1,
    // n55_59 = B allpass, n59_63 = B delay 2.
    inline constexpr dsp::PlateDescription dattorroPlate {
        .diffuser = {{
            { at (142), Coefficient { 0.75f } },
            { at (107), Coefficient { 0.75f } },
            { at (379), Coefficient { 0.625f } },
            { at (277), Coefficient { 0.625f } },
        }},
        .loops = {{
            { .modulatedAllpass = { at (672), Coefficient { -0.70f } },
              .delay1 = at (4453),
              .allpass = { at (1800), Coefficient { 0.50f } },
              .delay2 = at (3720) },
            { .modulatedAllpass = { at (908), Coefficient { -0.70f } },
              .delay1 = at (4217),
              .allpass = { at (2656), Coefficient { 0.50f } },
              .delay2 = at (3163) },
        }},
        .excursion = at (16),
        .left = {{
            { PlateLoop::B, PlateStage::Delay1,  at (266),  Gain { +0.6f } },
            { PlateLoop::B, PlateStage::Delay1,  at (2974), Gain { +0.6f } },
            { PlateLoop::B, PlateStage::Allpass, at (1913), Gain { -0.6f } },
            { PlateLoop::B, PlateStage::Delay2,  at (1996), Gain { +0.6f } },
            { PlateLoop::A, PlateStage::Delay1,  at (1990), Gain { -0.6f } },
            { PlateLoop::A, PlateStage::Allpass, at (187),  Gain { -0.6f } },
            { PlateLoop::A, PlateStage::Delay2,  at (1066), Gain { -0.6f } },
        }},
        .right = {{
            { PlateLoop::A, PlateStage::Delay1,  at (353),  Gain { +0.6f } },
            { PlateLoop::A, PlateStage::Delay1,  at (3627), Gain { +0.6f } },
            { PlateLoop::A, PlateStage::Allpass, at (1228), Gain { -0.6f } },
            { PlateLoop::A, PlateStage::Delay2,  at (2673), Gain { +0.6f } },
            { PlateLoop::B, PlateStage::Delay1,  at (2111), Gain { -0.6f } },
            { PlateLoop::B, PlateStage::Allpass, at (335),  Gain { -0.6f } },
            { PlateLoop::B, PlateStage::Delay2,  at (121),  Gain { -0.6f } },
        }},
    };

    static_assert (dsp::isValid (dattorroPlate));
}
