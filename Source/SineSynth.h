#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

//==============================================================================
// The example instrument: a sine wave per note, with a short attack and a
// release. Used only when PLUGIN_KIND is instrument. Replace it with your own
// voices.
//==============================================================================
namespace plugin
{
    class SineSynth : public juce::Synthesiser
    {
    public:
        static constexpr int numVoices = 8;
        static constexpr float attackSeconds = 0.005f;
        static constexpr float releaseSeconds = 0.2f;

        SineSynth();
    };
}
