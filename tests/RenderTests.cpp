#include "Harness.h"

// Render tests for the effect kind (PLUGIN_KIND effect), and the checks that
// hold for every kind. InstrumentTests.cpp and MidiEffectTests.cpp cover the
// others; each file registers only the tests for the kind being built.

using test::blockSize;
using test::Harness;

#if ! JucePlugin_IsSynth && ! JucePlugin_IsMidiEffect
namespace
{
    bool near (float a, float b) { return std::abs (a - b) < 1.0e-4f; }
}

class EffectTests : public juce::UnitTest
{
public:
    EffectTests() : UnitTest ("Render: effect", "render") {}

    // Feeds an impulse on both inputs, then silence, for `blocks` blocks;
    // returns the output as one buffer.
    static juce::AudioBuffer<float> impulse (Harness& h, int blocks)
    {
        juce::AudioBuffer<float> all (2, blocks * blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            if (b == 0)
            {
                buffer.setSample (0, 0, 1.0f);
                buffer.setSample (1, 0, 1.0f);
            }
            h.processor.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                all.copyFrom (c, b * blockSize, buffer, c, 0, blockSize);
        }
        return all;
    }

    void runTest() override
    {
        beginTest ("mix 0 passes the input unchanged");
        {
            Harness h;
            h.set (params::mix, 0.0f);
            const auto out = h.render (0.5f, -0.25f);
            expect (near (out.getSample (0, blockSize - 1), 0.5f));
            expect (near (out.getSample (1, blockSize - 1), -0.25f));
        }

        beginTest ("silence in gives silence out");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            const auto out = h.render (0.0f, 0.0f);
            expectEquals (out.getMagnitude (0, 0, blockSize), 0.0f);
            expectEquals (out.getMagnitude (1, 0, blockSize), 0.0f);
        }

        beginTest ("an impulse at full mix gives a decorrelated stereo tail");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            const auto out = impulse (h, 40);   // about 0.4 s

            // Energy after 200 ms, in both channels.
            const auto from = static_cast<int> (0.2 * test::sampleRate);
            const auto rest = out.getNumSamples() - from;
            expectGreaterThan (out.getRMSLevel (0, from, rest), 1.0e-4f);
            expectGreaterThan (out.getRMSLevel (1, from, rest), 1.0e-4f);

            // The two outputs come from different taps, so they differ.
            double difference = 0.0;
            for (int n = 0; n < out.getNumSamples(); ++n)
                difference += std::abs (out.getSample (0, n) - out.getSample (1, n));
            expectGreaterThan (difference, 1.0);
        }

        beginTest ("bypass passes the input through, whatever the settings");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            h.set (params::decay, 0.9f);
            h.set (params::bypass, 1.0f);
            const auto out = h.render (0.5f, -0.25f);
            expectEquals (out.getSample (0, 0), 0.5f);
            expectEquals (out.getSample (1, 0), -0.25f);
            expectEquals (out.getSample (0, blockSize - 1), 0.5f);
            expectEquals (out.getSample (1, blockSize - 1), -0.25f);
        }

        beginTest ("Grain amount 0 leaves the output as the plate alone makes it");
        {
            Harness a, b;
            a.set (params::mix, 1.0f);
            b.set (params::mix, 1.0f);
            b.set (params::grainDensity, 200.0f);   // grain settings do nothing while the amount is 0
            b.set (params::grainPitch, 7.0f);
            const auto outA = impulse (a, 20);
            const auto outB = impulse (b, 20);
            bool same = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < outA.getNumSamples(); ++n)
                    same = same && juce::exactlyEqual (outA.getSample (c, n), outB.getSample (c, n));
            expect (same);
        }

        beginTest ("Grain amount 1 changes the tail, and nothing goes non-finite");
        {
            Harness a, b;
            a.set (params::mix, 1.0f);
            b.set (params::mix, 1.0f);
            b.set (params::grainAmount, 1.0f);
            b.set (params::grainPosition, 100.0f);
            const auto outA = impulse (a, 60);
            const auto outB = impulse (b, 60);
            double difference = 0.0;
            bool finite = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < outB.getNumSamples(); ++n)
                {
                    difference += std::abs (outA.getSample (c, n) - outB.getSample (c, n));
                    finite = finite && std::isfinite (outB.getSample (c, n));
                }
            expect (finite);
            expectGreaterThan (difference, 1.0);
        }

        beginTest ("the tail length follows decay and predelay");
        {
            Harness h;
            h.set (params::decay, 0.5f);
            const auto shortTail = h.processor.getTailLengthSeconds();
            h.set (params::decay, 0.9f);
            h.set (params::predelay, 100.0f);
            const auto longTail = h.processor.getTailLengthSeconds();
            expectGreaterThan (shortTail, 1.0);
            expectGreaterThan (longTail, shortTail + 0.1);

            h.set (params::grainAmount, 0.5f);
            h.set (params::grainPosition, 500.0f);
            expectGreaterThan (h.processor.getTailLengthSeconds(), longTail + 0.5);
        }

        beginTest ("the meter reports the output peak, then clears");
        {
            Harness h;
            h.set (params::mix, 0.0f);
            h.render (0.5f, -0.25f);
            auto& meter = h.processor.getOutputMeter();
            expectWithinAbsoluteError (meter.take (0), 0.5f, 1.0e-3f);
            expectWithinAbsoluteError (meter.take (1), 0.25f, 1.0e-3f);
            expectEquals (meter.take (0), 0.0f);
        }
    }
};

static EffectTests effectTests;
#endif

class CommonTests : public juce::UnitTest
{
public:
    CommonTests() : UnitTest ("Render: every kind", "render") {}

    void runTest() override
    {
        beginTest ("the host's bypass is the bypass parameter");
        {
            Harness h;
            expect (h.processor.getBypassParameter() == h.processor.getState().getParameter (params::bypass));
        }

        beginTest ("the state saves and restores every parameter");
        {
            Harness a;
            a.set (params::decay, 0.8f);
            a.set (params::damping, 5000.0f);
            a.set (params::bypass, 1.0f);
            a.set (params::grainEnvelope, static_cast<float> (params::Envelope::rexpodec));
            a.set (params::grainPitch, -5.0f);
            juce::MemoryBlock saved;
            a.processor.getStateInformation (saved);

            Harness b;
            b.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
            auto& state = b.processor.getState();
            expectWithinAbsoluteError (state.getRawParameterValue (params::decay)->load(), 0.8f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::damping)->load(), 5000.0f, 1.0f);
            expectEquals (state.getRawParameterValue (params::bypass)->load(), 1.0f);
            expectEquals (state.getRawParameterValue (params::grainEnvelope)->load(), static_cast<float> (params::Envelope::rexpodec));
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainPitch)->load(), -5.0f, 1.0e-3f);
        }
    }
};

static CommonTests commonTests;
