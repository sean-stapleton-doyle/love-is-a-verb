#pragma once

#include "Loop.h"
#include "Modulators.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

// The plate (docs/domain-model.md, "The plate"): the description type, its
// checks, the settings the adapter passes in, and the processor.
//
// Signal flow:
//   mono input -> predelay -> bandwidth -> diffuser (4 allpasses)
//   -> tank: loop A and loop B in a figure eight -> output taps L and R
//
// Each loop, in stage order: modulated allpass, delay 1, damping, decay,
// allpass, delay 2, decay. The end of each loop feeds the start of the other
// on the next sample.
//
// Convention: read, then write. Output taps are read at the start of each
// sample, before the tank advances, so a tap at position d returns what was
// written d samples ago.

namespace liv::dsp
{
    //==========================================================================
    // Description
    //==========================================================================

    enum class PlateLoop { A, B };
    enum class PlateStage { ModulatedAllpass, Delay1, Allpass, Delay2 };

    struct PlateLoopSpec
    {
        AllpassSpec modulatedAllpass;
        units::Seconds delay1;
        AllpassSpec allpass;
        units::Seconds delay2;
    };

    // A tap names what it reads; the processor resolves the name to a buffer.
    struct PlateTapSpec
    {
        PlateLoop loop;
        PlateStage stage;
        units::Seconds position;
        units::Gain gain;
    };

    inline constexpr std::size_t plateTapsPerChannel = 7;

    struct PlateDescription
    {
        std::array<AllpassSpec, 4> diffuser;
        std::array<PlateLoopSpec, 2> loops;
        units::Seconds excursion;               // largest peak excursion of the modulated allpasses
        std::array<PlateTapSpec, plateTapsPerChannel> left, right;
    };

    // Limits the processor is built for; the parameter ranges must stay inside them.
    namespace plateLimits
    {
        inline constexpr double largestSize = 1.5;
        inline constexpr units::Seconds longestPredelay { 0.5 };
    }

    constexpr const PlateLoopSpec& loopSpec (const PlateDescription& d, PlateLoop l)
    {
        return d.loops[l == PlateLoop::A ? 0 : 1];
    }

    constexpr units::Seconds stageLength (const PlateDescription& d, PlateLoop l, PlateStage s)
    {
        const auto& loop = loopSpec (d, l);
        switch (s)
        {
            case PlateStage::ModulatedAllpass: return loop.modulatedAllpass.delay;
            case PlateStage::Delay1:           return loop.delay1;
            case PlateStage::Allpass:          return loop.allpass.delay;
            case PlateStage::Delay2:           return loop.delay2;
        }
        return {};
    }

    // Checks every built-in description at compile time (static_assert) and
    // can check a loaded one at run time.
    constexpr bool isValid (const PlateDescription& d)
    {
        const auto coefficientOk = [] (units::Coefficient c) { return c.value > -1.0f && c.value < 1.0f; };
        const auto positive = [] (units::Seconds t) { return t.value > 0.0; };

        for (const auto& a : d.diffuser)
            if (! positive (a.delay) || ! coefficientOk (a.coefficient))
                return false;

        for (const auto& l : d.loops)
        {
            if (! positive (l.delay1) || ! positive (l.delay2))
                return false;
            if (! positive (l.allpass.delay) || ! coefficientOk (l.allpass.coefficient))
                return false;
            if (! positive (l.modulatedAllpass.delay) || ! coefficientOk (l.modulatedAllpass.coefficient))
                return false;
            // The modulated read must stay well inside its delay.
            if (! (d.excursion.value >= 0.0 && d.excursion.value < 0.5 * l.modulatedAllpass.delay.value))
                return false;
        }

        // Taps scale with Size along with their stages, so a tap that fits at
        // Size 1 fits at every Size. Taps don't read the modulated allpass.
        for (const auto* channel : { &d.left, &d.right })
            for (const auto& t : *channel)
            {
                if (t.stage == PlateStage::ModulatedAllpass)
                    return false;
                if (! positive (t.position) || ! (t.position.value < stageLength (d, t.loop, t.stage).value))
                    return false;
            }

        return true;
    }

    //==========================================================================
    // Settings: what the adapter sets from the parameters, once per block.
    //==========================================================================

    struct PlateSettings
    {
        units::Seconds predelay {};
        units::Hertz bandwidth { 20000.0 };
        float inputDiffusion = 1.0f;      // 0..1, scales the diffuser's coefficients
        units::Seconds decayTime { 2.0 };  // time to fall 60 dB (docs/moorer.md, "Decay")
        units::Hertz damping { 20000.0 };
        float modulationDepth = 0.5f;     // 0..1 of the description's excursion
        units::Hertz modulationRate { 1.0 };
        double size = 1.0;                // 0.5..1.5, scales every time in the tank
    };

