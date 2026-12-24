#pragma once

#include "../dsp/Gerzon.h"

// Gerzon network descriptions: data only (docs/domain-model.md,
// "Descriptions and processors"; docs/gerzon.md, "Description"). Each is
// checked at compile time.

namespace liv::algorithms
{
    // Gerzon, "Synthetic stereo reverberation, part two", Studio Sound,
    // January 1972, fig. 5, in its simplest stereo form: two channels, four
    // incommensurable lines. He gives the averages, about 20 ms for the
    // short unit and 100 ms for the long; the lengths are derived here, near
    // those averages and prime in samples at 48 kHz. The short lines average
    // 22.5 ms, not 20, so that both stay at least 10 ms at Size 0.5.
    // 45° spreads fastest.
    // At Balance 0 the direct gain is 0.8, so 36% of the output's energy is
    // reverberation, the lower end of his example.
    inline constexpr dsp::GerzonDescription gerzonStereo {
        .shortDelays = {{ units::samplesAt (977, 48000), units::samplesAt (1187, 48000) }},
        .longDelays = {{ units::samplesAt (4283, 48000), units::samplesAt (5323, 48000) }},
        .longAngleDegrees = 45.0,
        .largestSpreadDegrees = 45.0,
        .smallestBalanceDirect = 0.8f,

        // Measured with these delays at Size 1 and 48 kHz, Damping off: the
        // late tail's decay time (-35 to -55 dB) for inner times from 0.05 s
        // up by 1.25 and Balance in eighths (docs/gerzon.md, "Decay"). The
        // flat start of each row below Balance 1 is the outer loop's floor.
        // Regenerate it whenever the delays change: the test "the late tail
        // falls at Decay" fails if it is stale.
        .decay = {
            .firstInner = 0.05,
            .innerRatio = 1.25,
            .late = {{
            { 3.765f, 3.783f, 3.798f, 3.834f, 3.894f, 3.963f, 4.022f, 4.045f, 4.035f, 3.991f,
              3.938f, 3.902f, 3.866f, 3.858f, 3.847f, 3.853f, 3.820f, 3.829f, 3.855f, 3.878f,
              5.506f, 9.290f, 14.093f, 19.989f, 26.925f, 34.526f, 42.159f, 49.103f, 54.778f },   // Balance 0.000
            { 2.356f, 2.361f, 2.376f, 2.403f, 2.440f, 2.483f, 2.515f, 2.536f, 2.526f, 2.502f,
              2.465f, 2.434f, 2.422f, 2.424f, 2.417f, 2.417f, 2.402f, 2.490f, 3.943f, 6.577f,
              9.924f, 14.168f, 19.368f, 25.313f, 31.531f, 37.385f, 42.298f, 45.976f, 48.464f },   // Balance 0.125
            { 1.624f, 1.637f, 1.666f, 1.696f, 1.710f, 1.736f, 1.759f, 1.774f, 1.779f, 1.756f,
              1.726f, 1.713f, 1.682f, 1.685f, 1.675f, 1.679f, 2.267f, 3.960f, 6.158f, 9.022f,
              12.689f, 17.148f, 22.192f, 27.390f, 32.174f, 36.066f, 38.873f, 40.697f, 41.783f },   // Balance 0.250
            { 1.204f, 1.208f, 1.219f, 1.245f, 1.272f, 1.284f, 1.303f, 1.314f, 1.307f, 1.295f,
              1.285f, 1.283f, 1.262f, 1.250f, 1.275f, 2.136f, 3.533f, 5.361f, 7.795f, 10.916f,
              14.716f, 19.012f, 23.443f, 27.518f, 30.818f, 33.172f, 34.673f, 35.556f, 36.039f },   // Balance 0.375
            { 0.938f, 0.934f, 0.934f, 0.931f, 0.942f, 0.975f, 0.990f, 0.985f, 0.986f, 0.964f,
              0.961f, 0.948f, 0.962f, 1.074f, 1.877f, 3.000f, 4.519f, 6.561f, 9.211f, 12.471f,
              16.202f, 20.101f, 23.740f, 26.726f, 28.868f, 30.235f, 31.026f, 31.456f, 31.673f },   // Balance 0.500
            { 0.657f, 0.663f, 0.675f, 0.702f, 0.712f, 0.742f, 0.754f, 0.755f, 0.764f, 0.749f,
              0.732f, 0.746f, 0.923f, 1.595f, 2.498f, 3.741f, 5.436f, 7.674f, 10.482f, 13.774f,
              17.311f, 20.726f, 23.618f, 25.753f, 27.128f, 27.921f, 28.345f, 28.553f, 28.648f },   // Balance 0.625
            { 0.485f, 0.481f, 0.492f, 0.533f, 0.537f, 0.560f, 0.576f, 0.574f, 0.565f, 0.545f,
              0.543f, 0.817f, 1.348f, 2.066f, 3.078f, 4.470f, 6.346f, 8.751f, 11.665f, 14.924f,
              18.216f, 21.164f, 23.455f, 24.989f, 25.882f, 26.347f, 26.563f, 26.655f, 26.682f },   // Balance 0.750
            { 0.407f, 0.407f, 0.407f, 0.433f, 0.407f, 0.438f, 0.403f, 0.364f, 0.398f, 0.433f,
              0.746f, 1.149f, 1.716f, 2.536f, 3.672f, 5.232f, 7.283f, 9.845f, 12.844f, 16.048f,
              19.120f, 21.688f, 23.531f, 24.650f, 25.230f, 25.490f, 25.585f, 25.607f, 25.595f },   // Balance 0.875
            { 0.000f, 0.074f, 0.074f, 0.104f, 0.167f, 0.209f, 0.261f, 0.349f, 0.494f, 0.705f,
              1.008f, 1.462f, 2.110f, 3.038f, 4.333f, 6.070f, 8.316f, 11.052f, 14.152f, 17.347f,
              20.268f, 22.570f, 24.093f, 24.924f, 25.296f, 25.425f, 25.445f, 25.423f, 25.386f },   // Balance 1.000
            }},
        },
    };

    static_assert (dsp::isValid (gerzonStereo));
}
