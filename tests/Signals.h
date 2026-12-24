#pragma once

#include "../Source/dsp/AlgorithmCrossfade.h"
#include "../Source/dsp/Random.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <utility>
#include <vector>

// Signals and measurements the DSP tests share.

namespace liv::testing
{
    using dsp::Random;
    using dsp::WetParts;

    inline constexpr double tau = 2.0 * std::numbers::pi;

    inline double db (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-12)); }

    inline double level (const std::vector<float>& x, double from, double to, double rate)
    {
        auto sum = 0.0;
        const auto a = static_cast<std::size_t> (from * rate), b = std::min (x.size(), static_cast<std::size_t> (to * rate));
        for (auto i = a; i < b; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (b - a));
    }

    // The amplitude of x at one frequency over a span, under a Hann window.
    inline double toneAt (const std::vector<float>& x, double frequency, double from, double to, double rate)
    {
        const auto a = static_cast<std::size_t> (from * rate), b = static_cast<std::size_t> (to * rate);
        auto re = 0.0, im = 0.0, weights = 0.0;
        for (auto i = a; i < b; ++i)
        {
            const auto w = 0.5 - 0.5 * std::cos (tau * static_cast<double> (i - a) / static_cast<double> (b - a));
            const auto angle = tau * frequency * static_cast<double> (i) / rate;
            re += w * static_cast<double> (x[i]) * std::cos (angle);
            im += w * static_cast<double> (x[i]) * std::sin (angle);
            weights += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / weights;
    }

    // The loudest frequency near a guess, by narrowing in on it.
    inline double loudestNear (const std::vector<float>& x, double guess, double reach, double from, double to, double rate)
    {
        auto best = guess;
        for (auto step = reach / 10.0; step > guess * 1.0e-5; step /= 5.0)
        {
            auto loudest = -1.0;
            const auto centre = best;
            for (int i = -10; i <= 10; ++i)
                if (const auto level = toneAt (x, centre + i * step, from, to, rate); level > loudest)
                {
                    loudest = level;
                    best = centre + i * step;
                }
        }
        return best;
    }

    // Pink noise, by Paul Kellet's filter; of level 1 or so.
    class Pink
    {
    public:
        float next()
        {
            const auto w = noise.bipolar();
            b0 = 0.99765 * b0 + w * 0.0990460;
            b1 = 0.96300 * b1 + w * 0.2965164;
            b2 = 0.57000 * b2 + w * 1.0526913;
            return static_cast<float> (0.25 * (b0 + b1 + b2 + w * 0.1848));
        }

    private:
        Random noise { 31 };
        double b0 = 0.0, b1 = 0.0, b2 = 0.0;
    };

    struct Stereo
    {
        std::vector<float> left, right;
    };

    template <typename Algorithm>
    Stereo play (Algorithm& algorithm, double seconds, double rate, const std::function<std::pair<float, float> (double, int)>& input)
    {
        Stereo out;
        for (int n = 0; n < static_cast<int> (seconds * rate); ++n)
        {
            const auto [l, r] = input (n / rate, n);
            WetParts p;
            if constexpr (requires { algorithm.processParts (l, r); })
                p = algorithm.processParts (l, r);
            else
                p = algorithm.processParts (0.5f * (l + r));
            out.left.push_back (p.left);
            out.right.push_back (p.right);
        }
        return out;
    }
}
