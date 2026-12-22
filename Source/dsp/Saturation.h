#pragma once

#include <array>
#include <cmath>
#include <algorithm>
#include <cstddef>
#include <numbers>

// The tape echo's two curves (docs/tape-echo.md, "Preamp", "Tape curve"):
// tanh with first-order antiderivative antialiasing, and for the tape, a
// 2x oversampler around it. And its soft limit (docs/tape-echo.md, "Soft
// limit"), a gain that rides the echo's level.

namespace liv::dsp
{
    //==========================================================================
    // tanh with antiderivative antialiasing
    //==========================================================================

    // y[n] = (F (x[n]) - F (x[n-1])) / (x[n] - x[n-1]), with F = log cosh,
    // the antiderivative of tanh: the curve's output averaged over the
    // straight line between two samples, which takes most of the aliasing
    // out. Where the two samples are too close to divide, tanh at their
    // midpoint. It delays the signal by half a sample.
    class AntialiasedTanh
    {
    public:
        void reset() { last = 0.0; lastIntegral = 0.0; }

        double process (double x)
        {
            const auto integral = logCosh (x);
            const auto step = x - last;
            const auto y = std::abs (step) > 1.0e-6 ? (integral - lastIntegral) / step : std::tanh (0.5 * (x + last));
            last = x;
            lastIntegral = integral;
            return y;
        }

        static constexpr double delay = 0.5;

    private:
        // log cosh x, without overflow: |x| - log 2 + log (1 + e^-2|x|).
        static double logCosh (double x)
        {
            const auto a = std::abs (x);
            return a - std::numbers::ln2 + std::log1p (std::exp (-2.0 * a));
        }

        double last = 0.0, lastIntegral = 0.0;
    };

    //==========================================================================
    // Half-band resampling by 2
    //==========================================================================

    // A linear-phase half-band FIR, 63 taps, Kaiser window (beta 7): about
    // 70 dB of stopband, passing 20 kHz at 48 kHz. Every other tap but the
    // centre is zero. Its delay is 31 samples at the doubled rate, each way.
    class HalfBand
    {
    public:
        static constexpr std::size_t taps = 63;
        static constexpr std::size_t centre = taps / 2;   // 31

        HalfBand()
        {
            // The taps an even distance from the centre are zero, apart from
            // the centre itself: 33 remain.
            const auto beta = 7.0;
            std::size_t k = 0;
            for (std::size_t n = 0; n < taps; ++n)
            {
                if (n != centre && (n % 2) == (centre % 2))
                    continue;
                const auto m = static_cast<double> (n) - static_cast<double> (centre);
                const auto sinc = n == centre ? 0.5 : std::sin (std::numbers::pi * m / 2.0) / (std::numbers::pi * m);
                const auto r = m / static_cast<double> (centre);
                weights[k] = sinc * besselI0 (beta * std::sqrt (1.0 - r * r)) / besselI0 (beta);
                ages[k] = n;
                ++k;
            }
        }

        void reset()
        {
            history.fill (0.0);
            at = 0;
        }

        // Up: one sample in, two out (the filter's gain of 2 restores the
        // level the zeros take away).
        void up (double x, double& first, double& second)
        {
            push (x);
            push (0.0);
            first = 2.0 * convolve (1);
            second = 2.0 * convolve (0);
        }

        // Down: two samples in, one out.
        double down (double first, double second)
        {
            push (first);
            push (second);
            return convolve (0);
        }

    private:
        static constexpr std::size_t nonZero = taps / 2 + 2;   // 33: the 32 even taps and the centre
        static constexpr std::size_t length = taps + 1;

        void push (double x)
        {
            history[at] = x;
            at = (at + 1) % length;
        }

        // The filter's output `back` samples before the newest pushed: tap n
        // meets the sample n + back before the newest.
        double convolve (std::size_t back) const
        {
            auto sum = 0.0;
            for (std::size_t k = 0; k < nonZero; ++k)
                sum += weights[k] * history[(at + 2 * length - 1 - ages[k] - back) % length];
            return sum;
        }

