#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Source.h"

#include <atomic>

//==============================================================================
// Renders a source through a processor, offline (docs/audition.md, "Render"):
// the source once, then silence for the processor's tail (at most 60 s) plus
// 0.5 s, written as a stereo 24-bit WAV, with a JSON file of the parameters
// beside it. Runs on whatever thread calls it; the processor must be one
// nothing else is using.
//==============================================================================
namespace plugin::render
{
    inline constexpr double maxTailSeconds = 60.0;
    inline constexpr double extraSeconds = 0.5;
    inline constexpr int blockSize = 512;

    struct Result
    {
        juce::File wav;
        juce::File json;
        juce::String error;
    };

    // How long the render of `source` through `processor` will be, in samples.
    juce::int64 lengthOf (const juce::AudioProcessor&, const liv::audition::Source&);

    // `progress` (if given) goes from 0 to 1; `cancel` (if given) stops the
    // render and deletes the files.
    Result toFile (juce::AudioProcessor&,
                   const liv::audition::Source&,
                   const juce::File& wav,
                   std::atomic<double>* progress = nullptr,
                   const std::atomic<bool>* cancel = nullptr);

    // The JSON written beside a render: the source, the rate and every
    // parameter's ID and value.
    juce::String describe (const juce::AudioProcessor&, const liv::audition::Source&);

    // A new file in `folder` named after the source and the time.
    juce::File nameFor (const juce::File& folder, const liv::audition::Source&, juce::Time);
}
