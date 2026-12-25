#pragma once

#include "../Source/PluginProcessor.h"
#include "../Source/Parameters.h"

// Runs the processor offline, for the render tests of each plugin kind.
namespace test
{
    inline constexpr double sampleRate = 48000.0;
    inline constexpr int blockSize = 512;

    // Long enough for the 20 ms gain ramp to finish.
    inline constexpr int settleBlocks = 4;

    struct Harness
    {
        PluginProcessor processor;

        Harness()
        {
            processor.setRateAndBufferSizeDetails (sampleRate, blockSize);
            processor.prepareToPlay (sampleRate, blockSize);
        }

        void set (const char* id, float value)
        {
            auto* parameter = processor.getState().getParameter (id);
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        }

        int numChannels() const
        {
            return juce::jmax (processor.getTotalNumInputChannels(), processor.getTotalNumOutputChannels());
        }

        // Effect: feeds constant left/right values for a few blocks and
        // returns the last block, after any gain ramp has finished.
        juce::AudioBuffer<float> render (float left, float right)
        {
            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;

            for (int block = 0; block < settleBlocks; ++block)
            {
                juce::FloatVectorOperations::fill (buffer.getWritePointer (0), left, blockSize);
                juce::FloatVectorOperations::fill (buffer.getWritePointer (1), right, blockSize);
                processor.processBlock (buffer, midi);
            }

            return buffer;
        }

        // Instrument or MIDI effect: processes one block with the given MIDI,
        // which the processor may change, and returns the audio.
        juce::AudioBuffer<float> process (juce::MidiBuffer& midi)
        {
            juce::AudioBuffer<float> buffer (numChannels(), blockSize);
            buffer.clear();
            processor.processBlock (buffer, midi);
            return buffer;
        }

        juce::AudioBuffer<float> process()
        {
            juce::MidiBuffer none;
            return process (none);
        }
    };

    // A host that plays, with the tempo, bar and position a test gives it.
    struct Host : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (tempo);
            p.setTimeSignature (TimeSignature { numerator, denominator });
            p.setPpqPosition (quarters);
            p.setIsPlaying (playing);
            return p;
        }
        double tempo = 90.0, quarters = 0.0;
        int numerator = 4, denominator = 4;
        bool playing = true;
    };
}
