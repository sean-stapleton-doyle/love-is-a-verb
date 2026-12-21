#pragma once

#include "Loop.h"
#include "Stages.h"

#include <array>
#include <cmath>
#include <cstddef>

// Lowpass combs and comb banks (docs/moorer.md, "Lowpass comb", "Glossary").

namespace liv::dsp
{
    struct CombSpec
    {
        units::Seconds delay;
        units::Hertz damping;   // the loop lowpass's cutoff
    };

    // The decay gain that makes a loop of length `loop` fall 60 dB in
    // `decayTime`: g = 10^(-3 loop / T60).
    inline float decayGainForLoop (units::Seconds loop, units::Seconds decayTime)
    {
        if (decayTime.value <= 0.0)
            return 0.0f;
        return static_cast<float> (std::pow (10.0, -3.0 * loop.value / decayTime.value));
    }

    // Moorer's lowpass comb: a Loop of a delay, a damping lowpass with unity
    // gain at DC and a decay gain, fed back into itself. Its output is the
    // delay's output. Moorer writes the loop gain as g2 = g (1 - g1) around a
    // lowpass 1 / (1 - g1 z^-1); that is the same as a unity-gain lowpass then
    // g. It is stable for 0 <= g < 1 at every frequency, since the lowpass
    // never exceeds unity gain.
    class LowpassComb
    {
    public:
        LowpassComb() = default;

        LowpassComb (CombSpec spec, units::Seconds longestDelay)
            : loop (Delay<> (spec.delay, longestDelay),
                    OnePoleLowpass (spec.damping),
                    DecayGain (units::Gain { 0.0f }))
        {
        }

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            loop.prepare (c);
        }

        void reset() { loop.reset(); }

        void setDelay (units::Seconds t) { loop.stage<delay>().setLength (t); }
        void setDamping (units::Hertz cutoff) { loop.stage<damping>().setCutoff (cutoff); }
        void setGain (float g) { loop.stage<decay>().setGain (units::Gain { g }); }

        // The loop's length as it runs: the delay, rounded to whole samples.
        units::Seconds length() const { return units::Seconds { loop.stage<delay>().lengthInSamples() / sampleRate }; }
        float gain() const { return loop.stage<decay>().value().value; }

        // Read, then write: the delay's output is filtered, scaled and summed
        // with the input in the same sample, so a pass is exactly the delay.
        float process (float x)
        {
            auto& d = loop.stage<delay>();
            const auto out = d.read();
            d.write (x + loop.stage<decay>().process (loop.stage<damping>().process (out)));
            return out;
        }

    private:
        static constexpr std::size_t delay = 0, damping = 1, decay = 2;

        Loop<Delay<>, OnePoleLowpass, DecayGain> loop;
        double sampleRate = 48000.0;
    };

    // N lowpass combs in parallel, fed the same input, their outputs summed.
    // Every comb's gain is set from one decay time, so all N fall at the same
    // rate whatever their lengths. Damping keeps the description's ratios
    // between the combs' cutoffs.
    template <std::size_t N>
    class CombBank
    {
    public:
        CombBank() = default;

        // `offset` is added to every delay (the right bank's stereo spread);
        // `largestScale` is the largest Size the bank will be set to.
        CombBank (const std::array<CombSpec, N>& description, units::Seconds offset, double largestScale)
            : specs (description), extra (offset)
        {
            for (std::size_t i = 0; i < N; ++i)
                combs[i] = LowpassComb (specs[i], (specs[i].delay + extra) * largestScale);
        }

        void prepare (const ProcessContext& c)
        {
            for (auto& comb : combs)
                comb.prepare (c);
            setSize (scale);
        }

        void reset()
        {
            for (auto& comb : combs)
                comb.reset();
        }

        // Scales every delay. Off the audio thread or once per block: numbers only.
        void setSize (double newScale)
        {
            scale = newScale;
            for (std::size_t i = 0; i < N; ++i)
                combs[i].setDelay ((specs[i].delay + extra) * scale);
            applyDecay();
        }

        void setDecayTime (units::Seconds t)
        {
            decayTime = t;
            applyDecay();
        }

        // The first comb's cutoff; the others keep the description's ratios to
        // it. At or above `bypassFrom`, damping is off in every comb.
        void setDamping (units::Hertz first, units::Hertz bypassFrom = units::Hertz { 20000.0 })
        {
            for (std::size_t i = 0; i < N; ++i)
                combs[i].setDamping (first.value >= bypassFrom.value
                                         ? bypassFrom
                                         : units::Hertz { first.value * specs[i].damping.value / specs[0].damping.value });
        }

        float process (float x)
        {
            float sum = 0.0f;
            for (auto& comb : combs)
                sum += comb.process (x);
            return sum;
        }

        const LowpassComb& comb (std::size_t i) const { return combs[i]; }
        static constexpr std::size_t size() { return N; }

    private:
        void applyDecay()
        {
            for (auto& comb : combs)
                comb.setGain (decayGainForLoop (comb.length(), decayTime));
        }

        std::array<CombSpec, N> specs {};
        units::Seconds extra {};
        std::array<LowpassComb, N> combs {};
        double scale = 1.0;
        units::Seconds decayTime { 2.0 };
    };
}
