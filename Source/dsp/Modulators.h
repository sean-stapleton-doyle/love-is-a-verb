#pragma once

#include "Concepts.h"
#include "Stages.h"
#include "Units.h"

#include <cmath>
#include <numbers>
#include <utility>

// Modulators: slow changes to a read position (docs/domain-model.md,
// "Modulation", "Excursion"). Each returns an offset in samples, updated
// every sample (Dattorro: an LFO updated slower than audio rate aliases).

namespace liv::dsp
{
    // A sine LFO: offset = excursion * sin (2 pi (rate t + phase)).
    // `phase` is a fraction of a cycle, so two loops in quadrature use 0
    // and 0.25.
    class SineModulator
    {
    public:
        SineModulator() = default;
        SineModulator (units::Hertz initialRate, units::Seconds initialExcursion, double startPhase = 0.0)
            : rate (initialRate), excursion (initialExcursion), phaseOffset (startPhase) {}

        void prepare (const ProcessContext& c)
        {
            sampleRate = units::Hertz { c.sampleRate };
            setRate (rate);
            setExcursion (excursion);
            reset();
        }

        void reset() { phase = phaseOffset - std::floor (phaseOffset); }

        void setRate (units::Hertz r)
        {
            rate = r;
            increment = r.value / sampleRate.value;
        }

        void setExcursion (units::Seconds e)
        {
            excursion = e;
            excursionSamples = units::toSamples (e, sampleRate).value;
        }

        double next()
        {
            const auto y = excursionSamples * std::sin (2.0 * std::numbers::pi * phase);
            phase += increment;
            if (phase >= 1.0)
                phase -= 1.0;
            return y;
        }

        double excursionInSamples() const { return excursionSamples; }

    private:
        units::Hertz rate { 1.0 };
        units::Seconds excursion {};
        double phaseOffset = 0.0;
        units::Hertz sampleRate { 48000.0 };
        double increment = 0.0, excursionSamples = 0.0, phase = 0.0;
    };

    static_assert (Modulator<SineModulator>);
}

namespace liv::dsp
{
    // An allpass whose delay is moved by a modulator every sample: Dattorro's
    // "672 + EXCURSION". Linear interpolation by default, since the read
    // position is always fractional.
    template <Modulator M, Interpolator I = interpolation::Linear>
    class ModulatedAllpass
    {
    public:
        ModulatedAllpass() = default;
        ModulatedAllpass (Allpass<I> core, M modulation) : allpass (std::move (core)), modulator (std::move (modulation)) {}

        void prepare (const ProcessContext& c)
        {
            allpass.prepare (c);
            modulator.prepare (c);
        }

        void reset()
        {
            allpass.reset();
            modulator.reset();
        }

        float process (float x) { return allpass.processWithOffset (x, modulator.next()); }

        Allpass<I>& core() { return allpass; }
        const Allpass<I>& core() const { return allpass; }
        M& modulation() { return modulator; }

    private:
        Allpass<I> allpass;
        M modulator;
    };

    static_assert (SampleProcessor<ModulatedAllpass<SineModulator>>);
}
