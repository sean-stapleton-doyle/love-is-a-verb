#pragma once

#include "Concepts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// Grain envelopes (docs/domain-model.md, "Granular" and "Invariants").
//
// Each shape gives an amplitude for a phase through the grain, 0 at its onset
// and 1 at its end, and is zero at both ends, so a grain starts and stops at
// silence. Grains don't evaluate these per sample: the cloud reads a table of
// each shape (EnvelopeTable), built once, so no shape is chosen per sample.

namespace liv::dsp
{
    namespace envelopes
    {
        // A bell, shifted and rescaled so that it reaches 0 at both ends.
        // width is the standard deviation as a fraction of the duration.
        struct Gaussian
        {
            float width = 1.0f / 6.0f;

            float at (float phase) const
            {
                const auto bell = [this] (float x)
                {
                    const auto z = (x - 0.5f) / width;
                    return std::exp (-0.5f * z * z);
                };
                const auto edge = bell (0.0f);
                return std::max (0.0f, (bell (phase) - edge) / (1.0f - edge));
            }
        };

        // Flat in the middle, with raised-cosine ends. taper is the fraction
        // of the duration spent rising and falling: 1 is a Hann window.
        struct Tukey
        {
            float taper = 0.5f;

            float at (float phase) const
            {
                const auto half = 0.5f * std::clamp (taper, 1.0e-3f, 1.0f);
                const auto edge = std::min (phase, 1.0f - phase);

                if (edge <= 0.0f)
                    return 0.0f;
                if (edge >= half)
                    return 1.0f;
                return 0.5f * (1.0f - std::cos (std::numbers::pi_v<float> * edge / half));
            }
        };

        // A short attack, then an exponential decay to 0: a struck sound.
        // rate sets how far it falls before the final shift to 0 (5 is about 43 dB).
        struct Expodec
        {
            float attack = 0.02f;
            float rate = 5.0f;

            float at (float phase) const
            {
                if (phase <= 0.0f || phase >= 1.0f)
                    return 0.0f;

                const auto rise = phase < attack ? 0.5f * (1.0f - std::cos (std::numbers::pi_v<float> * phase / attack)) : 1.0f;
                const auto floor = std::exp (-rate);
                const auto fall = (std::exp (-rate * phase) - floor) / (1.0f - floor);
                return rise * fall;
            }
        };

        // Expodec reversed: a swell that cuts off.
        struct Rexpodec
        {
            Expodec forward;

            float at (float phase) const { return forward.at (1.0f - phase); }
        };
    }

    static_assert (Envelope<envelopes::Gaussian>);
    static_assert (Envelope<envelopes::Tukey>);
    static_assert (Envelope<envelopes::Expodec>);
    static_assert (Envelope<envelopes::Rexpodec>);

    enum class EnvelopeShape { gaussian, tukey, expodec, rexpodec };
    inline constexpr std::size_t envelopeShapeCount = 4;

    // An envelope sampled at points + 1 phases and read with linear
    // interpolation. Building one evaluates the shape; do it outside the
    // audio thread.
    class EnvelopeTable
    {
    public:
        static constexpr std::size_t points = 1024;

        EnvelopeTable() = default;

        template <Envelope E>
        explicit EnvelopeTable (const E& shape)
        {
            for (std::size_t i = 0; i <= points; ++i)
                values[i] = shape.at (static_cast<float> (i) / static_cast<float> (points));

            // Exactly zero at the ends, whatever rounding the shape had.
            values.front() = 0.0f;
            values.back() = 0.0f;
        }

        float at (float phase) const
        {
            const auto position = std::clamp (phase, 0.0f, 1.0f) * static_cast<float> (points);
            const auto i = std::min (static_cast<std::size_t> (position), points - 1);
            const auto frac = position - static_cast<float> (i);
            return values[i] + frac * (values[i + 1] - values[i]);
        }

    private:
        std::array<float, points + 1> values {};
    };

    static_assert (Envelope<EnvelopeTable>);

    // The settings of each shape, as a description gives them.
    struct EnvelopeShapes
    {
        envelopes::Gaussian gaussian {};
        envelopes::Tukey tukey {};
        envelopes::Expodec expodec {};   // rexpodec is expodec reversed
    };

    inline EnvelopeTable tableFor (EnvelopeShape shape, const EnvelopeShapes& shapes = {})
    {
        switch (shape)
        {
            case EnvelopeShape::gaussian: return EnvelopeTable { shapes.gaussian };
            case EnvelopeShape::tukey:    return EnvelopeTable { shapes.tukey };
            case EnvelopeShape::expodec:  return EnvelopeTable { shapes.expodec };
            case EnvelopeShape::rexpodec: return EnvelopeTable { envelopes::Rexpodec { shapes.expodec } };
        }
        return {};
    }
}
