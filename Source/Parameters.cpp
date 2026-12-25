#include "Parameters.h"

namespace params
{
    namespace
    {
        std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const char* name, Range r,
                                                              juce::NormalisableRange<float> range,
                                                              const char* label, int decimals, int hint = version)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, hint },
                name,
                range,
                r.def,
                juce::AudioParameterFloatAttributes {}
                    .withLabel (label)
                    .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); }));
        }

        juce::NormalisableRange<float> linear (Range r, float step)
        {
            return { r.min, r.max, step };
        }

        // Skewed so the middle of the travel sits at centre.
        juce::NormalisableRange<float> skewed (Range r, float step, float centre)
        {
            juce::NormalisableRange<float> range { r.min, r.max, step };
            range.setSkewForCentre (centre);
            return range;
        }

        // Frequencies: the middle of the travel near 4.5 kHz.
        juce::NormalisableRange<float> frequency (Range r)
        {
            return skewed (r, 1.0f, 4500.0f);
        }
    }

    // A menu's choices, then spare places up to its fixed length
    // (docs/algorithms-and-styles.md, "Room to grow").
    static juce::StringArray withSpares (juce::StringArray choices, int places)
    {
        while (choices.size() < places)
            choices.add ("Spare " + juce::String (choices.size() + 1));
        return choices;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bypass, version }, "Bypass", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { algorithm, version }, "Algorithm",
            withSpares ({ "Plate", "Moorer", "FDN", "Gerzon", "Tape echo", "Expanse", "Ambient", "Spectral", "Resonator" }, algorithmPlaces), static_cast<int> (Algorithm::plate)));

        layout.add (makeFloat (predelay, "Predelay", ranges::predelayMs, linear (ranges::predelayMs, 0.1f), "ms", 1));
        layout.add (makeFloat (bandwidth, "Bandwidth", ranges::bandwidthHz, frequency (ranges::bandwidthHz), "Hz", 0));
        layout.add (makeFloat (inputDiffusion, "Input diffusion", ranges::inputDiffusion, linear (ranges::inputDiffusion, 0.001f), "", 3));
        layout.add (makeFloat (decayTime, "Decay", ranges::decayTimeS, skewed (ranges::decayTimeS, 0.01f, 2.0f), "s", 2));
        layout.add (makeFloat (damping, "Damping", ranges::dampingHz, frequency (ranges::dampingHz), "Hz", 0));
        layout.add (makeFloat (modulationDepth, "Modulation depth", ranges::modulationDepth, linear (ranges::modulationDepth, 0.001f), "", 3));
        layout.add (makeFloat (modulationRate, "Modulation rate", ranges::modulationRateHz, linear (ranges::modulationRateHz, 0.01f), "Hz", 2));
        layout.add (makeFloat (size, "Size", ranges::size, linear (ranges::size, 0.001f), "", 3));
        layout.add (makeFloat (mix, "Mix", ranges::mix, linear (ranges::mix, 0.001f), "", 3));
        layout.add (makeFloat (early, "Early", ranges::early, linear (ranges::early, 0.001f), "", 3));
        layout.add (makeFloat (width, "Width", ranges::width, linear (ranges::width, 0.001f), "", 3));
        layout.add (makeFloat (spread, "Spread", ranges::spread, linear (ranges::spread, 0.001f), "", 3));
        layout.add (makeFloat (balance, "Balance", ranges::balance, linear (ranges::balance, 0.001f), "", 3));

        layout.add (makeFloat (grainAmount, "Grain amount", ranges::grainAmount, linear (ranges::grainAmount, 0.001f), "", 3));
        layout.add (makeFloat (grainDuration, "Grain duration", ranges::grainDurationMs, skewed (ranges::grainDurationMs, 0.1f, 200.0f), "ms", 1));
        layout.add (makeFloat (grainDensity, "Grain density", ranges::grainDensityHz, skewed (ranges::grainDensityHz, 0.1f, 30.0f), "Hz", 1));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { grainTiming, version }, "Grain timing",
            juce::StringArray { "Random", "Even", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, static_cast<int> (Timing::random)));
        layout.add (makeFloat (grainPosition, "Grain position", ranges::grainPositionMs, skewed (ranges::grainPositionMs, 0.1f, 500.0f), "ms", 1));
        layout.add (makeFloat (grainPositionSpray, "Grain position spray", ranges::grainPositionSprayMs, skewed (ranges::grainPositionSprayMs, 0.1f, 200.0f), "ms", 1));
        layout.add (makeFloat (grainPitch, "Grain pitch", ranges::grainPitch, linear (ranges::grainPitch, 0.01f), "st", 2));
        layout.add (makeFloat (grainPitchSpray, "Grain pitch spray", ranges::grainPitchSpray, linear (ranges::grainPitchSpray, 0.01f), "st", 2));
        layout.add (makeFloat (grainShape, "Grain shape", ranges::grainShape, linear (ranges::grainShape, 0.001f), "", 3));
        layout.add (makeFloat (grainPanSpray, "Grain width", ranges::grainPanSpray, linear (ranges::grainPanSpray, 0.001f), "", 3));

        // The grains' switch, order, feedback, reverse and freeze (docs/grains.md).
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { grainOn, version }, "Grains on", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { grainOrder, version }, "Grain order",
            juce::StringArray { "Pre", "Post", "Parallel" }, static_cast<int> (GrainOrder::pre)));
        layout.add (makeFloat (grainFeedback, "Grain feedback", ranges::grainFeedback, linear (ranges::grainFeedback, 0.001f), "", 3));
        layout.add (makeFloat (grainReverse, "Grain reverse", ranges::grainReverse, linear (ranges::grainReverse, 0.001f), "", 3));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { grainFreeze, version }, "Grain freeze", false));
        layout.add (makeFloat (grainTone, "Grain tone", ranges::grainToneHz, skewed (ranges::grainToneHz, 1.0f, 5000.0f), "Hz", 0));
        layout.add (makeFloat (grainDiffusion, "Grain diffusion", ranges::grainDiffusion, linear (ranges::grainDiffusion, 0.001f), "", 3));

        // The taps (docs/clouds-rings-beads.md, "Taps").
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { grainEngine, version }, "Grain engine",
            juce::StringArray { "Cloud", "Taps" }, static_cast<int> (GrainEngine::cloud)));
        layout.add (makeFloat (tapTime, "Tap time", ranges::tapTimeMs, skewed (ranges::tapTimeMs, 0.1f, 300.0f), "ms", 1));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { tapSync, version }, "Tap sync",
            juce::StringArray { "Free", "1/2", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16" }, static_cast<int> (TapSync::eighthDotted)));
        layout.add (makeFloat (tapCount, "Taps", ranges::tapCount, linear (ranges::tapCount, 1.0f), "", 0));
        layout.add (makeFloat (tapFilter, "Tap filter", ranges::tapFilter, linear (ranges::tapFilter, 0.001f), "", 3));

        // The spectral and resonator algorithms (docs/clouds-rings-beads.md).
        layout.add (makeFloat (spectralWarp, "Spectral warp", ranges::spectralWarp, linear (ranges::spectralWarp, 0.001f), "", 3));
        layout.add (makeFloat (spectralShift, "Spectral shift", ranges::spectralShift, linear (ranges::spectralShift, 0.01f), "st", 2));
        layout.add (makeFloat (spectralPhase, "Spectral phase", ranges::spectralPhase, linear (ranges::spectralPhase, 0.001f), "", 3));
        layout.add (makeFloat (spectralRefresh, "Spectral refresh", ranges::spectralRefresh, linear (ranges::spectralRefresh, 0.001f), "", 3));
        layout.add (makeFloat (resonatorPitch, "Resonator pitch", ranges::resonatorPitch, linear (ranges::resonatorPitch, 0.01f), "", 2));
        layout.add (makeFloat (resonatorStructure, "Resonator structure", ranges::resonatorStructure, linear (ranges::resonatorStructure, 0.001f), "", 3));
        layout.add (makeFloat (resonatorBrightness, "Resonator brightness", ranges::resonatorBrightness, linear (ranges::resonatorBrightness, 0.001f), "", 3));
        layout.add (makeFloat (resonatorPosition, "Resonator position", ranges::resonatorPosition, linear (ranges::resonatorPosition, 0.001f), "", 3));

        // The ambient algorithm (docs/ambient.md).
        layout.add (makeFloat (ambientDecay, "Ambient decay", ranges::ambientDecayS, skewed (ranges::ambientDecayS, 0.1f, 10.0f), "s", 1));
        layout.add (makeFloat (ambientBloom, "Ambient bloom", ranges::ambientBloomS, skewed (ranges::ambientBloomS, 0.01f, 1.0f), "s", 2));
        layout.add (makeFloat (ambientShimmer, "Ambient shimmer", ranges::ambientShimmer, linear (ranges::ambientShimmer, 0.001f), "", 3));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { ambientInterval, version }, "Ambient interval",
            juce::StringArray { "Octave up", "Fifth up", "Oct + fifth", "Octave down" }, static_cast<int> (Interval::octaveUp)));
        layout.add (makeFloat (ambientTone, "Ambient tone", ranges::ambientToneHz, frequency (ranges::ambientToneHz), "Hz", 0));
        layout.add (makeFloat (ambientLowCut, "Ambient low cut", ranges::ambientLowCutHz, skewed (ranges::ambientLowCutHz, 1.0f, 120.0f), "Hz", 0));
        layout.add (makeFloat (ambientRate, "Ambient rate", ranges::ambientRateHz, skewed (ranges::ambientRateHz, 0.001f, 0.3f), "Hz", 3));
        layout.add (makeFloat (ambientDepth, "Ambient depth", ranges::ambientDepth, linear (ranges::ambientDepth, 0.001f), "", 3));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { ambientHold, version }, "Ambient hold", false));
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { ambientPlayOver, version }, "Ambient play over", true));

        // The Expanse algorithm (docs/expanse.md).
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { expanseStyle, version }, "Expanse style",
            withSpares ({ "Wide", "Gather", "Cluster", "Swell", "Twins", "Halo" }, expanseStylePlaces), static_cast<int> (ExpanseStyle::wide)));
        layout.add (makeFloat (expanseDecay, "Expanse decay", ranges::expanseDecayS, skewed (ranges::expanseDecayS, 0.1f, 15.0f), "s", 1));
        layout.add (makeFloat (expanseDelay, "Expanse delay", ranges::expanseDelayS, skewed (ranges::expanseDelayS, 0.001f, 0.5f), "s", 3));
        layout.add (makeFloat (expanseWarp, "Expanse warp", ranges::expanseWarp, linear (ranges::expanseWarp, 0.001f), "", 3));
        layout.add (makeFloat (expanseDensity, "Expanse density", ranges::expanseDensity, linear (ranges::expanseDensity, 0.001f), "", 3));
        layout.add (makeFloat (expanseRate, "Expanse rate", ranges::expanseRateHz, skewed (ranges::expanseRateHz, 0.001f, 0.3f), "Hz", 3));
        layout.add (makeFloat (expanseDepth, "Expanse depth", ranges::expanseDepth, linear (ranges::expanseDepth, 0.001f), "", 3));
        layout.add (makeFloat (expanseTone, "Expanse tone", ranges::expanseToneHz, frequency (ranges::expanseToneHz), "Hz", 0));
        layout.add (makeFloat (expanseLowCut, "Expanse low cut", ranges::expanseLowCutHz, skewed (ranges::expanseLowCutHz, 1.0f, 120.0f), "Hz", 0));

        // The LFOs (docs/lfos.md).
        layout.add (makeFloat (lfo1Rate, "LFO 1 rate", ranges::lfo1RateHz, skewed (ranges::lfo1RateHz, 0.001f, 0.1f), "Hz", 3));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfo1Shape, version }, "LFO 1 shape", juce::StringArray { "Sine", "Triangle", "Random" }, 0));
        layout.add (makeFloat (lfo1Amount, "LFO 1 amount", ranges::lfoAmount, linear (ranges::lfoAmount, 0.001f), "", 3));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfo1Target, version }, "LFO 1 target",
            juce::StringArray { "Off", "Mix", "Tone", "Low cut", "Width", "Echo density", "Shimmer", "Grain position", "Grain density", "Grain pitch" }, 0));
        layout.add (makeFloat (lfo2Rate, "LFO 2 rate", ranges::lfo2RateHz, skewed (ranges::lfo2RateHz, 0.001f, 0.1f), "Hz", 3));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfo2Shape, version }, "LFO 2 shape", juce::StringArray { "Sine", "Triangle", "Random" }, 2));
        layout.add (makeFloat (lfo2Amount, "LFO 2 amount", ranges::lfoAmount, linear (ranges::lfoAmount, 0.001f), "", 3));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { lfo2Target, version }, "LFO 2 target",
            juce::StringArray { "Off", "Mix", "Tone", "Low cut", "Width", "Echo density", "Shimmer", "Grain position", "Grain density", "Grain pitch" }, 0));

        // The tape echo (docs/tape-echo.md, "The algorithm parameter").
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { tapeHeads, version }, "Heads",
            juce::StringArray { "1", "2", "3", "1+2", "2+3", "1+3", "1+2+3" }, static_cast<int> (Heads::one)));
        layout.add (makeFloat (repeatRate, "Repeat rate", ranges::repeatRate, linear (ranges::repeatRate, 0.001f), "", 3));
        layout.add (makeFloat (intensity, "Intensity", ranges::intensity, linear (ranges::intensity, 0.001f), "", 3));
        layout.add (makeFloat (echoLevel, "Echo", ranges::echoLevel, linear (ranges::echoLevel, 0.001f), "", 3));
        layout.add (makeFloat (springLevel, "Spring", ranges::springLevel, linear (ranges::springLevel, 0.001f), "", 3));
        layout.add (makeFloat (bass, "Bass", ranges::bassDb, linear (ranges::bassDb, 0.1f), "dB", 1));
        layout.add (makeFloat (treble, "Treble", ranges::trebleDb, linear (ranges::trebleDb, 0.1f), "dB", 1));
        layout.add (makeFloat (inputDrive, "Input", ranges::inputDriveDb, linear (ranges::inputDriveDb, 0.1f), "dB", 1));
        layout.add (makeFloat (wowFlutter, "Wow and flutter", ranges::wowFlutter, linear (ranges::wowFlutter, 0.001f), "", 3));
        layout.add (makeFloat (tapeDrive, "Tape drive", ranges::tapeDriveDb, linear (ranges::tapeDriveDb, 0.1f), "dB", 1));

        // After 0.1.0, so last here and with a later version hint: hosts then
        // keep the order they had (docs/buffer-and-sync.md, "Parameters").
        layout.add (makeFloat (grainBuffer, "Grain buffer", ranges::grainBufferS, skewed (ranges::grainBufferS, 0.01f, 10.0f), "s", 2, secondVersion));
        const juce::StringArray notes { "Free", "1/32", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2T", "1/2", "1/2D",
                                        "1 bar", "2 bars", "4 bars", "8 bars", "16 bars", "32 bars" };
        jassert (notes.size() == syncCount);
        for (const auto& [id, name] : std::initializer_list<std::pair<const char*, const char*>> {
                 { grainBufferSync, "Grain buffer sync" },
                 { grainPositionSync, "Grain position snap" },
                 { grainDurationSync, "Grain duration sync" },
                 { predelaySync, "Predelay sync" },
                 { expanseDelaySync, "Expanse delay sync" },
                 { ambientBloomSync, "Ambient bloom sync" },
                 { tapeSync, "Tape echo sync" },
                 { lfo1Sync, "LFO 1 sync" },
                 { lfo2Sync, "LFO 2 sync" } })
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, secondVersion }, name, withSpares (notes, syncPlaces), 0));

        return layout;
    }
}