    // Dattorro's rule for decay diffusion 2: decay + 0.15, clamped to [0.25, 0.5].
    constexpr float decayDiffusion2 (float decay) { return std::clamp (decay + 0.15f, 0.25f, 0.5f); }

    // The largest decay gain the plate allows, as Dattorro does.
    inline constexpr float maxDecayGain = 0.99f;

    // The time one half of the figure eight takes, at a Size.
    inline units::Seconds halfPassOf (const PlateDescription& d, double size)
    {
        const auto& a = d.loops[0];
        return (a.modulatedAllpass.delay + a.delay1 + a.allpass.delay + a.delay2) * size;
    }

    // The decay time a decay gain gives, from loop A's length and the Size.
    // Each half of the figure eight applies the gain twice per pass.
    inline units::Seconds estimatedDecayTime (const PlateDescription& d, float decay, double size)
    {
        const auto g = std::clamp (static_cast<double> (decay), 1.0e-6, static_cast<double> (maxDecayGain));
        const auto dbPerPass = -40.0 * std::log10 (g);
        return { 60.0 / dbPerPass * halfPassOf (d, size).value };
    }

    // The inverse: the decay gain that gives a decay time at a Size, clamped
    // to [0, maxDecayGain]. It ignores the allpasses inside the loops, as the
    // estimate does.
    inline float decayGainFor (const PlateDescription& d, units::Seconds decayTime, double size)
    {
        if (decayTime.value <= 0.0)
            return 0.0f;
        const auto dbPerPass = 60.0 * halfPassOf (d, size).value / decayTime.value;
        return std::clamp (static_cast<float> (std::pow (10.0, -dbPerPass / 40.0)), 0.0f, maxDecayGain);
    }

    //==========================================================================
    // Processor
    //==========================================================================

    class Plate
    {
    public:
        explicit Plate (const PlateDescription& description) : desc (description)
        {
            const auto big = plateLimits::largestSize;

            predelay = Delay<interpolation::Linear> ({}, plateLimits::longestPredelay);
            diffuser = Diffuser<4> (desc.diffuser, big);

            for (std::size_t i = 0; i < 2; ++i)
            {
                const auto& spec = desc.loops[i];
                const double phase = i == 0 ? 0.0 : 0.25;   // quadrature
                tank[i] = TankLoop (
                    ModulatedAllpass<SineModulator> (
                        Allpass<interpolation::Linear> (spec.modulatedAllpass, spec.modulatedAllpass.delay * big + desc.excursion),
                        SineModulator (units::Hertz { 1.0 }, desc.excursion, phase)),
                    Delay<> (spec.delay1, spec.delay1 * big),
                    OnePoleLowpass (units::Hertz { 20000.0 }),
                    DecayGain (units::Gain { 0.5f }),
                    Allpass<> (spec.allpass, spec.allpass.delay * big),
                    Delay<> (spec.delay2, spec.delay2 * big),
                    DecayGain (units::Gain { 0.5f }));
            }
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = units::Hertz { c.sampleRate };
            predelay.prepare (c);
            bandwidth.prepare (c);
            diffuser.prepare (c);
            for (auto& l : tank)
                l.prepare (c);

            resolveTaps();
            applied = {};
            appliedValid = false;
            set (settings);
            reset();
        }

        void reset()
        {
            predelay.reset();
            bandwidth.reset();
            diffuser.reset();
            for (auto& l : tank)
                l.reset();
            loopEnd = { 0.0f, 0.0f };
        }

        // Call once per block, from the audio thread: changes numbers only.
        void set (const PlateSettings& s)
        {
            settings = s;

            predelay.setLength (s.predelay);
            bandwidth.setCutoff (s.bandwidth);

            for (std::size_t i = 0; i < 4; ++i)
                diffuser.allpass (i).setCoefficient (units::Coefficient { desc.diffuser[i].coefficient.value * s.inputDiffusion });

            const auto decay = units::Gain { decayGainFor (desc, s.decayTime, std::clamp (s.size, 0.5, plateLimits::largestSize)) };
            decayGain = decay.value;
            for (auto& l : tank)
            {
                l.stage<damping>().setCutoff (s.damping);
                l.stage<decay1>().setGain (decay);
                l.stage<decay2>().setGain (decay);
                l.stage<allpass>().setCoefficient (units::Coefficient { decayDiffusion2 (decay.value) });
                auto& mod = l.stage<modulatedAllpass>().modulation();
                mod.setRate (s.modulationRate);
                mod.setExcursion (desc.excursion * static_cast<double> (std::clamp (s.modulationDepth, 0.0f, 1.0f)));
            }

            if (! appliedValid || std::abs (applied.size - s.size) > 1.0e-6)
                applySize (std::clamp (s.size, 0.5, plateLimits::largestSize));

            applied = s;
            appliedValid = true;
        }

