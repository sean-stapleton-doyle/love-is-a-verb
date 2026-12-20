#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The plugin's parameters. Their IDs are what the host automates, what saved
// sessions store and what the page binds to (data-param="decay"), so don't
// change an ID once the plugin has shipped: add a new one instead.
//
// The names follow the glossary in docs/domain-model.md.
//
// The page needs no code per parameter: the editor makes a relay for every
// parameter here, by its type (see Source/editor/WebBindings.h).
//==============================================================================
namespace params
{
    inline constexpr auto bypass = "bypass";                    // bool
    inline constexpr auto predelay = "predelay";                // ms
    inline constexpr auto bandwidth = "bandwidth";              // Hz, input lowpass
    inline constexpr auto inputDiffusion = "inputDiffusion";    // 0..1
    inline constexpr auto decay = "decay";                      // gain per decay stage
    inline constexpr auto damping = "damping";                  // Hz, loop lowpass
    inline constexpr auto modulationDepth = "modulationDepth";  // 0..1 of the excursion
    inline constexpr auto modulationRate = "modulationRate";    // Hz
    inline constexpr auto size = "size";                        // scales the tank's times
    inline constexpr auto mix = "mix";                          // 0 dry .. 1 wet

    // The granular pre-diffuser.
    inline constexpr auto grainAmount = "grainAmount";              // 0 off .. 1 grains only
    inline constexpr auto grainDuration = "grainDuration";          // ms
    inline constexpr auto grainDensity = "grainDensity";            // grains per second
    inline constexpr auto grainTiming = "grainTiming";              // choice: Timing
    inline constexpr auto grainPosition = "grainPosition";          // ms behind the input
    inline constexpr auto grainPositionSpray = "grainPositionSpray";// ms
    inline constexpr auto grainPitch = "grainPitch";                // semitones
    inline constexpr auto grainPitchSpray = "grainPitchSpray";      // semitones
    inline constexpr auto grainEnvelope = "grainEnvelope";          // choice: Envelope
    inline constexpr auto grainPanSpray = "grainPanSpray";          // 0..1

    // The order of the choices; the stored value is the index. These match
    // liv::dsp::Timing and liv::dsp::EnvelopeShape, which PluginProcessor checks.
    enum class Timing { synchronous, asynchronous };
    enum class Envelope { gaussian, tukey, expodec, rexpodec };

    // The parameter version hint that AU hosts need. Give parameters you add
    // later a higher number.
    inline constexpr int version = 1;

    struct Range
    {
        float min, max, def;
    };

    // The ranges, shared by the layout and the tests (docs/domain-model.md,
    // "The plate", "Parameters").
    namespace ranges
    {
        inline constexpr Range predelayMs { 0.0f, 500.0f, 0.0f };
        inline constexpr Range bandwidthHz { 1000.0f, 20000.0f, 20000.0f };
        inline constexpr Range inputDiffusion { 0.0f, 1.0f, 1.0f };
        inline constexpr Range decay { 0.0f, 0.99f, 0.5f };
        inline constexpr Range dampingHz { 1000.0f, 20000.0f, 18000.0f };
        inline constexpr Range modulationDepth { 0.0f, 1.0f, 0.5f };
        inline constexpr Range modulationRateHz { 0.1f, 4.0f, 1.0f };
        inline constexpr Range size { 0.5f, 1.5f, 1.0f };
        inline constexpr Range mix { 0.0f, 1.0f, 0.3f };

        inline constexpr Range grainAmount { 0.0f, 1.0f, 0.0f };
        inline constexpr Range grainDurationMs { 5.0f, 200.0f, 40.0f };
        inline constexpr Range grainDensityHz { 1.0f, 200.0f, 50.0f };
        inline constexpr Range grainPositionMs { 0.0f, 1000.0f, 50.0f };
        inline constexpr Range grainPositionSprayMs { 0.0f, 1000.0f, 20.0f };
        inline constexpr Range grainPitch { -12.0f, 12.0f, 0.0f };
        inline constexpr Range grainPitchSpray { 0.0f, 12.0f, 0.0f };
        inline constexpr Range grainPanSpray { 0.0f, 1.0f, 0.5f };
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
