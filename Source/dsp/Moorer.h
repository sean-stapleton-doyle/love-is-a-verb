#pragma once

#include "Combs.h"
#include "DelayLine.h"
#include "AlgorithmCrossfade.h"
#include "Stages.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// The Moorer reverb (docs/moorer.md): early reflections, a late delay, a
// comb bank per channel and an allpass per channel.

namespace liv::dsp
{
    struct EarlyTap
    {
        units::Seconds time;
        units::Gain gain;
    };

    inline constexpr std::size_t moorerEarlyTaps = 19;
    inline constexpr std::size_t moorerCombs = 6;

    struct MoorerDescription
    {
        std::array<EarlyTap, moorerEarlyTaps> early;
        std::array<CombSpec, moorerCombs> combs;
        AllpassSpec allpass;
        units::Seconds stereoSpread;   // added to every right-bank delay
    };

    // Limits the processor is built for; the parameter ranges must stay inside them.
    namespace moorerLimits
    {
        inline constexpr double smallestSize = 0.5;
        inline constexpr double largestSize = 1.5;
        inline constexpr units::Seconds longestPredelay { 0.5 };
        inline constexpr units::Seconds longestTime { 1.0 };      // any time in a description
        inline constexpr units::Seconds shortestComb { 0.010 };   // at the smallest Size
    }

