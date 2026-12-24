#pragma once

#include "../dsp/Fdn.h"
#include "Moorers.h"

// FDN descriptions: data only (docs/domain-model.md, "Descriptions and
// processors"; docs/fdn.md, "Description"). Each is checked at compile time.

namespace liv::algorithms
{
    // Sixteen lines from 30 to 100 ms, spaced geometrically and rounded to a
    // prime number of samples at 48 kHz. Derived for this plugin, not taken
    // from a source: Stautner and Puckette's four lines were 66 to 97 ms
    // (docs/fdn.md, "Delay lines"). The early reflections are the Moorer
    // algorithm's; the excursion is the plate's 0.5 ms; the rate ratios spread
    // from 0.7 to 1.3 so that no two lines move together.
    inline constexpr dsp::FdnDescription fdnHall {
        .early = moorerHall.early,
        .delays = {{
            units::samplesAt (1439, 48000), units::samplesAt (1559, 48000),
            units::samplesAt (1693, 48000), units::samplesAt (1831, 48000),
            units::samplesAt (1987, 48000), units::samplesAt (2153, 48000),
            units::samplesAt (2333, 48000), units::samplesAt (2521, 48000),
            units::samplesAt (2741, 48000), units::samplesAt (2963, 48000),
            units::samplesAt (3209, 48000), units::samplesAt (3491, 48000),
            units::samplesAt (3769, 48000), units::samplesAt (4091, 48000),
            units::samplesAt (4423, 48000), units::samplesAt (4799, 48000),
        }},
        .excursion = Seconds { 0.0005 },
        .rateRatios = { 0.70, 1.21, 0.86, 1.30, 0.78, 1.13, 0.94, 1.25,
                        0.74, 1.17, 0.90, 1.04, 0.82, 1.09, 0.98, 0.72 },
    };

    static_assert (dsp::isValid (fdnHall));
}
