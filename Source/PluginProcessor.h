#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PeakMeter.h"
#include "SineSynth.h"

//==============================================================================
// The example plugin. PLUGIN_KIND in CMakeLists.txt picks what it is, through
// JUCE's JucePlugin_IsSynth and JucePlugin_IsMidiEffect macros:
//
//   effect       stereo gain, with stereo, mono or swapped channels
//   instrument   a sine synth, then the same gain and channels
//   midi-effect  passes MIDI through, scaling note velocities by the gain
//
// Bypass passes an effect's audio and a MIDI effect's MIDI through unchanged,
// and silences an instrument. Replace processBlock with your own processing.
//==============================================================================
namespace plugin
{
    inline constexpr bool isInstrument = JucePlugin_IsSynth != 0;
    inline constexpr bool isMidiEffect = JucePlugin_IsMidiEffect != 0;
    inline constexpr bool isEffect = ! isInstrument && ! isMidiEffect;
}

class PluginProcessor : public juce::AudioProcessor
{
public:
    PluginProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return JucePlugin_WantsMidiInput != 0; }
    bool producesMidi() const override { return JucePlugin_ProducesMidiOutput != 0; }
    bool isMidiEffect() const override { return plugin::isMidiEffect; }
    double getTailLengthSeconds() const override { return plugin::isInstrument ? plugin::SineSynth::releaseSeconds : 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Lets the host's own bypass button drive the bypass parameter.
    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    plugin::PeakMeter& getOutputMeter() noexcept { return outputMeter; }

private:
    static BusesProperties busesForKind();
    void processAudio (juce::AudioBuffer<float>&);
    void processMidi (juce::MidiBuffer&);

    juce::AudioProcessorValueTreeState state;

    std::atomic<float>& gainDb;
    std::atomic<float>& bypassed;
    std::atomic<float>& channelMode;

    // Ramps gain changes over 20 ms, so moving the knob doesn't click.
    juce::SmoothedValue<float> gain;

    plugin::PeakMeter outputMeter;

    // Used only when the plugin is an instrument.
    plugin::SineSynth synth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