    // Tap times are non-negative, rise and fit the buffers; gains are
    // positive. Shared by every description with early reflections.
    template <std::size_t N>
    constexpr bool earlyTapsValid (const std::array<EarlyTap, N>& early)
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            const auto t = early[i].time.value;
            if (! (t >= 0.0 && t < moorerLimits::longestTime.value) || ! (early[i].gain.value > 0.0f))
                return false;
            if (i > 0 && ! (early[i - 1].time.value < t))
                return false;
        }
        return true;
    }

    // Checks every built-in description at compile time (static_assert) and
    // can check a loaded one at run time (docs/moorer.md, "Checks on the
    // description").
    constexpr bool isValid (const MoorerDescription& d)
    {
        const auto inRange = [] (units::Seconds t) { return t.value >= 0.0 && t.value < moorerLimits::longestTime.value; };

        if (! earlyTapsValid (d.early))
            return false;

        for (std::size_t i = 0; i < d.combs.size(); ++i)
        {
            const auto& c = d.combs[i];
            if (! inRange (c.delay) || ! (c.damping.value > 0.0))
                return false;
            if (c.delay.value * moorerLimits::smallestSize < moorerLimits::shortestComb.value)
                return false;
            // Equal delays would reinforce each other's resonances.
            for (std::size_t j = 0; j < i; ++j)
            {
                const auto apart = d.combs[j].delay.value - c.delay.value;
                if (apart < 1.0e-9 && apart > -1.0e-9)
                    return false;
            }
        }

        if (! (d.allpass.delay.value > 0.0) || ! inRange (d.allpass.delay))
            return false;
        if (! (d.allpass.coefficient.value > -1.0f && d.allpass.coefficient.value < 1.0f))
            return false;

        return inRange (d.stereoSpread);
    }

    // A tapped delay line: the sum of the input's taps, each at its own time
    // and gain. Write, then read: a tap at time t reads t·fs + 1 samples
    // back, so a tap at 0 is the input itself.
    template <std::size_t N>
    class EarlyReflections
    {
    public:
        EarlyReflections() = default;

        EarlyReflections (const std::array<EarlyTap, N>& description, double largestScale)
            : taps (description), largest (largestScale)
        {
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            line.prepare (units::toSamples (taps.back().time * largest, units::Hertz { sampleRate }) + units::Samples { 4.0 });
            setSize (scale);
        }

        void reset() { line.reset(); }

        // Scales every tap time. Numbers only.
        void setSize (double newScale)
        {
            scale = newScale;
            for (std::size_t i = 0; i < N; ++i)
                positions[i] = taps[i].time.value * scale * sampleRate + 1.0;
        }

        // The last tap's time at the current Size.
        units::Seconds last() const { return taps.back().time * scale; }

        float process (float x)
        {
            line.write (x);
            float sum = 0.0f;
            for (std::size_t i = 0; i < N; ++i)
                sum += taps[i].gain.value * line.read<interpolation::Linear> (positions[i]);
            return sum;
        }

    private:
        std::array<EarlyTap, N> taps {};
        std::array<double, N> positions {};
        double largest = 1.0, scale = 1.0;
        double sampleRate = 48000.0;
        DelayLine line;
    };

    //==========================================================================
    // Settings: what the adapter sets from the parameters, once per block.
    //==========================================================================

    struct MoorerSettings
    {
        units::Seconds predelay {};
        units::Seconds decayTime { 2.0 };    // time to fall 60 dB
        units::Hertz damping { 20000.0 };    // the first comb's cutoff; 20 kHz is off
        double size = 1.0;                   // 0.5..1.5, scales every time
        float early = 1.0f;                  // 0..1, gain of the early reflections
        float width = 1.0f;                  // 0 same on both channels .. 1 each its own bank
    };

    //==========================================================================
    // Processor (docs/moorer.md, "Signal flow")
    //
    //   mono → Predelay → Early reflections ─────────────── × Early ─┐
    //                   → Late delay → Comb bank L → Allpass L ─┐    │
    //                                → Comb bank R → Allpass R ─┴ Width ─→ L, R
    //
    // Two banks, the right one's delays longer by the stereo spread, are
    // Freeverb's way to stereo; Moorer's design is mono.
    //==========================================================================

    class MoorerReverb
    {
    public:
        explicit MoorerReverb (const MoorerDescription& description)
            : desc (description),
              predelay ({}, moorerLimits::longestPredelay),
              early (desc.early, moorerLimits::largestSize),
              late ({}, desc.early.back().time * moorerLimits::largestSize),
              left (desc.combs, {}, moorerLimits::largestSize),
              right (desc.combs, desc.stereoSpread, moorerLimits::largestSize),
              allpassLeft (desc.allpass, desc.allpass.delay * moorerLimits::largestSize),
              allpassRight ({ desc.allpass.delay + desc.stereoSpread, desc.allpass.coefficient },
                            (desc.allpass.delay + desc.stereoSpread) * moorerLimits::largestSize)
        {
        }

        void prepare (const ProcessContext& c)
        {
            predelay.prepare (c);
            early.prepare (c);
            late.prepare (c);
            left.prepare (c);
            right.prepare (c);
            allpassLeft.prepare (c);
            allpassRight.prepare (c);
            sizeApplied = false;
            set (settings);
            reset();
        }

        void reset()
        {
            predelay.reset();
            early.reset();
            late.reset();
            left.reset();
            right.reset();
            allpassLeft.reset();
            allpassRight.reset();
        }

        // Call once per block, from the audio thread: changes numbers only.
        void set (const MoorerSettings& s)
        {
            settings = s;
            predelay.setLength (s.predelay);

            const auto size = std::clamp (s.size, moorerLimits::smallestSize, moorerLimits::largestSize);
            if (! sizeApplied || std::abs (size - appliedSize) > 1.0e-6)
                applySize (size);

            left.setDecayTime (s.decayTime);
            right.setDecayTime (s.decayTime);
            left.setDamping (s.damping);
            right.setDamping (s.damping);

            earlyGain = std::clamp (s.early, 0.0f, 1.0f);
            const auto w = std::clamp (s.width, 0.0f, 1.0f);
            same = 0.5f * (1.0f + w);
            cross = 0.5f * (1.0f - w);
        }

        // One sample of an input already summed to mono; returns the wet output only.
        void processMono (float mono, float& outLeft, float& outRight)
        {
            const auto p = processParts (mono);
            outLeft = p.early + p.left;
            outRight = p.early + p.right;
        }

        // The same, with the early reflections apart from the late reverb.
        WetParts processParts (float mono)
        {
            const auto x = predelay.process (mono);
            const auto er = earlyGain * early.process (x);
            const auto lateIn = late.process (x);

            const auto wetLeft = allpassLeft.process (left.process (lateIn) * combScale);
            const auto wetRight = allpassRight.process (right.process (lateIn) * combScale);

            return { er, same * wetLeft + cross * wetRight, same * wetRight + cross * wetLeft };
        }

        // Each comb's gain is set from the decay time, so it is the decay time.
        units::Seconds estimatedDecayTime() const { return settings.decayTime; }

        // When the first late echo leaves the processor, after the predelay:
        // the late delay plus the shortest comb, which is the last tap time.
        units::Seconds firstLateEcho() const { return early.last(); }

        const MoorerDescription& description() const { return desc; }

    private:
        // The comb bank's sum is scaled by 1/N (docs/moorer.md, "Signal flow").
        static constexpr float combScale = 1.0f / static_cast<float> (moorerCombs);

        void applySize (double size)
        {
            appliedSize = size;
            sizeApplied = true;

            early.setSize (size);
            left.setSize (size);
            right.setSize (size);
            allpassLeft.setDelay (desc.allpass.delay * size);
            allpassRight.setDelay ((desc.allpass.delay + desc.stereoSpread) * size);

            auto shortest = desc.combs[0].delay;
            for (const auto& comb : desc.combs)
                shortest = comb.delay < shortest ? comb.delay : shortest;

            // So that the shortest comb's first echo lands on the last tap.
            late.setLength (units::Seconds { std::max (0.0, (desc.early.back().time.value - shortest.value) * size) });
        }

        MoorerDescription desc;
        MoorerSettings settings;

        Delay<interpolation::Linear> predelay;
        EarlyReflections<moorerEarlyTaps> early;
        Delay<interpolation::Linear> late;
        CombBank<moorerCombs> left, right;
        Allpass<> allpassLeft, allpassRight;

        double appliedSize = 1.0;
        bool sizeApplied = false;
        float earlyGain = 1.0f, same = 1.0f, cross = 0.0f;
    };
}
