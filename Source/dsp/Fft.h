#pragma once

#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

// A radix-2 fast Fourier transform (docs/clouds-rings-beads.md, "Spectral
// algorithm"). It transforms two real signals at once, a stereo pair: one is the
// real part and the other the imaginary part of one complex signal, and the
// spectrum's symmetry tells them apart again.

namespace liv::dsp
{
    // Bins 0 to size / 2 of a real signal's spectrum.
    struct Spectrum
    {
        std::vector<float> re, im;

        void resize (std::size_t bins)
        {
            re.assign (bins, 0.0f);
            im.assign (bins, 0.0f);
        }
    };

    class Fft
    {
    public:
        // Allocates. size is a power of two, at least 4.
        void prepare (std::size_t size)
        {
            assert (std::has_single_bit (size) && size >= 4);
            n = size;
            re.assign (n, 0.0f);
            im.assign (n, 0.0f);

            const auto bits = std::countr_zero (n);
            reversed.resize (n);
            for (std::size_t i = 0; i < n; ++i)
            {
                std::size_t r = 0;
                for (int b = 0; b < bits; ++b)
                    r |= ((i >> b) & 1u) << (bits - 1 - b);
                reversed[i] = r;
            }

            // The twiddles of the stage that joins halves of m start at m.
            cosines.assign (n, 0.0f);
            sines.assign (n, 0.0f);
            for (std::size_t m = 1; m < n; m *= 2)
                for (std::size_t j = 0; j < m; ++j)
                {
                    const auto angle = -std::numbers::pi * static_cast<double> (j) / static_cast<double> (m);
                    cosines[m + j] = static_cast<float> (std::cos (angle));
                    sines[m + j] = static_cast<float> (std::sin (angle));
                }
        }

        std::size_t size() const { return n; }

        // a and b hold size() samples each; A and B size() / 2 + 1 bins.
        void forward (const float* a, const float* b, Spectrum& A, Spectrum& B)
        {
            for (std::size_t i = 0; i < n; ++i)
            {
                re[reversed[i]] = a[i];
                im[reversed[i]] = b[i];
            }
            transform (re.data(), im.data());

            A.re[0] = re[0];
            B.re[0] = im[0];
            A.im[0] = B.im[0] = 0.0f;
            for (std::size_t k = 1; k <= n / 2; ++k)
            {
                const auto m = n - k;
                A.re[k] = 0.5f * (re[k] + re[m]);
                A.im[k] = 0.5f * (im[k] - im[m]);
                B.re[k] = 0.5f * (im[k] + im[m]);
                B.im[k] = 0.5f * (re[m] - re[k]);
            }
        }

        // The inverse: forward then inverse gives the signals back.
        void inverse (const Spectrum& A, const Spectrum& B, float* a, float* b)
        {
            // With the parts swapped on the way in and out, the forward
            // transform is the inverse.
            const auto place = [this] (std::size_t k, float real, float imaginary)
            {
                re[reversed[k]] = imaginary;
                im[reversed[k]] = real;
            };
            const auto half = n / 2;
            place (0, A.re[0], B.re[0]);
            place (half, A.re[half], B.re[half]);
            for (std::size_t k = 1; k < half; ++k)
            {
                place (k, A.re[k] - B.im[k], A.im[k] + B.re[k]);
                place (n - k, A.re[k] + B.im[k], B.re[k] - A.im[k]);
            }
            transform (re.data(), im.data());

            const auto scale = 1.0f / static_cast<float> (n);
            for (std::size_t i = 0; i < n; ++i)
            {
                a[i] = scale * im[i];
                b[i] = scale * re[i];
            }
        }

    private:
        void transform (float* x, float* y) const
        {
            for (std::size_t m = 1; m < n; m *= 2)
            {
                const auto* c = cosines.data() + m;
                const auto* s = sines.data() + m;
                for (std::size_t start = 0; start < n; start += 2 * m)
                {
                    auto* xa = x + start;
                    auto* ya = y + start;
                    auto* xb = xa + m;
                    auto* yb = ya + m;
                    for (std::size_t j = 0; j < m; ++j)
                    {
                        const auto p = c[j] * xb[j] - s[j] * yb[j];
                        const auto q = c[j] * yb[j] + s[j] * xb[j];
                        xb[j] = xa[j] - p;
                        yb[j] = ya[j] - q;
                        xa[j] += p;
                        ya[j] += q;
                    }
                }
            }
        }

        std::size_t n = 0;
        std::vector<float> re, im, cosines, sines;
        std::vector<std::size_t> reversed;
    };
}
