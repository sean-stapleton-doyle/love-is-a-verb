// Render tests for the instrument kind (PLUGIN_KIND instrument).

#include "Harness.h"

#if JucePlugin_IsSynth

using test::blockSize;
using test::Harness;
using test::sampleRate;

namespace
{
    constexpr int note = 69; // A4, 440 Hz

    juce::MidiBuffer noteOn()
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
        return midi;
    }

    juce::MidiBuffer noteOff()
    {
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        return midi;
    }

    // Plays the note and returns the next `blocks` blocks after the first.
    juce::AudioBuffer<float> playNote (Harness& h, int blocks)
    {
        auto on = noteOn();
        h.process (on);

        juce::AudioBuffer<float> held (2, blocks * blockSize);

        for (int block = 0; block < blocks; ++block)
        {
            const auto out = h.process();

            for (int channel = 0; channel < 2; ++channel)
                held.copyFrom (channel, block * blockSize, out, channel, 0, blockSize);
        }

        return held;
    }

    double frequencyOf (const juce::AudioBuffer<float>& audio)
    {
        int crossings = 0;
        const auto* samples = audio.getReadPointer (0);

        for (int i = 1; i < audio.getNumSamples(); ++i)
            if ((samples[i - 1] < 0.0f) != (samples[i] < 0.0f))
                ++crossings;

        return crossings / 2.0 / (audio.getNumSamples() / sampleRate);
    }
}

class InstrumentTests : public juce::UnitTest
{
public:
    InstrumentTests() : UnitTest ("Render: instrument", "render") {}

    void runTest() override
    {
        beginTest ("it is an instrument: MIDI in, stereo out, no audio in");
        {
            Harness h;
            expect (h.processor.acceptsMidi());
            expectEquals (h.processor.getTotalNumInputChannels(), 0);
            expectEquals (h.processor.getTotalNumOutputChannels(), 2);
        }

        beginTest ("a note sounds at its pitch");
        {
            Harness h;
            const auto held = playNote (h, 6);
            expect (held.getMagnitude (0, 0, held.getNumSamples()) > 0.1f, "the note is audible");
            expectWithinAbsoluteError (frequencyOf (held), 440.0, 440.0 * 0.02);
        }

        beginTest ("a note stops after its release");
        {
            Harness h;
            playNote (h, 2);
            auto off = noteOff();
            h.process (off);

            const auto releaseBlocks = static_cast<int> (plugin::SineSynth::releaseSeconds * sampleRate / blockSize) + 2;

            for (int block = 0; block < releaseBlocks; ++block)
                h.process();

            const auto after = h.process();
            expectEquals (after.getMagnitude (0, blockSize), 0.0f);
        }

        beginTest ("-6 dB halves the level");
        {
            Harness full;
            Harness half;
            half.set (params::gain, -6.0f);
            const auto a = playNote (full, 6);
            const auto b = playNote (half, 6);
            const auto start = 4 * blockSize; // after the gain ramp
            const auto ratio = b.getMagnitude (0, start, blockSize) / a.getMagnitude (0, start, blockSize);
            expectWithinAbsoluteError (ratio, juce::Decibels::decibelsToGain (-6.0f), 0.01f);
        }

        beginTest ("bypass silences it");
        {
            Harness h;
            h.set (params::bypass, 1.0f);
            const auto held = playNote (h, 4);
            expectEquals (held.getMagnitude (0, held.getNumSamples()), 0.0f);
        }

        beginTest ("the meter reports the output peak");
        {
            Harness h;
            playNote (h, 2);
            expect (h.processor.getOutputMeter().take (0) > 0.1f);
        }
    }
};

static InstrumentTests instrumentTests;

#endif
