#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "PeakMeter.h"
#include "audition/Audition.h"
#include "audition/Player.h"
#include "dsp/Ambient.h"
#include "dsp/Expanse.h"
#include "dsp/Lfo.h"
#include "dsp/Fdn.h"
#include "dsp/Gerzon.h"
#include "dsp/AlgorithmCrossfade.h"
#include "dsp/Moorer.h"
#include "dsp/Plate.h"
#include "dsp/Granulator.h"
#include "dsp/Resonator.h"
#include "dsp/Spectral.h"
#include "dsp/TapeEcho.h"

//==============================================================================
// Love Is A Verb: the adapter between the host and liv:: (docs/domain-model.md,
// "Layers"). It reads the parameters once per block, turns them into
// settings, runs the granulator into the active algorithm (the plate, the
// Moorer reverb, the FDN or Gerzon's network) and mixes it with the dry
// input. Switching Algorithm crossfades the old algorithm and the new
// (docs/moorer.md, "Switching"). Gerzon's network takes the stereo input;
// the others take its mono sum (docs/gerzon.md, "Stereo input"), apart from
// the spectral, ambient and Expanse algorithms. The tape
// echo (docs/tape-echo.md) is the fifth algorithm.
//
// The template this came from supports instruments and MIDI effects too; this
// plugin is an effect only (PLUGIN_KIND effect).
//==============================================================================
namespace plugin
{
    inline constexpr bool isInstrument = JucePlugin_IsSynth != 0;
    inline constexpr bool isMidiEffect = JucePlugin_IsMidiEffect != 0;
    inline constexpr bool isEffect = ! isInstrument && ! isMidiEffect;

    static_assert (isEffect, "Love Is A Verb is an effect: set PLUGIN_KIND to effect");
}

class PluginProcessor : public juce::AudioProcessor
{
public:
    // The audition's settings file and timer matter only in the Standalone
    // app (docs/audition.md); tests pass their own.
    explicit PluginProcessor (plugin::Audition::Options = { plugin::Audition::defaultSettingsFile(), true, {} });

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
    double getTailLengthSeconds() const override;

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

    // The granulator's settings as the parameters give them now; for tests
    // that build a granulator of their own to compare with.
    liv::dsp::EmitterSettings currentGrainSettings() const { return grainSettings(); }

    // Where an LFO is, for the page. Any thread; a value may be one update
    // newer than its neighbour.
    static constexpr std::size_t lfoCount = 2;
    liv::dsp::LfoView lfoView (std::size_t index) const
    {
        const auto& v = lfoViews[index];
        return { v.value.load (std::memory_order_relaxed), v.phase.load (std::memory_order_relaxed),
                 v.from.load (std::memory_order_relaxed), v.to.load (std::memory_order_relaxed) };
    }

    // The tempo and the quarter notes in a bar that the note lengths go by, for
    // the page. Any thread.
    double currentTempo() const { return lastTempo.load(); }
    double currentBar() const { return lastBar.load(); }

    // The Standalone app's test player; nullptr in the VST3 and AU.
    plugin::Audition* getAudition() noexcept { return audition.get(); }

    // Standalone: renders the selected source through a copy of this
    // processor with the current settings. False if there is no audition or
    // a render is already running.
    bool startRender();

private:
    static BusesProperties busesForKind();
    liv::dsp::PlateSettings targetSettings() const;
    liv::dsp::MoorerSettings targetMoorerSettings() const;
    liv::dsp::TapeEchoSettings targetTapeSettings() const;
    liv::dsp::SpectralSettings spectralSettings() const;
    liv::dsp::ResonatorSettings resonatorSettings() const;
    liv::dsp::AmbientSettings ambientSettings() const;
    liv::dsp::ExpanseSettings expanseSettings() const;
    void setAlgorithm (int algorithm);
    void setGrains();
    void readLfos();
    struct LfoCycle
    {
        liv::units::Hertz rate;
        double quarters = 0.0;   // 0 while Sync is Free
    };
    LfoCycle lfoCycle (const std::atomic<float>& sync, const std::atomic<float>& rate) const;
    void advanceLfos (double seconds, const liv::dsp::SongPlace& place);
    float moved (float value, liv::dsp::LfoTarget target, const juce::NormalisableRange<float>& range) const;
    int wantedAlgorithm() const;
    void resetAlgorithm (int algorithm);
    liv::dsp::WetParts processAlgorithm (int algorithm, float left, float right);
    liv::dsp::EmitterSettings grainSettings() const;
    liv::dsp::TapSettings tapSettings() const;
    liv::units::Seconds synced (const std::atomic<float>& sync, double freeSeconds, const liv::dsp::TimeLimits& limits) const;
    liv::units::Seconds predelayTime() const;
    liv::units::Seconds expanseDelayTime() const;
    liv::units::Seconds ambientBloomTime() const;
    double tapeRepeatRate() const;
    liv::units::Seconds bufferTime() const;
    liv::units::Seconds grainDurationTime() const;
    liv::units::Seconds grainPositionTime (float knob) const;
    double tapSeconds() const;
    void readTransport();

