#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

//==============================================================================
// The plugin's parameters. Their IDs are what the host automates, what saved
// sessions store and what the page binds to (data-param="decayTime"), so don't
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
    inline constexpr auto algorithm = "algorithm";                        // choice: Algorithm
    inline constexpr auto predelay = "predelay";                // ms
    inline constexpr auto bandwidth = "bandwidth";              // Hz, input lowpass
    inline constexpr auto inputDiffusion = "inputDiffusion";    // 0..1
    inline constexpr auto decayTime = "decayTime";              // s, time to fall 60 dB
    inline constexpr auto damping = "damping";                  // Hz, loop lowpass
    inline constexpr auto modulationDepth = "modulationDepth";  // 0..1 of the excursion
    inline constexpr auto modulationRate = "modulationRate";    // Hz
    inline constexpr auto size = "size";                        // scales the tank's times
    inline constexpr auto mix = "mix";                          // 0 dry .. 1 wet

    // The Moorer and FDN algorithms (docs/moorer.md, docs/fdn.md).
    inline constexpr auto early = "early";                      // 0..1, early reflections' gain
    inline constexpr auto width = "width";                      // 0 mono .. 1 each channel its own bank or taps

    // The spectral and resonator algorithms (docs/clouds-rings-beads.md).
    inline constexpr auto spectralWarp = "spectralWarp";                  // -1..1, bends the frequencies
    inline constexpr auto spectralShift = "spectralShift";                // semitones
    inline constexpr auto spectralPhase = "spectralPhase";                // 0..1, how random
    inline constexpr auto spectralRefresh = "spectralRefresh";            // 0 held .. 1
    inline constexpr auto resonatorPitch = "resonatorPitch";              // a MIDI note number
    inline constexpr auto resonatorStructure = "resonatorStructure";      // 0 squeezed .. 0.28 harmonic .. 1 stretched
    inline constexpr auto resonatorBrightness = "resonatorBrightness";    // 0..1
    inline constexpr auto resonatorPosition = "resonatorPosition";        // 0..1

    // The ambient algorithm (docs/ambient.md). Its Decay and Tone are its own, so
    // that it sounds like itself as soon as it is chosen.
    inline constexpr auto ambientDecay = "ambientDecay";                  // s
    inline constexpr auto ambientBloom = "ambientBloom";                  // s, 0 at once
    inline constexpr auto ambientShimmer = "ambientShimmer";              // 0..1
    inline constexpr auto ambientInterval = "ambientInterval";            // choice
    inline constexpr auto ambientTone = "ambientTone";                    // Hz, the half-decay frequency
    inline constexpr auto ambientLowCut = "ambientLowCut";                // Hz
    inline constexpr auto ambientRate = "ambientRate";                    // Hz, the lines' motion (docs/lfos.md)
    inline constexpr auto ambientDepth = "ambientDepth";                  // 0..1
    inline constexpr auto ambientHold = "ambientHold";                    // on/off
    inline constexpr auto ambientPlayOver = "ambientPlayOver";            // on/off: a hold leaves half the tank live (docs/expanse.md)

    // The Expanse algorithm (docs/expanse.md), with a Decay and Tone of its own too.
    inline constexpr auto expanseStyle = "expanseStyle";                  // choice: ExpanseStyle
    inline constexpr auto expanseDecay = "expanseDecay";                  // s
    inline constexpr auto expanseDelay = "expanseDelay";                  // s, the longest line
    inline constexpr auto expanseWarp = "expanseWarp";                    // 0 equal lines .. 1
    inline constexpr auto expanseDensity = "expanseDensity";              // 0 echoes .. 1 wash
    inline constexpr auto expanseRate = "expanseRate";                    // Hz, as Ambient's
    inline constexpr auto expanseDepth = "expanseDepth";                  // 0..1
    inline constexpr auto expanseTone = "expanseTone";                    // Hz, the half-decay frequency
    inline constexpr auto expanseLowCut = "expanseLowCut";                // Hz

    // The two LFOs (docs/lfos.md).
    inline constexpr auto lfo1Rate = "lfo1Rate";
    inline constexpr auto lfo1Shape = "lfo1Shape";
    inline constexpr auto lfo1Amount = "lfo1Amount";
    inline constexpr auto lfo1Target = "lfo1Target";
    inline constexpr auto lfo2Rate = "lfo2Rate";
    inline constexpr auto lfo2Shape = "lfo2Shape";
    inline constexpr auto lfo2Amount = "lfo2Amount";
    inline constexpr auto lfo2Target = "lfo2Target";

    // The Gerzon algorithm (docs/gerzon.md).
    inline constexpr auto spread = "spread";                    // 0..1: the short unit's angle, 0° to 45°
    inline constexpr auto balance = "balance";                  // 0 Gerzon's 36% reverb .. 1 all reverb

    // The tape echo algorithm (docs/tape-echo.md).
    inline constexpr auto tapeHeads = "tapeHeads";              // choice: Heads
    inline constexpr auto repeatRate = "repeatRate";            // 0 slowest tape .. 1 fastest
    inline constexpr auto intensity = "intensity";              // 0..1, feedback; the loop sustains above 2/3
    inline constexpr auto echoLevel = "echoLevel";              // 0..1
    inline constexpr auto springLevel = "springLevel";          // 0..1
    inline constexpr auto bass = "bass";                        // dB, low shelf
    inline constexpr auto treble = "treble";                    // dB, high shelf
    inline constexpr auto inputDrive = "inputDrive";            // dB, into the preamp
    inline constexpr auto wowFlutter = "wowFlutter";            // 0..1, scales every speed disturbance
    inline constexpr auto tapeDrive = "tapeDrive";              // dB, into the tape curve

    // The granulator.
    inline constexpr auto grainAmount = "grainAmount";              // 0 none .. 1 grains only, while grainOn
    inline constexpr auto grainDuration = "grainDuration";          // ms
    inline constexpr auto grainDensity = "grainDensity";            // grains per second
    inline constexpr auto grainTiming = "grainTiming";              // choice: Timing
    inline constexpr auto grainPosition = "grainPosition";          // ms behind the input, at a grainBuffer of 6 s
    inline constexpr auto grainBuffer = "grainBuffer";              // s, how far back grainPosition reaches at its end (docs/buffer-and-sync.md)
    inline constexpr auto grainPositionSpray = "grainPositionSpray";// ms
    inline constexpr auto grainPitch = "grainPitch";                // semitones
    inline constexpr auto grainPitchSpray = "grainPitchSpray";      // semitones
    inline constexpr auto grainShape = "grainShape";                // 0 square .. 1/2 bell .. 1 reverse (docs/clouds-rings-beads.md)
    inline constexpr auto grainPanSpray = "grainPanSpray";          // 0..1, "Width" on the page
    inline constexpr auto grainOn = "grainOn";                      // the grains on or off (docs/grains.md)
    inline constexpr auto grainOrder = "grainOrder";                // choice: GrainOrder
    inline constexpr auto grainFeedback = "grainFeedback";          // 0..1; the loop sustains above 2/3
    inline constexpr auto grainReverse = "grainReverse";            // 0..1, the chance a grain reads backwards
    inline constexpr auto grainFreeze = "grainFreeze";              // the history stops recording
    inline constexpr auto grainTone = "grainTone";                  // Hz, the low-pass on the feedback (docs/grain-wash.md)
    inline constexpr auto grainDiffusion = "grainDiffusion";        // 0..1, the cloud through the allpasses

    // The taps, the grains' other engine (docs/clouds-rings-beads.md, "Taps").
    inline constexpr auto grainEngine = "grainEngine";              // choice: GrainEngine
    inline constexpr auto tapTime = "tapTime";                      // ms between taps, while tapSync is Free
    inline constexpr auto tapSync = "tapSync";                      // choice: TapSync
    inline constexpr auto tapCount = "tapCount";                    // 1..8
    inline constexpr auto tapFilter = "tapFilter";                  // -1 low-pass .. 0 off .. 1 high-pass

    // Times given as note lengths (docs/buffer-and-sync.md, "Sync"). All choices: Sync.
    inline constexpr auto grainBufferSync = "grainBufferSync";
    inline constexpr auto grainPositionSync = "grainPositionSync";
    inline constexpr auto grainDurationSync = "grainDurationSync";
    inline constexpr auto predelaySync = "predelaySync";
    inline constexpr auto expanseDelaySync = "expanseDelaySync";
    inline constexpr auto ambientBloomSync = "ambientBloomSync";
    inline constexpr auto tapeSync = "tapeSync";
    inline constexpr auto lfo1Sync = "lfo1Sync";
    inline constexpr auto lfo2Sync = "lfo2Sync";

    // The order of the choices; the stored value is the index. These match
    // the liv::dsp enums of the same names, which PluginProcessor checks.
    // An algorithm added later takes the first spare place, so no index moves
    // and the list keeps its length: hosts record a choice as a share of it
    // (docs/algorithms-and-styles.md, "Room to grow").
    enum class Algorithm { plate, moorer, fdn, gerzon, tapeEcho, expanse, ambient, spectral, resonator };
    inline constexpr int algorithmCount = 9, algorithmPlaces = 32;
    // Spare places here too.
    enum class ExpanseStyle { wide, gather, cluster, swell, twins, halo };
    inline constexpr int expanseStyleCount = 6, expanseStylePlaces = 16;
    enum class Heads { one, two, three, oneTwo, twoThree, oneThree, all };
    enum class Timing { random, even, half, quarter, quarterTriplet, eighth, eighthTriplet, sixteenth, sixteenthTriplet, thirtySecond };
    enum class Interval { octaveUp, fifthUp, octaveAndFifth, octaveDown };
    enum class GrainEngine { cloud, taps };
    enum class LfoShape { sine, triangle, random };
    enum class LfoTarget { off, mix, tone, lowCut, width, echoDensity, shimmer, grainPosition, grainDensity, grainPitch };
    enum class TapSync { free, half, quarterDotted, quarter, quarterTriplet, eighthDotted, eighth, eighthTriplet, sixteenth };
    enum class GrainOrder { pre, post, parallel };
    // liv::dsp::Sync, with spare places.
    inline constexpr int syncCount = 20, syncPlaces = 32;

    // The parameter version hint that AU hosts need. Give parameters you add
    // later a higher number.
    inline constexpr int version = 1;
    inline constexpr int secondVersion = 2;     // after 0.1.0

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
        inline constexpr Range decayTimeS { 0.2f, 30.0f, 2.0f };
        inline constexpr Range dampingHz { 1000.0f, 20000.0f, 18000.0f };
        inline constexpr Range modulationDepth { 0.0f, 1.0f, 0.5f };
        inline constexpr Range modulationRateHz { 0.1f, 4.0f, 1.0f };
        inline constexpr Range size { 0.5f, 1.5f, 1.0f };
        inline constexpr Range mix { 0.0f, 1.0f, 0.3f };
        inline constexpr Range early { 0.0f, 1.0f, 1.0f };
        inline constexpr Range width { 0.0f, 1.0f, 1.0f };
        inline constexpr Range spread { 0.0f, 1.0f, 0.5f };
        inline constexpr Range balance { 0.0f, 1.0f, 1.0f };

        inline constexpr Range repeatRate { 0.0f, 1.0f, 0.5f };
        inline constexpr Range intensity { 0.0f, 1.0f, 0.3f };
        inline constexpr Range echoLevel { 0.0f, 1.0f, 0.5f };
        inline constexpr Range springLevel { 0.0f, 1.0f, 0.3f };
        inline constexpr Range bassDb { -10.0f, 10.0f, 0.0f };
        inline constexpr Range trebleDb { -10.0f, 10.0f, 0.0f };
        inline constexpr Range inputDriveDb { -12.0f, 24.0f, 0.0f };
        inline constexpr Range wowFlutter { 0.0f, 1.0f, 0.3f };
        inline constexpr Range tapeDriveDb { -12.0f, 12.0f, 0.0f };

        inline constexpr Range grainAmount { 0.0f, 1.0f, 0.5f };
        inline constexpr Range grainDurationMs { 5.0f, 2000.0f, 300.0f };
        inline constexpr Range grainDensityHz { 1.0f, 200.0f, 12.0f };
        inline constexpr Range grainPositionMs { 0.0f, 6000.0f, 400.0f };
        inline constexpr Range grainBufferS { 1.0f, 60.0f, 6.0f };
        inline constexpr Range grainPositionSprayMs { 0.0f, 2000.0f, 300.0f };
        inline constexpr Range grainPitch { -12.0f, 12.0f, 0.0f };
        inline constexpr Range grainPitchSpray { 0.0f, 12.0f, 0.0f };
        inline constexpr Range spectralWarp { -1.0f, 1.0f, 0.0f };
        inline constexpr Range spectralShift { -12.0f, 12.0f, 0.0f };
        inline constexpr Range spectralPhase { 0.0f, 1.0f, 0.5f };
        inline constexpr Range spectralRefresh { 0.0f, 1.0f, 1.0f };
        inline constexpr Range resonatorPitch { 24.0f, 96.0f, 48.0f };
        inline constexpr Range resonatorStructure { 0.0f, 1.0f, 0.28f };
        inline constexpr Range resonatorBrightness { 0.0f, 1.0f, 0.5f };
        inline constexpr Range resonatorPosition { 0.0f, 1.0f, 0.3f };
        inline constexpr Range ambientDecayS { 1.0f, 60.0f, 12.0f };
        inline constexpr Range ambientBloomS { 0.0f, 4.0f, 0.8f };
        inline constexpr Range ambientShimmer { 0.0f, 1.0f, 0.25f };
        inline constexpr Range ambientToneHz { 1000.0f, 20000.0f, 5000.0f };
        inline constexpr Range ambientLowCutHz { 20.0f, 500.0f, 100.0f };
        inline constexpr Range ambientRateHz { 0.02f, 5.0f, 0.167f };
        inline constexpr Range ambientDepth { 0.0f, 1.0f, 0.25f };
        inline constexpr Range lfo1RateHz { 0.01f, 2.0f, 0.05f };
        inline constexpr Range lfo2RateHz { 0.01f, 2.0f, 0.03f };
        inline constexpr Range lfoAmount { -1.0f, 1.0f, 0.25f };
        inline constexpr Range expanseDecayS { 1.0f, 120.0f, 20.0f };
        inline constexpr Range expanseDelayS { 0.05f, 2.0f, 0.6f };
        inline constexpr Range expanseWarp { 0.0f, 1.0f, 0.6f };
        inline constexpr Range expanseDensity { 0.0f, 1.0f, 0.8f };
        inline constexpr Range expanseRateHz { 0.02f, 5.0f, 0.156f };
        inline constexpr Range expanseDepth { 0.0f, 1.0f, 0.2f };
        inline constexpr Range expanseToneHz { 1000.0f, 20000.0f, 6000.0f };
        inline constexpr Range expanseLowCutHz { 20.0f, 500.0f, 100.0f };
        inline constexpr Range grainShape { 0.0f, 1.0f, 0.5f };
        inline constexpr Range tapTimeMs { 20.0f, 1500.0f, 300.0f };
        inline constexpr Range tapCount { 1.0f, 8.0f, 3.0f };
        inline constexpr Range tapFilter { -1.0f, 1.0f, 0.0f };
        inline constexpr Range grainPanSpray { 0.0f, 1.0f, 0.7f };
        inline constexpr Range grainFeedback { 0.0f, 1.0f, 0.3f };
        inline constexpr Range grainReverse { 0.0f, 1.0f, 0.25f };
        inline constexpr Range grainToneHz { 1000.0f, 20000.0f, 6000.0f };
        inline constexpr Range grainDiffusion { 0.0f, 1.0f, 0.5f };
    }

    // Grain position is a place in the buffer: its range is for a buffer of
    // this length, the default, and stretches with it.
    inline constexpr double positionRangeS = 6.0;
    static_assert (static_cast<int> (ranges::grainPositionMs.max) == static_cast<int> (1000.0 * positionRangeS));
    static_assert (static_cast<int> (ranges::grainBufferS.def) == static_cast<int> (positionRangeS));

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
