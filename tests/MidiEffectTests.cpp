// Render tests for the MIDI effect kind (PLUGIN_KIND midi-effect).

#include "Harness.h"

#if JucePlugin_IsMidiEffect

using test::Harness;

namespace
{
    // The messages left after processing, in order.
    std::vector<juce::MidiMessage> run (Harness& h, std::initializer_list<juce::MidiMessage> messages)
    {
        juce::MidiBuffer midi;
        int position = 0;

        for (const auto& message : messages)
            midi.addEvent (message, position++);

        h.process (midi);

        std::vector<juce::MidiMessage> out;

        for (const auto metadata : midi)
            out.push_back (metadata.getMessage());

        return out;
    }
}

class MidiEffectTests : public juce::UnitTest
{
public:
    MidiEffectTests() : UnitTest ("Render: MIDI effect", "render") {}

    void runTest() override
    {
        const auto on = juce::MidiMessage::noteOn (1, 60, static_cast<juce::uint8> (100));

        beginTest ("it is a MIDI effect: MIDI in and out, no audio");
        {
            Harness h;
            expect (h.processor.acceptsMidi());
            expect (h.processor.producesMidi());
            expect (h.processor.isMidiEffect());
            expectEquals (h.processor.getTotalNumInputChannels(), 0);
            expectEquals (h.processor.getTotalNumOutputChannels(), 0);
        }

        beginTest ("0 dB leaves velocities unchanged");
        {
            Harness h;
            const auto out = run (h, { on });
            expect (out.size() == 1 && out[0].getVelocity() == 100);
        }

        beginTest ("-6 dB halves velocities");
        {
            Harness h;
            h.set (params::gain, -6.0f);
            const auto out = run (h, { on });
            expect (out.size() == 1);
            expectWithinAbsoluteError (static_cast<int> (out[0].getVelocity()), 50, 1);
        }

        beginTest ("the lowest gain keeps a note-on a note-on");
        {
            Harness h;
            h.set (params::gain, params::minGainDb);
            const auto out = run (h, { on });
            expect (out.size() == 1 && out[0].isNoteOn() && out[0].getVelocity() == 1);
        }

        beginTest ("+12 dB stops at velocity 127");
        {
            Harness h;
            h.set (params::gain, params::maxGainDb);
            const auto out = run (h, { on });
            expect (out.size() == 1 && out[0].getVelocity() == 127);
        }

        beginTest ("note-offs and controllers pass unchanged");
        {
            Harness h;
            h.set (params::gain, -6.0f);
            const auto off = juce::MidiMessage::noteOff (1, 60, static_cast<juce::uint8> (64));
            const auto cc = juce::MidiMessage::controllerEvent (1, 1, 99);
            const auto out = run (h, { off, cc });
            expect (out.size() == 2);
            expect (out.size() == 2 && out[0].isNoteOff() && out[0].getVelocity() == 64);
            expect (out.size() == 2 && out[1].isController() && out[1].getControllerValue() == 99);
        }

        beginTest ("bypass passes MIDI through unchanged");
        {
            Harness h;
            h.set (params::gain, -20.0f);
            h.set (params::bypass, 1.0f);
            const auto out = run (h, { on });
            expect (out.size() == 1 && out[0].getVelocity() == 100);
        }
    }
};

static MidiEffectTests midiEffectTests;

#endif
