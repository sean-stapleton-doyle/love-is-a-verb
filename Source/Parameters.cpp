#include "Parameters.h"

namespace params
{
    namespace
    {
        std::unique_ptr<juce::AudioParameterFloat> makeFloat (const char* id, const char* name, Range r,
                                                              juce::NormalisableRange<float> range,
                                                              const char* label, int decimals)
        {
            return std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { id, version },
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

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { bypass, version }, "Bypass", false));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { mode, version }, "Mode",
            juce::StringArray { "Plate", "Moorer", "FDN", "Gerzon", "Tape echo" }, static_cast<int> (Mode::plate)));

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
            juce::StringArray { "Synchronous", "Asynchronous" }, static_cast<int> (Timing::asynchronous)));
        layout.add (makeFloat (grainPosition, "Grain position", ranges::grainPositionMs, skewed (ranges::grainPositionMs, 0.1f, 500.0f), "ms", 1));
        layout.add (makeFloat (grainPositionSpray, "Grain position spray", ranges::grainPositionSprayMs, skewed (ranges::grainPositionSprayMs, 0.1f, 200.0f), "ms", 1));
        layout.add (makeFloat (grainPitch, "Grain pitch", ranges::grainPitch, linear (ranges::grainPitch, 0.01f), "st", 2));
        layout.add (makeFloat (grainPitchSpray, "Grain pitch spray", ranges::grainPitchSpray, linear (ranges::grainPitchSpray, 0.01f), "st", 2));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { grainEnvelope, version }, "Grain envelope",
            juce::StringArray { "Gaussian", "Tukey", "Expodec", "Rexpodec" }, static_cast<int> (Envelope::gaussian)));
        layout.add (makeFloat (grainPanSpray, "Grain pan spray", ranges::grainPanSpray, linear (ranges::grainPanSpray, 0.001f), "", 3));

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

        // The tape echo (docs/tape-echo.md, "The mode parameter").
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

        return layout;
    }
}
