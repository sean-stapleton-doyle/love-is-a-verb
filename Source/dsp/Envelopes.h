#pragma once

#include "Concepts.h"

#include <algorithm>
#include <cmath>

// The grain envelope (docs/clouds-rings-beads.md, "Shape").
//
// One number, Shape, goes from a square through a decay and a bell to a
// decay played backwards. The curves are those of Mutable Instruments Beads
// (Copyright 2017 Emilie Gillet, MIT licence; beads/dsp/grain_envelope.h).
// There the bell sits at two thirds of the knob; here the stretch between
// decay and bell is squeezed, so that the bell is the middle.

namespace liv::dsp
{
    class GrainEnvelope
    {
    public:
        GrainEnvelope() = default;

        // For a grain of `length` samples. Only arithmetic, but not free:
        // the emitter works one out when Shape or Duration changes and
        // copies it to each grain.
        GrainEnvelope (float shape, int length, double sampleRate)
        {
            const auto x = std::clamp (shape, 0.0f, 1.0f);
            const auto sustain = std::max (1.0f - 3.0f * x, 0.0f);

            // How far through the grain the peak is, 0 to 1.
            constexpr auto third = 1.0f / 3.0f;
            auto peak = x <= third ? 0.0f : x < 0.5f ? 3.0f * (x - third) : x;
            if (peak < 0.5f)
                peak = 4.0f * peak * peak * peak;

            // The attack takes at least 0.5 ms (2 ms for the square) and the
            // release 10 ms, each at most a quarter of the grain: steps this
            // short would click.
            const auto samples = static_cast<float> (std::max (length - 1, 1));
            const auto least = [samples, sampleRate] (float seconds)
            {
                return std::min (0.25f, static_cast<float> (seconds * sampleRate) / samples);
            };
            auto attack = std::max (peak, least (0.0005f * (1.0f + 3.0f * sustain)));
            auto release = std::max ((1.0f - peak) * (1.0f - sustain), least (0.010f));
            if (attack > release)
                attack = std::min (attack, 1.0f - release);
            else
                release = std::min (release, 1.0f - attack);

            attackEnd = attack;
            releaseStart = 1.0f - release;
            perAttack = 1.0f / attack;
            perRelease = 1.0f / release;
            smoothness = peak < 0.5f ? 2.0f * peak : 2.0f - 2.0f * peak;
        }

        // The amplitude at a phase through the grain, 0 at its onset and 1 at
        // its end; exactly 0 at both.
        float at (float phase) const
        {
            if (phase >= attackEnd && phase <= releaseStart)
                return 1.0f;

            const auto rising = phase < attackEnd;
            const auto t = std::clamp (rising ? phase * perAttack : (1.0f - phase) * perRelease, 0.0f, 1.0f);
            const auto base = rising ? t : (t * t) * (t * t);
            return base + (t * t * (3.0f - 2.0f * t) - base) * smoothness;
        }

        // The root of the mean square: the share of a signal's level that a
        // pass through the envelope keeps.
        double rms() const
        {
            constexpr int points = 64;
            auto sum = 0.0;
            for (int i = 0; i < points; ++i)
            {
                const auto e = static_cast<double> (at ((static_cast<float> (i) + 0.5f) / points));
                sum += e * e;
            }
            return std::sqrt (sum / points);
        }

    private:
        float attackEnd = 0.5f, releaseStart = 0.5f;
        float perAttack = 2.0f, perRelease = 2.0f;
        float smoothness = 1.0f;
    };

    static_assert (Envelope<GrainEnvelope>);
}
