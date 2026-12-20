#include "Parameters.h"

namespace params
{
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { gain, version },
            "Gain",
            juce::NormalisableRange<float> { minGainDb, maxGainDb, 0.1f },
            0.0f,
            juce::AudioParameterFloatAttributes {}
                .withLabel ("dB")
                .withStringFromValueFunction ([] (float value, int)
                                              {
                                                  return value <= minGainDb ? juce::String ("-inf")
                                                                            : juce::String (value, 1);
                                              })));

        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bypass, version }, "Bypass", false));

        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { channels, version },
            "Channels",
            juce::StringArray { "Stereo", "Mono", "Swap" },
            static_cast<int> (Channels::stereo)));

        return layout;
    }
}
