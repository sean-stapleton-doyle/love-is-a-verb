#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

// The pan of a stereo source, for grains and taps (docs/grain-wash.md,
// "Stereo history"): centred, each side reads its own channel; panned towards
// a side, that side takes s of the other channel and the other side keeps k
// of its own, with s = sin (|p| pi/2) and k = cos (|p| pi/2). That keeps the
// power of uncorrelated sides.

namespace liv::dsp
{
    struct PanGains
    {
        float leftFromLeft = 1.0f, leftFromRight = 0.0f;
        float rightFromLeft = 0.0f, rightFromRight = 1.0f;
    };

    // pan: -1 left .. 1 right.
    inline PanGains panGains (float pan)
    {
        const auto p = std::clamp (pan, -1.0f, 1.0f);
        const auto half = std::abs (p) * 0.5f * std::numbers::pi_v<float>;
        const auto s = std::sin (half), k = std::max (0.0f, std::cos (half));   // cos rounds below 0 at a hard pan
        return p <= 0.0f ? PanGains { 1.0f, s, 0.0f, k } : PanGains { k, 0.0f, s, 1.0f };
    }
}