        // One sample: mono-sums the input, returns the wet output only.
        void process (float inLeft, float inRight, float& outLeft, float& outRight)
        {
            processMono (0.5f * (inLeft + inRight), outLeft, outRight);
        }

        // One sample of an input already summed to mono (the pre-diffuser's
        // output), returns the wet output only.
        void processMono (float mono, float& outLeft, float& outRight)
        {
            // Read taps first (read, then write).
            float l = 0.0f, r = 0.0f;
            for (std::size_t i = 0; i < plateTapsPerChannel; ++i)
            {
                l += leftTaps[i].gain * leftTaps[i].line->read<interpolation::Linear> (leftTaps[i].position);
                r += rightTaps[i].gain * rightTaps[i].line->read<interpolation::Linear> (rightTaps[i].position);
            }

            const auto in = diffuser.process (bandwidth.process (predelay.process (mono)));

            const auto endA = tank[0].process (in + loopEnd[1]);
            const auto endB = tank[1].process (in + loopEnd[0]);
            loopEnd = { endA, endB };

            outLeft = l;
            outRight = r;
        }

        // The decay time the current settings give.
        units::Seconds estimatedDecayTime() const
        {
            return dsp::estimatedDecayTime (desc, decayGain, settings.size);
        }

        const PlateDescription& description() const { return desc; }

    private:
        // Stage indices in a tank loop, in signal order.
        static constexpr std::size_t modulatedAllpass = 0, delay1 = 1, damping = 2, decay1 = 3,
                                     allpass = 4, delay2 = 5, decay2 = 6;

        using TankLoop = Loop<ModulatedAllpass<SineModulator>, Delay<>, OnePoleLowpass, DecayGain,
                              Allpass<>, Delay<>, DecayGain>;

        struct ResolvedTap
        {
            const DelayLine* line = nullptr;
            double position = 1.0;
            float gain = 0.0f;
            units::Seconds basePosition {};
        };

        const DelayLine& lineFor (PlateLoop l, PlateStage s) const
        {
            const auto& loop = tank[l == PlateLoop::A ? 0 : 1];
            switch (s)
            {
                case PlateStage::Delay1:  return loop.stage<delay1>().delayLine();
                case PlateStage::Allpass: return loop.stage<allpass>().delayLine();
                case PlateStage::Delay2:  return loop.stage<delay2>().delayLine();
                case PlateStage::ModulatedAllpass: break;   // ruled out by isValid
            }
            return loop.stage<modulatedAllpass>().core().delayLine();
        }

        void resolveTaps()
        {
            for (std::size_t i = 0; i < plateTapsPerChannel; ++i)
            {
                const auto& lt = desc.left[i];
                const auto& rt = desc.right[i];
                leftTaps[i] = { &lineFor (lt.loop, lt.stage), 1.0, lt.gain.value, lt.position };
                rightTaps[i] = { &lineFor (rt.loop, rt.stage), 1.0, rt.gain.value, rt.position };
            }
        }

        void applySize (double size)
        {
            for (std::size_t i = 0; i < 4; ++i)
                diffuser.allpass (i).setDelay (desc.diffuser[i].delay * size);

            for (std::size_t i = 0; i < 2; ++i)
            {
                const auto& spec = desc.loops[i];
                auto& l = tank[i];
                l.stage<modulatedAllpass>().core().setDelay (spec.modulatedAllpass.delay * size);
                l.stage<delay1>().setLength (spec.delay1 * size);
                l.stage<allpass>().setDelay (spec.allpass.delay * size);
                l.stage<delay2>().setLength (spec.delay2 * size);
            }

            for (auto* taps : { &leftTaps, &rightTaps })
                for (auto& t : *taps)
                    t.position = std::max (1.0, units::toSamples (t.basePosition * size, sampleRate).value);
        }

        PlateDescription desc;
        units::Hertz sampleRate { 48000.0 };
        PlateSettings settings, applied;
        bool appliedValid = false;
        float decayGain = 0.5f;   // from settings.decayTime at the current Size

        Delay<interpolation::Linear> predelay;
        OnePoleLowpass bandwidth;
        Diffuser<4> diffuser;
        std::array<TankLoop, 2> tank;
        std::array<float, 2> loopEnd {};
        std::array<ResolvedTap, plateTapsPerChannel> leftTaps, rightTaps;
    };
}
