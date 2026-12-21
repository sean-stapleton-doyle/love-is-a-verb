#pragma once

#include "Units.h"

#include <cmath>
#include <numbers>

// Second-order sections for the tape echo (docs/tape-echo.md): the record
// band-pass, the playback loss, the tone shelves and the drift's lowpass.
// Coefficients and state are double: the drift's lowpass sits at 1 Hz, where
// single precision would be off by several per cent at 96 kHz.

namespace liv::dsp
{
    struct BiquadCoefficients
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;   // a0 = 1
    };

    namespace biquad
    {
        // Robert Bristow-Johnson's cookbook forms. Q = 1/sqrt(2) is Butterworth.
        inline BiquadCoefficients lowpass (units::Hertz fc, double sampleRate, double q = std::numbers::sqrt2 / 2.0)
        {
            const auto w = 2.0 * std::numbers::pi * fc.value / sampleRate;
            const auto alpha = std::sin (w) / (2.0 * q);
            const auto c = std::cos (w);
            const auto a0 = 1.0 + alpha;
            return { (1.0 - c) / 2.0 / a0, (1.0 - c) / a0, (1.0 - c) / 2.0 / a0, -2.0 * c / a0, (1.0 - alpha) / a0 };
        }

        inline BiquadCoefficients highpass (units::Hertz fc, double sampleRate, double q = std::numbers::sqrt2 / 2.0)
        {
            const auto w = 2.0 * std::numbers::pi * fc.value / sampleRate;
            const auto alpha = std::sin (w) / (2.0 * q);
            const auto c = std::cos (w);
            const auto a0 = 1.0 + alpha;
            return { (1.0 + c) / 2.0 / a0, -(1.0 + c) / a0, (1.0 + c) / 2.0 / a0, -2.0 * c / a0, (1.0 - alpha) / a0 };
        }

        // First-order shelves with linear gain g at their far end, unity at
        // the other and sqrt (g) at the corner (docs/Space_Echo_Design_Research.md,
        // "Tone controls"), by the bilinear transform pre-warped at the corner.
        inline BiquadCoefficients lowShelf (units::Hertz corner, double gain, double sampleRate)
        {
            const auto t = std::tan (std::numbers::pi * corner.value / sampleRate);
            const auto r = std::sqrt (gain);
            const auto a0 = 1.0 / t + 1.0 / r;
            return { (1.0 / t + r) / a0, (r - 1.0 / t) / a0, 0.0, (1.0 / r - 1.0 / t) / a0, 0.0 };
        }

        inline BiquadCoefficients highShelf (units::Hertz corner, double gain, double sampleRate)
        {
            const auto t = std::tan (std::numbers::pi * corner.value / sampleRate);
            const auto r = std::sqrt (gain);
            const auto a0 = 1.0 / (r * t) + 1.0;
            return { (r / t + 1.0) / a0, (1.0 - r / t) / a0, 0.0, (1.0 - 1.0 / (r * t)) / a0, 0.0 };
        }
    }

    // Transposed direct form II.
    class Biquad
    {
    public:
        void set (const BiquadCoefficients& c) { k = c; }
        void reset() { s1 = s2 = 0.0; }

        double process (double x)
        {
            const auto y = k.b0 * x + s1;
            s1 = k.b1 * x - k.a1 * y + s2;
            s2 = k.b2 * x - k.a2 * y;
            return y;
        }

        const BiquadCoefficients& coefficients() const { return k; }

    private:
        BiquadCoefficients k;
        double s1 = 0.0, s2 = 0.0;
    };

    // The magnitude of a section's response at f, for tests and for the
    // loop's gain estimate.
    inline double magnitudeAt (const BiquadCoefficients& c, double f, double sampleRate)
    {
        const auto w = 2.0 * std::numbers::pi * f / sampleRate;
        const auto cr = [w] (double a, double b, double c0) { return c0 + a * std::cos (w) + b * std::cos (2.0 * w); };
        const auto ci = [w] (double a, double b) { return -(a * std::sin (w) + b * std::sin (2.0 * w)); };
        const auto nr = cr (c.b1, c.b2, c.b0), ni = ci (c.b1, c.b2);
        const auto dr = cr (c.a1, c.a2, 1.0), di = ci (c.a1, c.a2);
        return std::sqrt ((nr * nr + ni * ni) / (dr * dr + di * di));
    }
}