        static double besselI0 (double x)
        {
            auto sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        }

        std::array<double, nonZero> weights {};
        std::array<std::size_t, nonZero> ages {};
        std::array<double, length> history {};
        std::size_t at = 0;
    };

    //==========================================================================
    // The preamp and the tape curve
    //==========================================================================

    // y = tanh (G x + b) - tanh (b), b = 0.1: the input stage, with a little
    // second harmonic from the offset (docs/tape-echo.md, "Preamp").
    class Preamp
    {
    public:
        static constexpr double offset = 0.1;

        void reset() { curve.reset(); }
        void setGain (double linear) { gain = linear; }

        float process (float x)
        {
            return static_cast<float> (curve.process (gain * x + offset) - std::tanh (offset));
        }

    private:
        AntialiasedTanh curve;
        double gain = 1.0;
    };

    // y = tanh (g D x) / (g D), at twice the host rate with antiderivative
    // antialiasing (docs/tape-echo.md, "Tape curve"). Its small-signal gain
    // is 1 at every drive D. It delays the signal by `latency` host samples.
    class TapeCurve
    {
    public:
        // In host samples: 31 samples each way at the doubled rate, less one
        // because the output is taken at the second of each pair, plus half
        // a sample of antialiasing. The test "the tape curve's latency"
        // measures it.
        static constexpr double latency = (2.0 * static_cast<double> (HalfBand::centre) - 1.0 + AntialiasedTanh::delay) / 2.0;

        void reset()
        {
            upsampler.reset();
            downsampler.reset();
            curve.reset();
        }

        void setCurve (float curveGain, double drive) { scale = static_cast<double> (curveGain) * drive; }

        float process (float x)
        {
            double a = 0.0, b = 0.0;
            upsampler.up (x, a, b);
            const auto ya = curve.process (scale * a) / scale;
            const auto yb = curve.process (scale * b) / scale;
            return static_cast<float> (downsampler.down (ya, yb));
        }

    private:
        HalfBand upsampler, downsampler;
        AntialiasedTanh curve;
        double scale = 0.63;
    };

    //==========================================================================
    // The soft limit
    //==========================================================================

    // A gain that rides the level, with no lookahead and no added delay.
    // The level e follows |x| at once on the way up and falls with the
    // release time on the way down. Up to the knee k the gain is 1; above it
    // the level is bent towards the ceiling C,
    //
    //   L (e) = k + (C - k) tanh ((e - k) / (C - k)),   gain = L (e) / e,
    //
    // which meets the straight line at the knee with the same slope. Since
    // e >= |x| and the gain falls as e rises, |y| <= L (|x|) <= C: no sample
    // goes past the ceiling. (L only nears C, but in float tanh rounds to 1
    // far above the knee, so a sample can land on C.)
    class SoftLimiter
    {
    public:
        void prepare (double sampleRate, double releaseSeconds)
        {
            fall = static_cast<float> (std::exp (-1.0 / (releaseSeconds * sampleRate)));
        }

        void setShape (float kneeLevel, float ceilingLevel)
        {
            knee = kneeLevel;
            span = ceilingLevel - kneeLevel;
        }

        void reset() { level = 0.0f; }

        float process (float x)
        {
            level = std::max (std::abs (x), level * fall);
            return x * gainAt (level);
        }

        // Linked: one level follower on the louder side and one gain for
        // both, so the image doesn't move as it limits.
        void processStereo (float& left, float& right)
        {
            const auto g = gainFor (std::max (std::abs (left), std::abs (right)));
            left *= g;
            right *= g;
        }

        // One sample's gain for any number of signals, from the loudest one's
        // magnitude.
        float gainFor (float peak)
        {
            level = std::max (peak, level * fall);
            return gainAt (level);
        }

        float gainAt (float e) const
        {
            if (e <= knee)
                return 1.0f;
            return (knee + span * std::tanh ((e - knee) / span)) / e;
        }

        float lastLevel() const { return level; }

    private:
        float knee = 0.7f, span = 0.3f;
        float fall = 0.9999f;
        float level = 0.0f;
    };
}