    juce::AudioProcessorValueTreeState state;

    struct ParameterValues
    {
        std::atomic<float>& bypass;
        std::atomic<float>& algorithm;
        std::atomic<float>& predelay;
        std::atomic<float>& bandwidth;
        std::atomic<float>& inputDiffusion;
        std::atomic<float>& decayTime;
        std::atomic<float>& damping;
        std::atomic<float>& modulationDepth;
        std::atomic<float>& modulationRate;
        std::atomic<float>& size;
        std::atomic<float>& mix;
        std::atomic<float>& early;
        std::atomic<float>& width;
        std::atomic<float>& spread;
        std::atomic<float>& balance;
        std::atomic<float>& tapeHeads;
        std::atomic<float>& repeatRate;
        std::atomic<float>& intensity;
        std::atomic<float>& echoLevel;
        std::atomic<float>& springLevel;
        std::atomic<float>& bass;
        std::atomic<float>& treble;
        std::atomic<float>& inputDrive;
        std::atomic<float>& wowFlutter;
        std::atomic<float>& tapeDrive;
        std::atomic<float>& grainAmount;
        std::atomic<float>& grainDuration;
        std::atomic<float>& grainDensity;
        std::atomic<float>& grainTiming;
        std::atomic<float>& grainPosition;
        std::atomic<float>& grainBuffer;
        std::atomic<float>& grainPositionSpray;
        std::atomic<float>& grainPitch;
        std::atomic<float>& grainPitchSpray;
        std::atomic<float>& grainShape;
        std::atomic<float>& grainPanSpray;
        std::atomic<float>& grainOn;
        std::atomic<float>& grainOrder;
        std::atomic<float>& grainFeedback;
        std::atomic<float>& grainReverse;
        std::atomic<float>& grainFreeze;
        std::atomic<float>& grainTone;
        std::atomic<float>& grainDiffusion;
        std::atomic<float>& grainEngine;
        std::atomic<float>& tapTime;
        std::atomic<float>& tapSync;
        std::atomic<float>& tapCount;
        std::atomic<float>& tapFilter;
        std::atomic<float>& spectralWarp;
        std::atomic<float>& spectralShift;
        std::atomic<float>& spectralPhase;
        std::atomic<float>& spectralRefresh;
        std::atomic<float>& resonatorPitch;
        std::atomic<float>& resonatorStructure;
        std::atomic<float>& resonatorBrightness;
        std::atomic<float>& resonatorPosition;
        std::atomic<float>& ambientDecay;
        std::atomic<float>& ambientBloom;
        std::atomic<float>& ambientShimmer;
        std::atomic<float>& ambientInterval;
        std::atomic<float>& ambientTone;
        std::atomic<float>& ambientLowCut;
        std::atomic<float>& ambientRate;
        std::atomic<float>& ambientDepth;
        std::atomic<float>& ambientHold;
        std::atomic<float>& ambientPlayOver;
        std::atomic<float>& expanseStyle;
        std::atomic<float>& expanseDecay;
        std::atomic<float>& expanseDelay;
        std::atomic<float>& expanseWarp;
        std::atomic<float>& expanseDensity;
        std::atomic<float>& expanseRate;
        std::atomic<float>& expanseDepth;
        std::atomic<float>& expanseTone;
        std::atomic<float>& expanseLowCut;
        std::atomic<float>& lfo1Rate;
        std::atomic<float>& lfo1Shape;
        std::atomic<float>& lfo1Amount;
        std::atomic<float>& lfo1Target;
        std::atomic<float>& lfo2Rate;
        std::atomic<float>& lfo2Shape;
        std::atomic<float>& lfo2Amount;
        std::atomic<float>& lfo2Target;
        std::atomic<float>& grainBufferSync;
        std::atomic<float>& grainPositionSync;
        std::atomic<float>& grainDurationSync;
        std::atomic<float>& predelaySync;
        std::atomic<float>& expanseDelaySync;
        std::atomic<float>& ambientBloomSync;
        std::atomic<float>& tapeSync;
        std::atomic<float>& lfo1Sync;
        std::atomic<float>& lfo2Sync;
    };

