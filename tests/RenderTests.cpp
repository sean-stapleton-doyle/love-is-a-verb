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

    void runTest() override
    {
        beginTest ("0 dB passes the input unchanged");
        {
            Harness h;
            const auto out = h.render (0.5f, -0.25f);
            expect (near (out.getSample (0, blockSize - 1), 0.5f));
            expect (near (out.getSample (1, blockSize - 1), -0.25f));
        }

        beginTest ("-6 dB halves the level");
        {
            Harness h;
            h.set (params::gain, -6.0f);
            const auto out = h.render (0.5f, -0.25f);
            const auto expected = juce::Decibels::decibelsToGain (-6.0f);
            expectWithinAbsoluteError (out.getSample (0, blockSize - 1), 0.5f * expected, 1.0e-4f);
            expectWithinAbsoluteError (out.getSample (1, blockSize - 1), -0.25f * expected, 1.0e-4f);
        }

        beginTest ("the lowest gain is silence");
        {
            Harness h;
            h.set (params::gain, params::minGainDb);
            const auto out = h.render (0.5f, -0.25f);
            expectEquals (out.getMagnitude (0, 0, blockSize), 0.0f);
            expectEquals (out.getMagnitude (1, 0, blockSize), 0.0f);
        }

        beginTest ("mono sends the average to both sides");
        {
            Harness h;
            h.set (params::channels, static_cast<float> (params::Channels::mono));
            const auto out = h.render (0.5f, -0.25f);
            expect (near (out.getSample (0, blockSize - 1), 0.125f));
            expect (near (out.getSample (1, blockSize - 1), 0.125f));
        }

        beginTest ("swap exchanges left and right");
        {
            Harness h;
            h.set (params::channels, static_cast<float> (params::Channels::swap));
            const auto out = h.render (0.5f, -0.25f);
            expect (near (out.getSample (0, blockSize - 1), -0.25f));
            expect (near (out.getSample (1, blockSize - 1), 0.5f));
        }

        beginTest ("bypass passes the input through, whatever the settings");
        {
            Harness h;
            h.set (params::gain, -20.0f);
            h.set (params::channels, static_cast<float> (params::Channels::swap));
            h.set (params::bypass, 1.0f);
            const auto out = h.render (0.5f, -0.25f);
            expectEquals (out.getSample (0, 0), 0.5f);
            expectEquals (out.getSample (1, 0), -0.25f);
            expectEquals (out.getSample (0, blockSize - 1), 0.5f);
            expectEquals (out.getSample (1, blockSize - 1), -0.25f);
        }

        beginTest ("the meter reports the output peak, then clears");
        {
            Harness h;
            h.set (params::gain, -6.0f);
            h.render (0.5f, -0.25f);
            auto& meter = h.processor.getOutputMeter();
            // The ramp from 0 dB starts on the first sample, so the peak sits just under the input.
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
            a.set (params::gain, -12.0f);
            a.set (params::bypass, 1.0f);
            a.set (params::channels, static_cast<float> (params::Channels::mono));
            juce::MemoryBlock saved;
            a.processor.getStateInformation (saved);

            Harness b;
            b.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
            auto& state = b.processor.getState();
            expectWithinAbsoluteError (state.getRawParameterValue (params::gain)->load(), -12.0f, 1.0e-4f);
            expectEquals (state.getRawParameterValue (params::bypass)->load(), 1.0f);
            expectEquals (state.getRawParameterValue (params::channels)->load(),
                          static_cast<float> (params::Channels::mono));
        }
    }
};

static CommonTests commonTests;
