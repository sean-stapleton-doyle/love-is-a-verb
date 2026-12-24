#pragma once

#include "../dsp/Moorer.h"

// Moorer descriptions: data only (docs/domain-model.md, "Descriptions and
// processors"; docs/moorer.md, "Description"). Each is checked at compile time.

namespace liv::algorithms
{
    using units::Coefficient;
    using units::Gain;
    using units::Hertz;
    using units::Seconds;

    // Moorer 1979, "About This Reverberation Business", table 3 and the
    // 19-tap Boston Symphony Hall early pattern; the six lowpass combs of
    // fig. 12 and the 6 ms allpass.
    //
    // Moorer gives each comb's lowpass as a pole g1 at 25 kHz: 0.24, 0.26,
    // 0.28, 0.29, 0.30 and 0.32. A one-pole with its pole at g1 has the cutoff
    // -ln(g1) 25000 / (2 pi), stored here so the description holds at any rate.
    //
    // The stereo spread is Freeverb's 23 samples at 44.1 kHz, not Moorer's:
    // his design is mono (docs/moorer.md, "Signal flow").
    inline constexpr dsp::MoorerDescription moorerHall {
        .early = {{
            { Seconds { 0.0 },    Gain { 1.0f } },
            { Seconds { 0.0043 }, Gain { 0.841f } },
            { Seconds { 0.0215 }, Gain { 0.504f } },
            { Seconds { 0.0225 }, Gain { 0.491f } },
            { Seconds { 0.0268 }, Gain { 0.379f } },
            { Seconds { 0.0270 }, Gain { 0.380f } },
            { Seconds { 0.0298 }, Gain { 0.346f } },
            { Seconds { 0.0458 }, Gain { 0.289f } },
            { Seconds { 0.0485 }, Gain { 0.272f } },
            { Seconds { 0.0572 }, Gain { 0.192f } },
            { Seconds { 0.0587 }, Gain { 0.193f } },
            { Seconds { 0.0595 }, Gain { 0.217f } },
            { Seconds { 0.0612 }, Gain { 0.181f } },
            { Seconds { 0.0707 }, Gain { 0.180f } },
            { Seconds { 0.0708 }, Gain { 0.181f } },
            { Seconds { 0.0726 }, Gain { 0.176f } },
            { Seconds { 0.0741 }, Gain { 0.142f } },
            { Seconds { 0.0753 }, Gain { 0.167f } },
            { Seconds { 0.0797 }, Gain { 0.134f } },
        }},
        .combs = {{
            { Seconds { 0.050 }, Hertz { 5678.3 } },
            { Seconds { 0.056 }, Hertz { 5359.8 } },
            { Seconds { 0.061 }, Hertz { 5065.0 } },
            { Seconds { 0.068 }, Hertz { 4925.3 } },
            { Seconds { 0.072 }, Hertz { 4790.5 } },
            { Seconds { 0.078 }, Hertz { 4533.7 } },
        }},
        .allpass = { Seconds { 0.006 }, Coefficient { 0.7f } },
        .stereoSpread = units::samplesAt (23, 44100),
    };

    static_assert (dsp::isValid (moorerHall));

    // The poles Moorer published, at the rate he published them, for the
    // test that checks the cutoffs above.
    inline constexpr double moorerPoleRate = 25000.0;
    inline constexpr std::array<double, dsp::moorerCombs> moorerPoles { 0.24, 0.26, 0.28, 0.29, 0.30, 0.32 };
}