    ParameterValues values;

    // The tape echo's seed: each instance its own, and a render's copy the
    // seed of the instance it copies, so that renders repeat
    // (docs/tape-echo.md, "Wow and flutter"; docs/audition.md).
    std::uint64_t tapeSeed;

    liv::dsp::Granulator granulator;
    liv::dsp::Plate plate;
    liv::dsp::MoorerReverb moorer;
    liv::dsp::FdnReverb fdn;
    liv::dsp::GerzonNetwork gerzon;
    liv::dsp::TapeEcho tapeEcho;
    liv::dsp::SpectralReverb spectral;
    liv::dsp::Resonator resonator;
    liv::dsp::AmbientReverb ambient;
    liv::dsp::ExpanseReverb expanse;
    liv::dsp::AlgorithmCrossfade algorithms;

    // Settings move towards their targets once per block (50 ms time
    // constant), so decay and damping changes don't zipper.
    liv::dsp::PlateSettings smoothed;
    liv::dsp::MoorerSettings smoothedMoorer;
    float smoothedSpread = 0.5f, smoothedBalance = 1.0f;
    liv::dsp::TapeEchoSettings smoothedTape;
    bool smoothedValid = false;
    float blockSmoothing = 1.0f;

    // The LFOs move the settings every 64 samples, counted across blocks
    // (docs/lfos.md, "Timing"). `pushes` is how far each target is moved, as
    // a share of its knob's travel. The ranges are copies, for the audio
    // thread.
    static constexpr int lfoStep = 64;
    std::array<liv::dsp::RoutedLfo, lfoCount> lfos { liv::dsp::RoutedLfo { 0x4C464F31 }, liv::dsp::RoutedLfo { 0x4C464F32 } };
    std::array<float, liv::dsp::lfoTargetCount> pushes {};
    struct SharedLfoView
    {
        std::atomic<float> value { 0.0f }, phase { 0.0f }, from { 0.0f }, to { 0.0f };
    };
    std::array<SharedLfoView, lfoCount> lfoViews;
    int untilLfoStep = 0;

    struct Ranges
    {
        juce::NormalisableRange<float> mix, damping, brightness, treble, ambientTone, expanseTone, ambientLowCut, expanseLowCut,
            width, density, shimmer, grainPosition, grainDensity, grainPitch;
    };
    Ranges knobs;

    // Mix and the grains' share (Grain amount while On, else 0) are ramped
    // per sample.
    juce::SmoothedValue<float> mix;
    juce::SmoothedValue<float> grainAmount;

    // Order changes fade the grains' share out over 20 ms, switch, and fade
    // it back in (docs/grains.md, "Order changes").
    params::GrainOrder grainOrder = params::GrainOrder::pre;
    float orderGain = 1.0f;
    float orderFade = 1.0f / 960.0f;
    float smoothedFeedback = 0.0f;

    // The taps (docs/clouds-rings-beads.md, "Taps"), and the host's tempo and
    // position, read once a block. The tempo stays at the last one given. The
    // tail length, which the host may ask for on another thread, reads the
    // copies in lastTempo and lastBar.
    float smoothedTapFilter = 0.0f;
    liv::dsp::Transport transport;
    double renderTempo = 0.0;   // the test player's, in the copy that renders. 0: none
    std::atomic<double> lastTempo { liv::dsp::Transport {}.tempo };
    std::atomic<double> lastBar { liv::dsp::Transport {}.bar };

    // The last sample's cloud. In Post the cloud is made after the algorithm, so
    // the Freeze send takes this one (docs/grain-wash.md, "Freeze send").
    float cloudLeft = 0.0f, cloudRight = 0.0f;
    float grainShare() const;

    bool wasBypassed = false;

    plugin::PeakMeter outputMeter;

    // Standalone only. The player's source replaces the device input before
    // the reverb. The player is declared first so that it outlives the
    // audition, which hands it sources until it is destroyed.
    liv::audition::Player player;
    std::unique_ptr<plugin::Audition> audition;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};
