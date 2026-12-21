#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Units.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// The stages a loop or a diffuser is built from (docs/domain-model.md,
// "Reverb"): a plain delay, an allpass, a one-pole lowpass (used as both
// Damping and Bandwidth), a decay gain and a DC blocker. Each satisfies
// SampleProcessor.
//
// Every stage is set up off the audio thread (constructor, set*, prepare).
// During processing, set* calls only change numbers; nothing allocates.

namespace liv::dsp
{
    // A delay of fixed length, read then written. The longest length it will
    // ever be set to is given up front, so that it can change without
    // allocating (for Size).
    template <Interpolator I = interpolation::None>
    class Delay
    {
    public:
        Delay() = default;
        explicit Delay (units::Seconds initialLength, units::Seconds longestLength = {})
            : length (initialLength), longest (std::max (initialLength, longestLength)) {}

        void prepare (const ProcessContext& c)
        {
            sampleRate = units::Hertz { c.sampleRate };
            line.prepare (units::toSamples (longest, sampleRate) + units::Samples { 4.0 });
            setLength (length);
        }

        void reset() { line.reset(); }

        // A length shorter than the interpolator's minimum means no delay.
        void setLength (units::Seconds t)
        {
            length = t;
            const auto n = units::toSamples (t, sampleRate).value;
            passThrough = n < I::minimumDelay;
            delaySamples = std::max (I::minimumDelay, n);
        }

        float process (float x)
        {
            const auto y = line.read<I> (delaySamples);
            line.write (x);
            return passThrough ? x : y;
        }

        // process() in two halves, for a loop that feeds its own output back
        // in the same sample: read the output, then write the input. A
        // pass-through delay isn't one: read() then gives the delayed sample.
        float read() const { return line.read<I> (delaySamples); }
        void write (float x) { line.write (x); }

        const DelayLine& delayLine() const { return line; }
        double lengthInSamples() const { return delaySamples; }

    private:
        units::Seconds length {}, longest {};
        units::Hertz sampleRate { 48000.0 };
        DelayLine line;
        double delaySamples = 1.0;
        bool passThrough = false;
    };

    struct AllpassSpec
    {
        units::Seconds delay;
        units::Coefficient coefficient;
    };

    // Schroeder allpass in lattice form:
    //   w[n] = x[n] + c * w[n - D]
    //   y[n] = w[n - D] - c * w[n]
    // |H| = 1 at every frequency for |c| < 1. A negative c (Dattorro's
    // decay diffusion 1) is still an allpass, with a different impulse response.
    template <Interpolator I = interpolation::None>
    class Allpass
    {
    public:
        Allpass() = default;
        explicit Allpass (AllpassSpec initial, units::Seconds longestDelay = {})
            : spec (initial), longest (std::max (initial.delay.value, longestDelay.value)) {}

        void prepare (const ProcessContext& c)
        {
            sampleRate = units::Hertz { c.sampleRate };
            line.prepare (units::toSamples (units::Seconds { longest }, sampleRate) + units::Samples { 4.0 });
            setDelay (spec.delay);
        }

        void reset() { line.reset(); }

        void setDelay (units::Seconds t)
        {
            spec.delay = t;
            delaySamples = std::max (I::minimumDelay, units::toSamples (t, sampleRate).value);
        }

        void setCoefficient (units::Coefficient c) { spec.coefficient = c; }

        float process (float x) { return processAt (x, delaySamples); }

        // For modulated allpasses: process with the delay moved by an offset.
        float processWithOffset (float x, double offsetSamples)
        {
            return processAt (x, std::max (I::minimumDelay, delaySamples + offsetSamples));
        }

        const DelayLine& delayLine() const { return line; }
        double delayInSamples() const { return delaySamples; }
        units::Coefficient coefficient() const { return spec.coefficient; }

    private:
        float processAt (float x, double d)
        {
            const auto c = spec.coefficient.value;
            const auto delayed = line.read<I> (d);
            const auto w = x + c * delayed;
            line.write (w);
            return delayed - c * w;
        }

        AllpassSpec spec { {}, { 0.0f } };
        double longest {};
        units::Hertz sampleRate { 48000.0 };
        DelayLine line;
        double delaySamples = 1.0;
    };

    // One-pole lowpass, y += a (x - y), with a set from a cutoff by the
    // matched-pole rule a = 1 - exp(-2 pi fc / fs). A cutoff at or above
    // `bypassAbove` passes the signal unchanged (a = 1), which is what
    // Dattorro's bandwidth 0.9995 and damping 0.0005 amount to.
    // Used as Bandwidth (tank input) and Damping (inside a loop).
    class OnePoleLowpass
    {
    public:
        OnePoleLowpass() = default;
        explicit OnePoleLowpass (units::Hertz initialCutoff, units::Hertz bypassFrom = units::Hertz { 20000.0 })
            : cutoff (initialCutoff), bypassAbove (bypassFrom) {}

        void prepare (const ProcessContext& c)
        {
            sampleRate = units::Hertz { c.sampleRate };
            setCutoff (cutoff);
        }

        void reset() { state = 0.0f; }

        void setCutoff (units::Hertz fc)
        {
            cutoff = fc;
            if (fc.value >= bypassAbove.value || fc.value >= 0.5 * sampleRate.value)
                a = 1.0f;
            else
                a = static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * fc.value / sampleRate.value));
        }

        float process (float x)
        {
            state += a * (x - state);
            return state;
        }

        float coefficient() const { return a; }

    private:
        units::Hertz cutoff { 20000.0 }, bypassAbove { 20000.0 };
        units::Hertz sampleRate { 48000.0 };
        float a = 1.0f;
        float state = 0.0f;
    };

    // The gain applied once per pass around a loop.
    class DecayGain
    {
    public:
        DecayGain() = default;
        explicit DecayGain (units::Gain g) : gain (g) {}

        void prepare (const ProcessContext&) {}
        void reset() {}
        void setGain (units::Gain g) { gain = g; }
        float process (float x) { return gain.value * x; }
        units::Gain value() const { return gain; }

    private:
        units::Gain gain { 0.5f };
    };

    // Removes DC: y = x - x[n-1] + r y[n-1], a one-pole highpass with its
    // pole at r = exp(-2 pi fc / fs). Grains shorter than a period of their
    // content carry DC (docs/domain-model.md, "Invariants"), so one sits
    // after the cloud.
    class DcBlocker
    {
    public:
        DcBlocker() = default;
        explicit DcBlocker (units::Hertz cutoff) : corner (cutoff) {}

        void prepare (const ProcessContext& c)
        {
            r = static_cast<float> (std::exp (-2.0 * std::numbers::pi * corner.value / c.sampleRate));
        }

        void reset()
        {
            lastIn = 0.0f;
            lastOut = 0.0f;
        }

        float process (float x)
        {
            lastOut = x - lastIn + r * lastOut;
            lastIn = x;
            return lastOut;
        }

    private:
        units::Hertz corner { 20.0 };
        float r = 0.997f;
        float lastIn = 0.0f;
        float lastOut = 0.0f;
    };

    static_assert (SampleProcessor<Delay<>>);
    static_assert (SampleProcessor<Allpass<>>);
    static_assert (SampleProcessor<OnePoleLowpass>);
    static_assert (SampleProcessor<DecayGain>);
    static_assert (SampleProcessor<DcBlocker>);
}
