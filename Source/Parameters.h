#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The plugin's parameters. Their IDs are what the host automates, what saved
// sessions store and what the page binds to (data-param="gain"), so don't
// change an ID once the plugin has shipped: add a new one instead.
//
// The page needs no code per parameter: the editor makes a relay for every
// parameter here, by its type (see Source/editor/WebBindings.h).
//==============================================================================
namespace params
{
    inline constexpr auto gain = "gain";         // float, dB: a slider relay
    inline constexpr auto bypass = "bypass";     // bool: a toggle relay
    inline constexpr auto channels = "channels"; // choice: a combo-box relay

    // The parameter version hint that AU hosts need. Give parameters you add
    // later a higher number.
    inline constexpr int version = 1;

    // The order of the channels choices; the stored value is the index.
    enum class Channels { stereo, mono, swap };

    // The lowest gain, which means silence.
    inline constexpr float minGainDb = -60.0f;
    inline constexpr float maxGainDb = 12.0f;

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
