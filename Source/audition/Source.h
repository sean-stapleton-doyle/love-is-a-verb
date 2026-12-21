#pragma once

#include <cstddef>
#include <string>
#include <vector>

// The audio the Standalone app's player plays (docs/audition.md, "Glossary"):
// a built-in signal or a file, always stereo, held in memory at one sample
// rate. Plain data, no JUCE.

namespace liv::audition
{
    struct Source
    {
        std::string name;
        double sampleRate = 0.0;
        std::vector<float> left;
        std::vector<float> right;

        std::size_t length() const noexcept { return left.size(); }

        // Both channels hold the same samples.
        static Source mono (std::string name, double sampleRate, std::vector<float> samples)
        {
            Source s;
            s.name = std::move (name);
            s.sampleRate = sampleRate;
            s.right = samples;
            s.left = std::move (samples);
            return s;
        }
    };
}
