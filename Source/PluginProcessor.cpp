#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Parameters.h"
#include "algorithms/Ambients.h"
#include "algorithms/Expanses.h"
#include "algorithms/Fdns.h"
#include "algorithms/Gerzons.h"
#include "algorithms/Moorers.h"
#include "algorithms/Plates.h"
#include "algorithms/Granulators.h"
#include "algorithms/Resonators.h"
#include "algorithms/Spectrals.h"
#include "algorithms/TapeEchoes.h"

#include <limits>

namespace
{
    std::atomic<float>& valueOf (juce::AudioProcessorValueTreeState& state, const char* id)
    {
        return *state.getRawParameterValue (id);
    }

    // The choices' stored indices are the liv::dsp enums' values.
    // The algorithm indices the processor switches on.
    static_assert (static_cast<int> (params::Algorithm::plate) == 0);
    constexpr int moorerAlgorithm = static_cast<int> (params::Algorithm::moorer);
    constexpr int fdnAlgorithm = static_cast<int> (params::Algorithm::fdn);
    constexpr int gerzonAlgorithm = static_cast<int> (params::Algorithm::gerzon);
    constexpr int tapeEchoAlgorithm = static_cast<int> (params::Algorithm::tapeEcho);
    constexpr int spectralAlgorithm = static_cast<int> (params::Algorithm::spectral);
    constexpr int resonatorAlgorithm = static_cast<int> (params::Algorithm::resonator);
    constexpr int ambientAlgorithm = static_cast<int> (params::Algorithm::ambient);
    constexpr int expanseAlgorithm = static_cast<int> (params::Algorithm::expanse);
    static_assert (params::expanseStyleCount == static_cast<int> (liv::algorithms::expanseStyles.size()));
    static_assert (static_cast<int> (params::Heads::all) + 1 == static_cast<int> (liv::dsp::headChoices.size()));

    // Each instance's flutter, noise and springs from a seed of its own, so
    // that two instances don't wobble in step (docs/tape-echo.md, "Wow and
    // flutter").
    std::uint64_t nextTapeSeed()
    {
        static std::atomic<std::uint64_t> instances { 0 };
        return liv::dsp::Random::defaultSeed + 0x632BE59BD9B4E019ull * ++instances;
    }

    // The FDN has no controls of its own: it takes the plate's smoothed
    // shared settings and modulation, and the Moorer's Early and Width
    // (docs/fdn.md, "The algorithm parameter").
    liv::dsp::FdnSettings fdnSettingsFrom (const liv::dsp::PlateSettings& plate, const liv::dsp::MoorerSettings& moorer)
    {
        liv::dsp::FdnSettings s;
        s.predelay = plate.predelay;
        s.decayTime = plate.decayTime;
        s.damping = plate.damping;
        s.size = plate.size;
        s.modulationDepth = plate.modulationDepth;
        s.modulationRate = plate.modulationRate;
        s.early = moorer.early;
        s.width = moorer.width;
        return s;
    }

    // Gerzon's network: the shared settings, the Moorer's Width, and its own
    // Spread and Balance (docs/gerzon.md, "The algorithm parameter").
    liv::dsp::GerzonSettings gerzonSettingsFrom (const liv::dsp::PlateSettings& plate, const liv::dsp::MoorerSettings& moorer,
                                                 float spread, float balance)
    {
        liv::dsp::GerzonSettings s;
        s.predelay = plate.predelay;
        s.decayTime = plate.decayTime;
        s.damping = plate.damping;
        s.size = plate.size;
        s.spread = spread;
        s.balance = balance;
        s.width = moorer.width;
        return s;
    }

    static_assert (static_cast<int> (params::Timing::thirtySecond) == static_cast<int> (liv::dsp::Timing::thirtySecond));
    static_assert (static_cast<int> (params::TapSync::sixteenth) == static_cast<int> (liv::dsp::TapSync::sixteenth));
    static_assert (static_cast<int> (params::Interval::octaveDown) == static_cast<int> (liv::dsp::Interval::octaveDown));
    static_assert (static_cast<int> (params::LfoShape::random) == static_cast<int> (liv::dsp::LfoShape::random));
    static_assert (static_cast<int> (params::LfoTarget::grainPitch) == static_cast<int> (liv::dsp::LfoTarget::grainPitch));
    static_assert (static_cast<std::size_t> (params::LfoTarget::grainPitch) + 1 == liv::dsp::lfoTargetCount);
    static_assert (static_cast<std::size_t> (params::syncCount) == liv::dsp::syncCount && params::syncCount <= params::syncPlaces);
    static_assert (static_cast<int> (params::GrainEngine::taps) == static_cast<int> (liv::dsp::Engine::taps));

    using Target = liv::dsp::LfoTarget;

    template <typename Enum>
    Enum choiceOf (const std::atomic<float>& value, Enum last)
    {
        return static_cast<Enum> (juce::jlimit (0, static_cast<int> (last), juce::roundToInt (value.load())));
    }

    // A time parameter's range, which its note length has to fit.
    constexpr liv::dsp::TimeLimits limitsOf (const params::Range& r, double perSecond = 1.0)
    {
        return { { static_cast<double> (r.min) / perSecond }, { static_cast<double> (r.max) / perSecond } };
    }
}

PluginProcessor::BusesProperties PluginProcessor::busesForKind()
{
    return BusesProperties()
        .withInput ("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
}

PluginProcessor::PluginProcessor (plugin::Audition::Options auditionOptions)
    : AudioProcessor (busesForKind()),
      state (*this, nullptr, "PARAMETERS", params::createLayout()),
      values { valueOf (state, params::bypass),
               valueOf (state, params::algorithm),
               valueOf (state, params::predelay),
               valueOf (state, params::bandwidth),
               valueOf (state, params::inputDiffusion),
               valueOf (state, params::decayTime),
               valueOf (state, params::damping),
               valueOf (state, params::modulationDepth),
               valueOf (state, params::modulationRate),
               valueOf (state, params::size),
               valueOf (state, params::mix),
               valueOf (state, params::early),
               valueOf (state, params::width),
               valueOf (state, params::spread),
               valueOf (state, params::balance),
               valueOf (state, params::tapeHeads),
               valueOf (state, params::repeatRate),
               valueOf (state, params::intensity),
               valueOf (state, params::echoLevel),
               valueOf (state, params::springLevel),
               valueOf (state, params::bass),
               valueOf (state, params::treble),
               valueOf (state, params::inputDrive),
               valueOf (state, params::wowFlutter),
               valueOf (state, params::tapeDrive),
               valueOf (state, params::grainAmount),
               valueOf (state, params::grainDuration),
               valueOf (state, params::grainDensity),
               valueOf (state, params::grainTiming),
               valueOf (state, params::grainPosition),
               valueOf (state, params::grainBuffer),
               valueOf (state, params::grainPositionSpray),
               valueOf (state, params::grainPitch),
               valueOf (state, params::grainPitchSpray),
               valueOf (state, params::grainShape),
               valueOf (state, params::grainPanSpray),
               valueOf (state, params::grainOn),
               valueOf (state, params::grainOrder),
               valueOf (state, params::grainFeedback),
               valueOf (state, params::grainReverse),
               valueOf (state, params::grainFreeze),
               valueOf (state, params::grainTone),
               valueOf (state, params::grainDiffusion),
               valueOf (state, params::grainEngine),
               valueOf (state, params::tapTime),
               valueOf (state, params::tapSync),
               valueOf (state, params::tapCount),
               valueOf (state, params::tapFilter),
               valueOf (state, params::spectralWarp),
               valueOf (state, params::spectralShift),
               valueOf (state, params::spectralPhase),
               valueOf (state, params::spectralRefresh),
               valueOf (state, params::resonatorPitch),
               valueOf (state, params::resonatorStructure),
               valueOf (state, params::resonatorBrightness),
               valueOf (state, params::resonatorPosition),
               valueOf (state, params::ambientDecay),
               valueOf (state, params::ambientBloom),
               valueOf (state, params::ambientShimmer),
               valueOf (state, params::ambientInterval),
               valueOf (state, params::ambientTone),
               valueOf (state, params::ambientLowCut),
               valueOf (state, params::ambientRate),
               valueOf (state, params::ambientDepth),
               valueOf (state, params::ambientHold),
               valueOf (state, params::ambientPlayOver),
               valueOf (state, params::expanseStyle),
               valueOf (state, params::expanseDecay),
               valueOf (state, params::expanseDelay),
               valueOf (state, params::expanseWarp),
               valueOf (state, params::expanseDensity),
               valueOf (state, params::expanseRate),
               valueOf (state, params::expanseDepth),
               valueOf (state, params::expanseTone),
               valueOf (state, params::expanseLowCut),
               valueOf (state, params::lfo1Rate),
               valueOf (state, params::lfo1Shape),
               valueOf (state, params::lfo1Amount),
               valueOf (state, params::lfo1Target),
               valueOf (state, params::lfo2Rate),
               valueOf (state, params::lfo2Shape),
               valueOf (state, params::lfo2Amount),
               valueOf (state, params::lfo2Target),
               valueOf (state, params::grainBufferSync),
               valueOf (state, params::grainPositionSync),
               valueOf (state, params::grainDurationSync),
               valueOf (state, params::predelaySync),
               valueOf (state, params::expanseDelaySync),
               valueOf (state, params::ambientBloomSync),
               valueOf (state, params::tapeSync),
               valueOf (state, params::lfo1Sync),
               valueOf (state, params::lfo2Sync) },
      tapeSeed (nextTapeSeed()),
      granulator (liv::algorithms::granulator),
      plate (liv::algorithms::dattorroPlate),
      moorer (liv::algorithms::moorerHall),
      fdn (liv::algorithms::fdnHall),
      gerzon (liv::algorithms::gerzonStereo),
      tapeEcho (liv::algorithms::tapeEcho, tapeSeed),
      spectral (liv::algorithms::spectralCloud),
      resonator (liv::algorithms::resonatorBank),
      ambient (liv::algorithms::ambientSpace),
      expanse (liv::algorithms::expanse, liv::algorithms::expanseStyles),
      knobs { state.getParameterRange (params::mix), state.getParameterRange (params::damping),
              state.getParameterRange (params::resonatorBrightness), state.getParameterRange (params::treble),
              state.getParameterRange (params::ambientTone), state.getParameterRange (params::expanseTone),
              state.getParameterRange (params::ambientLowCut), state.getParameterRange (params::expanseLowCut),
              state.getParameterRange (params::width), state.getParameterRange (params::expanseDensity),
              state.getParameterRange (params::ambientShimmer), state.getParameterRange (params::grainPosition),
              state.getParameterRange (params::grainDensity), state.getParameterRange (params::grainPitch) }
{
    // The plugin's code is shared by every format, so this is decided at run
    // time. In the VST3 and AU there is no audition, and processBlock takes
    // the same path as before.
    if (wrapperType == wrapperType_Standalone)
        audition = std::make_unique<plugin::Audition> (player, std::move (auditionOptions));
}

liv::dsp::PlateSettings PluginProcessor::targetSettings() const
{
    liv::dsp::PlateSettings s;
    s.predelay = predelayTime();
    s.bandwidth = liv::units::Hertz { values.bandwidth.load() };
    s.inputDiffusion = values.inputDiffusion.load();
    s.decayTime = liv::units::Seconds { values.decayTime.load() };
    s.damping = liv::units::Hertz { values.damping.load() };
    s.modulationDepth = values.modulationDepth.load();
    s.modulationRate = liv::units::Hertz { values.modulationRate.load() };
    s.size = values.size.load();
    return s;
}

liv::dsp::MoorerSettings PluginProcessor::targetMoorerSettings() const
{
    liv::dsp::MoorerSettings s;
    s.predelay = predelayTime();
    s.decayTime = liv::units::Seconds { values.decayTime.load() };
    s.damping = liv::units::Hertz { values.damping.load() };
    s.size = values.size.load();
    s.early = values.early.load();
    s.width = values.width.load();
    return s;
}

liv::dsp::TapeEchoSettings PluginProcessor::targetTapeSettings() const
{
    liv::dsp::TapeEchoSettings s;
    s.predelay = predelayTime();
    s.heads = static_cast<int> (choiceOf (values.tapeHeads, params::Heads::all));
    s.repeatRate = tapeRepeatRate();
    s.intensity = values.intensity.load();
    s.echoLevel = values.echoLevel.load();
    s.springLevel = values.springLevel.load();
    s.bassDb = values.bass.load();
    s.trebleDb = values.treble.load();
    s.inputDb = values.inputDrive.load();
    s.tapeDriveDb = values.tapeDrive.load();
    s.wowFlutter = values.wowFlutter.load();
    return s;
}

// The two algorithms' own settings, straight from the parameters, and the shared
// ones smoothed: spectral frames overlap, and the resonator's bank moves with
// a 50 ms time constant of its own.
liv::dsp::SpectralSettings PluginProcessor::spectralSettings() const
{
    liv::dsp::SpectralSettings s;
    s.predelay = smoothed.predelay;
    s.decayTime = smoothed.decayTime;
    s.damping.value = moved (static_cast<float> (smoothed.damping.value), Target::tone, knobs.damping);
    s.warp = values.spectralWarp.load();
    s.shift = values.spectralShift.load();
    s.phase = values.spectralPhase.load();
    s.refresh = values.spectralRefresh.load();
    s.width = moved (smoothedMoorer.width, Target::width, knobs.width);
    return s;
}

liv::dsp::ResonatorSettings PluginProcessor::resonatorSettings() const
{
    liv::dsp::ResonatorSettings s;
    s.predelay = smoothed.predelay;
    s.decayTime = liv::units::Seconds { values.decayTime.load() };
    s.pitch = values.resonatorPitch.load();
    s.structure = values.resonatorStructure.load();
    s.brightness = moved (values.resonatorBrightness.load(), Target::tone, knobs.brightness);
    s.position = values.resonatorPosition.load();
    s.width = moved (values.width.load(), Target::width, knobs.width);
    return s;
}

// Straight from the parameters, apart from Predelay: the reverb moves its own
// settings with a 50 ms time constant.
liv::dsp::AmbientSettings PluginProcessor::ambientSettings() const
{
    liv::dsp::AmbientSettings s;
    s.predelay = smoothed.predelay;
    s.decayTime = liv::units::Seconds { values.ambientDecay.load() };
    s.bloom = ambientBloomTime();
    s.shimmer = moved (values.ambientShimmer.load(), Target::shimmer, knobs.shimmer);
    s.interval = choiceOf (values.ambientInterval, liv::dsp::Interval::octaveDown);
    s.tone = liv::units::Hertz { moved (values.ambientTone.load(), Target::tone, knobs.ambientTone) };
    s.lowCut = liv::units::Hertz { moved (values.ambientLowCut.load(), Target::lowCut, knobs.ambientLowCut) };
    s.rate = liv::units::Hertz { values.ambientRate.load() };
    s.depth = values.ambientDepth.load();
    s.size = static_cast<double> (values.size.load());
    s.width = moved (values.width.load(), Target::width, knobs.width);
    s.hold = values.ambientHold.load() >= 0.5f;
    s.playOver = values.ambientPlayOver.load() >= 0.5f;
    return s;
}

// As the ambient algorithm's.
liv::dsp::ExpanseSettings PluginProcessor::expanseSettings() const
{
    liv::dsp::ExpanseSettings s;
    s.predelay = smoothed.predelay;
    s.style = juce::roundToInt (values.expanseStyle.load());   // a spare place is Wide
    s.decayTime = liv::units::Seconds { values.expanseDecay.load() };
    s.delay = expanseDelayTime();
    s.warp = values.expanseWarp.load();
    s.density = moved (values.expanseDensity.load(), Target::echoDensity, knobs.density);
    s.tone = liv::units::Hertz { moved (values.expanseTone.load(), Target::tone, knobs.expanseTone) };
    s.lowCut = liv::units::Hertz { moved (values.expanseLowCut.load(), Target::lowCut, knobs.expanseLowCut) };
    s.rate = liv::units::Hertz { values.expanseRate.load() };
    s.depth = values.expanseDepth.load();
    s.width = moved (values.width.load(), Target::width, knobs.width);
    return s;
}

// A setting as the LFOs leave it: moved along its knob's travel, and stopped
// at the ends (docs/lfos.md, "Amount").
float PluginProcessor::moved (float value, liv::dsp::LfoTarget target, const juce::NormalisableRange<float>& range) const
{
    const auto push = pushes[static_cast<std::size_t> (target)];
    if (juce::exactlyEqual (push, 0.0f))
        return value;
    const auto travel = range.convertTo0to1 (juce::jlimit (range.start, range.end, value));
    return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, travel + push));
}

// An LFO's speed: its Rate, or one cycle a note, fitted to Rate's range.
PluginProcessor::LfoCycle PluginProcessor::lfoCycle (const std::atomic<float>& sync, const std::atomic<float>& rate) const
{
    constexpr auto range = params::ranges::lfo1RateHz;   // both LFOs' are the same
    const auto length = synced (sync, 0.0, { { 1.0 / static_cast<double> (range.max) }, { 1.0 / static_cast<double> (range.min) } });
    if (length.value <= 0.0)
        return { { rate.load() }, 0.0 };
    return { { 1.0 / length.value }, length.value * lastTempo.load() / 60.0 };
}

void PluginProcessor::readLfos()
{
    using namespace liv::dsp;
    const auto first = lfoCycle (values.lfo1Sync, values.lfo1Rate), second = lfoCycle (values.lfo2Sync, values.lfo2Rate);
    lfos[0].set ({ first.rate, choiceOf (values.lfo1Shape, LfoShape::random), values.lfo1Amount.load(), choiceOf (values.lfo1Target, LfoTarget::grainPitch), first.quarters });
    lfos[1].set ({ second.rate, choiceOf (values.lfo2Shape, LfoShape::random), values.lfo2Amount.load(), choiceOf (values.lfo2Target, LfoTarget::grainPitch), second.quarters });
}

// One step of both LFOs, and of the settings they move. With both off, no
// setting is touched.
void PluginProcessor::advanceLfos (double seconds, const liv::dsp::SongPlace& place)
{
    const auto before = pushes;
    pushes.fill (0.0f);
    for (std::size_t i = 0; i < lfos.size(); ++i)
    {
        lfos[i].advance ({ seconds }, place);
        const auto view = lfos[i].view();
        lfoViews[i].value.store (view.value, std::memory_order_relaxed);
        lfoViews[i].phase.store (view.phase, std::memory_order_relaxed);
        lfoViews[i].from.store (view.from, std::memory_order_relaxed);
        lfoViews[i].to.store (view.to, std::memory_order_relaxed);
        if (lfos[i].target() != Target::off)
            pushes[static_cast<std::size_t> (lfos[i].target())] += lfos[i].push();
    }

    const auto changed = [&] (Target first, Target last)
    {
        for (auto t = static_cast<std::size_t> (first); t <= static_cast<std::size_t> (last); ++t)
            if (! juce::exactlyEqual (pushes[t], before[t]))
                return true;
        return false;
    };
    if (changed (Target::mix, Target::mix))
        mix.setTargetValue (moved (values.mix.load(), Target::mix, knobs.mix));
    if (changed (Target::tone, Target::shimmer))
    {
        setAlgorithm (algorithms.active());
        if (algorithms.fadingOut() != liv::dsp::AlgorithmCrossfade::none)
            setAlgorithm (algorithms.fadingOut());
    }
    if (changed (Target::grainPosition, Target::grainPitch))
        setGrains();
}

// Hands an algorithm its settings: the smoothed ones, with the LFOs' pushes.
void PluginProcessor::setAlgorithm (int algorithm)
{
    auto shared = smoothed;
    shared.damping.value = moved (static_cast<float> (shared.damping.value), Target::tone, knobs.damping);
    auto stereo = smoothedMoorer;
    stereo.damping = shared.damping;
    stereo.width = moved (stereo.width, Target::width, knobs.width);

    if (algorithm == moorerAlgorithm)
        moorer.set (stereo);
    else if (algorithm == fdnAlgorithm)
        fdn.set (fdnSettingsFrom (shared, stereo));
    else if (algorithm == gerzonAlgorithm)
        gerzon.set (gerzonSettingsFrom (shared, stereo, smoothedSpread, smoothedBalance));
    else if (algorithm == tapeEchoAlgorithm)
    {
        auto tape = smoothedTape;
        tape.trebleDb = moved (static_cast<float> (tape.trebleDb), Target::tone, knobs.treble);
        tapeEcho.set (tape);
    }
    else if (algorithm == spectralAlgorithm)
        spectral.set (spectralSettings());
    else if (algorithm == resonatorAlgorithm)
        resonator.set (resonatorSettings());
    else if (algorithm == ambientAlgorithm)
        ambient.set (ambientSettings());
    else if (algorithm == expanseAlgorithm)
        expanse.set (expanseSettings());
    else
        plate.set (shared);
}

void PluginProcessor::setGrains()
{
    granulator.set (grainSettings());
    auto taps = tapSettings();
    taps.filter = smoothedTapFilter;
    granulator.setTaps (taps);
}

int PluginProcessor::wantedAlgorithm() const
{
    // A spare place is the plate.
    const auto index = juce::roundToInt (values.algorithm.load());
    return index >= 0 && index < params::algorithmCount ? index : static_cast<int> (params::Algorithm::plate);
}

void PluginProcessor::resetAlgorithm (int algorithm)
{
    if (algorithm == moorerAlgorithm)
        moorer.reset();
    else if (algorithm == fdnAlgorithm)
        fdn.reset();
    else if (algorithm == gerzonAlgorithm)
        gerzon.reset();
    else if (algorithm == tapeEchoAlgorithm)
        tapeEcho.reset();
    else if (algorithm == spectralAlgorithm)
        spectral.reset();
    else if (algorithm == resonatorAlgorithm)
        resonator.reset();
    else if (algorithm == ambientAlgorithm)
        ambient.reset();
    else if (algorithm == expanseAlgorithm)
        expanse.reset();
    else
        plate.reset();
}

liv::dsp::WetParts PluginProcessor::processAlgorithm (int algorithm, float left, float right)
{
    if (algorithm == gerzonAlgorithm)
        return gerzon.processParts (left, right);
    if (algorithm == spectralAlgorithm)
        return spectral.processParts (left, right);
    if (algorithm == ambientAlgorithm)
        return ambient.processParts (left, right);
    if (algorithm == expanseAlgorithm)
        return expanse.processParts (left, right);

    const auto mono = 0.5f * (left + right);
    if (algorithm == tapeEchoAlgorithm)
        return tapeEcho.processParts (mono);
    if (algorithm == resonatorAlgorithm)
        return resonator.processParts (mono);
    if (algorithm == moorerAlgorithm)
        return moorer.processParts (mono);
    if (algorithm == fdnAlgorithm)
        return fdn.processParts (mono);

    // The plate has no early reflections apart from its tail.
    liv::dsp::WetParts p;
    plate.processMono (mono, p.left, p.right);
    return p;
}

// A time control's time: its knob's, or its note's length at the last tempo,
// made to fit the control (docs/buffer-and-sync.md, "Sync"). Any thread.
liv::units::Seconds PluginProcessor::synced (const std::atomic<float>& sync, double freeSeconds, const liv::dsp::TimeLimits& limits) const
{
    const auto index = juce::roundToInt (sync.load());   // a spare place is Free
    const auto note = index > 0 && index < params::syncCount ? liv::dsp::noteOf (static_cast<liv::dsp::Sync> (index), lastBar.load()) : 0.0;
    return note > 0.0 ? liv::dsp::fitted ({ note * 60.0 / lastTempo.load() }, limits) : liv::units::Seconds { freeSeconds };
}

liv::units::Seconds PluginProcessor::predelayTime() const
{
    return synced (values.predelaySync, values.predelay.load() / 1000.0, limitsOf (params::ranges::predelayMs, 1000.0));
}

liv::units::Seconds PluginProcessor::expanseDelayTime() const
{
    return synced (values.expanseDelaySync, values.expanseDelay.load(), limitsOf (params::ranges::expanseDelayS));
}

liv::units::Seconds PluginProcessor::ambientBloomTime() const
{
    return synced (values.ambientBloomSync, values.ambientBloom.load(), limitsOf (params::ranges::ambientBloomS));
}

// The tape has one speed, and the heads stay where they are, so a note sets
// the last head that plays (docs/buffer-and-sync.md, "Tape echo").
double PluginProcessor::tapeRepeatRate() const
{
    const auto& tape = liv::algorithms::tapeEcho;
    const auto head = liv::dsp::lastHead (static_cast<int> (choiceOf (values.tapeHeads, params::Heads::all)));
    const auto note = synced (values.tapeSync, 0.0, liv::dsp::headLimits (tape, head));
    return note.value > 0.0 ? liv::dsp::repeatRateFor (tape, head, note) : static_cast<double> (values.repeatRate.load());
}

liv::units::Seconds PluginProcessor::bufferTime() const
{
    return synced (values.grainBufferSync, values.grainBuffer.load(), limitsOf (params::ranges::grainBufferS));
}

liv::units::Seconds PluginProcessor::grainDurationTime() const
{
    return synced (values.grainDurationSync, values.grainDuration.load() / 1000.0, limitsOf (params::ranges::grainDurationMs, 1000.0));
}

// Position is a place in the buffer, so it stretches with Buffer, and its note
// snaps it to a grid instead of setting it. knob is the parameter's value,
// with the LFOs' push.
liv::units::Seconds PluginProcessor::grainPositionTime (float knob) const
{
    const auto buffer = bufferTime();
    const liv::units::Seconds place { knob / 1000.0 * (buffer.value / params::positionRangeS) };   // the scale is exactly 1 at the default
    const auto grid = synced (values.grainPositionSync, 0.0, { { 0.0 }, buffer });
    return grid.value > 0.0 ? liv::dsp::snapped (place, grid, buffer) : place;
}

liv::dsp::EmitterSettings PluginProcessor::grainSettings() const
{
    liv::dsp::EmitterSettings s;
    s.duration = grainDurationTime();
    s.density = liv::units::Hertz { moved (values.grainDensity.load(), Target::grainDensity, knobs.grainDensity) };
    s.timing = choiceOf (values.grainTiming, liv::dsp::Timing::thirtySecond);
    s.position = grainPositionTime (moved (values.grainPosition.load(), Target::grainPosition, knobs.grainPosition));
    s.positionSpray = liv::units::Seconds { values.grainPositionSpray.load() / 1000.0 };
    s.pitch = moved (values.grainPitch.load(), Target::grainPitch, knobs.grainPitch);
    s.pitchSpray = values.grainPitchSpray.load();
    s.shape = values.grainShape.load();
    s.width = values.grainPanSpray.load();
    s.reverse = values.grainReverse.load();
    return s;
}

// The time between taps: Time, or Sync's note length at the last tempo.
double PluginProcessor::tapSeconds() const
{
    const auto note = liv::dsp::noteOf (choiceOf (values.tapSync, liv::dsp::TapSync::sixteenth));
    return note > 0.0 ? note * 60.0 / lastTempo.load() : values.tapTime.load() / 1000.0;
}

liv::dsp::TapSettings PluginProcessor::tapSettings() const
{
    liv::dsp::TapSettings s;
    s.time = liv::units::Seconds { tapSeconds() };
    s.count = juce::roundToInt (values.tapCount.load());
    s.pitch = moved (values.grainPitch.load(), Target::grainPitch, knobs.grainPitch);
    s.filter = values.tapFilter.load();
    s.width = values.grainPanSpray.load();
    return s;
}

// The host's tempo and position at the start of a block. A host that gives no
// position counts as stopped.
void PluginProcessor::readTransport()
{
    transport.playing = false;
    if (const auto own = audition != nullptr ? audition->getTempo() : renderTempo; own > 0.0)
        transport.tempo = own;
    if (auto* host = getPlayHead())
        if (const auto position = host->getPosition())
        {
            if (const auto tempo = position->getBpm(); tempo.hasValue() && *tempo > 0.0)
                transport.tempo = juce::jlimit (20.0, 999.0, *tempo);
            if (const auto quarters = position->getPpqPosition(); quarters.hasValue())
            {
                transport.position = *quarters;
                transport.playing = position->getIsPlaying();
            }
            if (const auto time = position->getTimeSignature(); time.hasValue() && time->numerator > 0 && time->denominator > 0)
                transport.bar = 4.0 * time->numerator / time->denominator;
        }
    lastTempo.store (transport.tempo);
    lastBar.store (transport.bar);
}

// Grain amount while the grains are on, else 0 (docs/grains.md, "On and off").
float PluginProcessor::grainShare() const
{
    return values.grainOn.load() >= 0.5f ? values.grainAmount.load() : 0.0f;
}

void PluginProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    readTransport();

    // The LFOs start from 0, where they move nothing.
    readLfos();
    for (auto& lfo : lfos)
        lfo.reset();
    pushes.fill (0.0f);
    untilLfoStep = 0;

    // Before prepare, whose reset starts the ramps where they should be.
    smoothedFeedback = values.grainFeedback.load();
    granulator.setFeedback (smoothedFeedback);
    granulator.setFreeze (values.grainFreeze.load() >= 0.5f);
    granulator.setTone (liv::units::Hertz { values.grainTone.load() });
    granulator.setDiffusion (values.grainDiffusion.load());
    granulator.setEngine (choiceOf (values.grainEngine, liv::dsp::Engine::taps));
    granulator.prepare ({ sampleRate, samplesPerBlock });
    granulator.setTransport (transport);
    granulator.set (grainSettings());
    smoothedTapFilter = values.tapFilter.load();
    granulator.setTaps (tapSettings());
    cloudLeft = cloudRight = 0.0f;
    plate.prepare ({ sampleRate, samplesPerBlock });
    moorer.prepare ({ sampleRate, samplesPerBlock });
    fdn.prepare ({ sampleRate, samplesPerBlock });
    gerzon.prepare ({ sampleRate, samplesPerBlock });
    smoothedTape = targetTapeSettings();
    tapeEcho.set (smoothedTape);
    tapeEcho.prepare ({ sampleRate, samplesPerBlock });

    smoothed = targetSettings();
    smoothedMoorer = targetMoorerSettings();
    smoothedValid = true;
    plate.set (smoothed);
    moorer.set (smoothedMoorer);
    fdn.set (fdnSettingsFrom (smoothed, smoothedMoorer));
    smoothedSpread = values.spread.load();
    smoothedBalance = values.balance.load();
    gerzon.set (gerzonSettingsFrom (smoothed, smoothedMoorer, smoothedSpread, smoothedBalance));

    spectral.set (spectralSettings());
    spectral.prepare ({ sampleRate, samplesPerBlock });
    resonator.set (resonatorSettings());
    resonator.prepare ({ sampleRate, samplesPerBlock });
    ambient.set (ambientSettings());
    ambient.prepare ({ sampleRate, samplesPerBlock });
    expanse.set (expanseSettings());
    expanse.prepare ({ sampleRate, samplesPerBlock });

    algorithms.prepare (sampleRate);
    algorithms.jumpTo (wantedAlgorithm());

    // One block's step towards a 50 ms time constant.
    blockSmoothing = static_cast<float> (1.0 - std::exp (-static_cast<double> (samplesPerBlock) / (0.05 * sampleRate)));

    mix.reset (sampleRate, 0.02);
    mix.setCurrentAndTargetValue (values.mix.load());
    grainAmount.reset (sampleRate, 0.02);
    grainAmount.setCurrentAndTargetValue (grainShare());
    grainOrder = choiceOf (values.grainOrder, params::GrainOrder::parallel);
    orderGain = 1.0f;
    orderFade = static_cast<float> (1.0 / (0.02 * sampleRate));
    wasBypassed = false;

    player.prepare (sampleRate);
    if (audition != nullptr)
        audition->setDeviceRate (sampleRate);
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainInputChannelSet() == layouts.getMainOutputChannelSet();
}

double PluginProcessor::getTailLengthSeconds() const
{
    // The active algorithm's. The plate's is the time it can really give, as its
    // gain is clamped; the Moorer's and the FDN's tails start after their
    // early reflections.
    const auto size = static_cast<double> (values.size.load());
    const auto wanted = liv::units::Seconds { values.decayTime.load() };
    const auto algorithm = wantedAlgorithm();
    // Gerzon's late tail can't fall below its Balance's floor.
    auto decayTime = algorithm == moorerAlgorithm ? wanted + liv::algorithms::moorerHall.early.back().time * size
                         : algorithm == fdnAlgorithm    ? wanted + liv::algorithms::fdnHall.early.back().time * size
                         : algorithm == gerzonAlgorithm ? liv::dsp::gerzonDecayFor (liv::algorithms::gerzonStereo.decay, wanted, values.balance.load(), size).late
                         : algorithm == tapeEchoAlgorithm ? liv::dsp::tapeEchoTail (liv::algorithms::tapeEcho, targetTapeSettings())
                                              : liv::dsp::estimatedDecayTime (liv::algorithms::dattorroPlate,
                                                                              liv::dsp::decayGainFor (liv::algorithms::dattorroPlate, wanted, size), size);

    // The spectral algorithm falls more slowly the fewer bins it refreshes, holds
    // for ever at none, and starts a frame late. The resonator's fundamental
    // falls in Decay.
    if (algorithm == spectralAlgorithm)
    {
        const auto refresh = static_cast<double> (values.spectralRefresh.load());
        const auto rate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
        decayTime = refresh > 0.0 ? liv::units::Seconds { wanted.value / refresh + static_cast<double> (liv::dsp::spectralFrame (liv::algorithms::spectralCloud, rate)) / rate }
                                  : liv::units::Seconds { std::numeric_limits<double>::infinity() };
    }
    else if (algorithm == resonatorAlgorithm)
    {
        decayTime = wanted;
    }
    else if (algorithm == ambientAlgorithm)   // it swells, then falls; or it is held
    {
        decayTime = { values.ambientHold.load() >= 0.5f ? std::numeric_limits<double>::infinity()
                                                        : ambientBloomTime().value + static_cast<double> (values.ambientDecay.load()) };
    }
    else if (algorithm == expanseAlgorithm)
    {
        const auto style = juce::roundToInt (values.expanseStyle.load());
        const auto& numbers = liv::algorithms::expanseStyles[static_cast<std::size_t> (style < params::expanseStyleCount ? style : 0)];
        decayTime = liv::units::Seconds { values.expanseDecay.load() }
                  + liv::dsp::expanseEntryLength (numbers, expanseDelayTime(), liv::algorithms::expanse);
    }

    const auto algorithmTail = decayTime.value + predelayTime().value;
    if (grainShare() <= 0.0f)
        return algorithmTail;

    // The grains' own tail (docs/grains.md, "Tail length"): a grain can start
    // as far back as the reach and last its duration; with feedback, each
    // pass keeps 1.5 x Feedback, so the tail lasts as many reaches as it
    // takes to fall 60 dB. Frozen, or at a gain of 1 or more, it never ends.
    // The taps reach as far as the last one.
    const auto reach = choiceOf (values.grainEngine, liv::dsp::Engine::taps) == liv::dsp::Engine::taps
        ? static_cast<double> (values.tapCount.load()) * tapSeconds()
        : grainPositionTime (values.grainPosition.load()).value + values.grainPositionSpray.load() / 1000.0 + grainDurationTime().value;
    const auto perPass = static_cast<double> (liv::algorithms::granulator.largestFeedbackGain * values.grainFeedback.load());
    const auto grainTail = values.grainFreeze.load() >= 0.5f || perPass >= 1.0 ? std::numeric_limits<double>::infinity()
                         : perPass > 1.0e-3 ? std::max (reach, std::min (60.0, reach * std::max (1.0, 3.0 / -std::log10 (perPass))))
                                            : reach;

    // Pre and Post: one after the other; Parallel: side by side.
    return choiceOf (values.grainOrder, params::GrainOrder::parallel) == params::GrainOrder::parallel
        ? std::max (algorithmTail, grainTail)
        : algorithmTail + grainTail;
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();

    for (auto channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, numSamples);

    // Standalone: a playing source replaces the device input.
    if (audition != nullptr && buffer.getNumChannels() >= 2)
        player.process (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);

    if (values.bypass.load() >= 0.5f)
    {
        // Pass the input through untouched. Clear the tank once, so that
        // un-bypassing doesn't bring back an old tail.
        if (! wasBypassed)
        {
            granulator.reset();
            cloudLeft = cloudRight = 0.0f;
            plate.reset();
            moorer.reset();
            fdn.reset();
            gerzon.reset();
            tapeEcho.reset();
            spectral.reset();
            resonator.reset();
            ambient.reset();
            expanse.reset();
        }
        wasBypassed = true;
        algorithms.jumpTo (wantedAlgorithm());
        mix.setCurrentAndTargetValue (values.mix.load());
        grainAmount.setCurrentAndTargetValue (grainShare());
        grainOrder = choiceOf (values.grainOrder, params::GrainOrder::parallel);
        orderGain = 1.0f;
    }
    else if (buffer.getNumChannels() >= 2)
    {
        wasBypassed = false;

        // First, as the note lengths below go by it.
        readTransport();

        const auto target = targetSettings();
        const auto k = static_cast<double> (blockSmoothing);
        const auto toward = [k] (auto from, auto to) { return static_cast<decltype (from)> (from + k * (to - from)); };

        smoothed.predelay.value = toward (smoothed.predelay.value, target.predelay.value);
        smoothed.bandwidth.value = toward (smoothed.bandwidth.value, target.bandwidth.value);
        smoothed.inputDiffusion = toward (smoothed.inputDiffusion, target.inputDiffusion);
        smoothed.decayTime.value = toward (smoothed.decayTime.value, target.decayTime.value);
        smoothed.damping.value = toward (smoothed.damping.value, target.damping.value);
        smoothed.modulationDepth = toward (smoothed.modulationDepth, target.modulationDepth);
        smoothed.modulationRate = target.modulationRate;
        smoothed.size = target.size;

        const auto moorerTarget = targetMoorerSettings();
        smoothedMoorer.predelay = smoothed.predelay;
        smoothedMoorer.decayTime = smoothed.decayTime;
        smoothedMoorer.damping = smoothed.damping;
        smoothedMoorer.size = moorerTarget.size;
        smoothedMoorer.early = toward (smoothedMoorer.early, moorerTarget.early);
        smoothedMoorer.width = toward (smoothedMoorer.width, moorerTarget.width);
        smoothedSpread = toward (smoothedSpread, values.spread.load());
        smoothedBalance = toward (smoothedBalance, values.balance.load());

        // The tape echo: Repeat rate goes straight to the motor, which is
        // its smoothing, and Heads to the heads' own 10 ms fades
        // (docs/tape-echo.md, "Motor", "Heads").
        const auto tapeTarget = targetTapeSettings();
        smoothedTape.predelay = smoothed.predelay;
        smoothedTape.heads = tapeTarget.heads;
        smoothedTape.repeatRate = tapeTarget.repeatRate;
        smoothedTape.intensity = toward (smoothedTape.intensity, tapeTarget.intensity);
        smoothedTape.echoLevel = toward (smoothedTape.echoLevel, tapeTarget.echoLevel);
        smoothedTape.springLevel = toward (smoothedTape.springLevel, tapeTarget.springLevel);
        smoothedTape.bassDb = toward (smoothedTape.bassDb, tapeTarget.bassDb);
        smoothedTape.trebleDb = toward (smoothedTape.trebleDb, tapeTarget.trebleDb);
        smoothedTape.inputDb = toward (smoothedTape.inputDb, tapeTarget.inputDb);
        smoothedTape.tapeDriveDb = toward (smoothedTape.tapeDriveDb, tapeTarget.tapeDriveDb);
        smoothedTape.wowFlutter = toward (smoothedTape.wowFlutter, tapeTarget.wowFlutter);

        readLfos();
        for (int algorithm = static_cast<int> (params::Algorithm::plate); algorithm <= expanseAlgorithm; ++algorithm)
            setAlgorithm (algorithm);

        // An algorithm that fades in starts from silence.
        if (const auto fadingIn = algorithms.begin (wantedAlgorithm()); fadingIn != liv::dsp::AlgorithmCrossfade::none)
            resetAlgorithm (fadingIn);

        mix.setTargetValue (moved (values.mix.load(), Target::mix, knobs.mix));
        grainAmount.setTargetValue (grainShare());
        granulator.setTransport (transport);
        granulator.setEngine (choiceOf (values.grainEngine, liv::dsp::Engine::taps));
        // The filter ends exactly on its value, as 0 switches it off.
        const auto filter = values.tapFilter.load();
        smoothedTapFilter = toward (smoothedTapFilter, filter);
        if (std::abs (smoothedTapFilter - filter) < 1.0e-3f)
            smoothedTapFilter = filter;
        setGrains();
        smoothedFeedback = toward (smoothedFeedback, values.grainFeedback.load());
        granulator.setFeedback (smoothedFeedback);
        granulator.setFreeze (values.grainFreeze.load() >= 0.5f);
        granulator.setTone (liv::units::Hertz { values.grainTone.load() });
        granulator.setDiffusion (values.grainDiffusion.load());
        const auto wantedOrder = choiceOf (values.grainOrder, params::GrainOrder::parallel);

        auto* left = buffer.getWritePointer (0);
        auto* right = buffer.getWritePointer (1);

        for (int i = 0; i < numSamples; ++i)
        {
            if (untilLfoStep == 0)
            {
                advanceLfos (lfoStep / getSampleRate(), { transport.position + i * transport.quartersPerSecond() / getSampleRate(), transport.playing });
                untilLfoStep = lfoStep;
            }
            --untilLfoStep;

            // A new Order waits until the grains' share has faded out. The
            // history's recording fades out with it and back in after, so
            // the seam between two sources is silent.
            granulator.setMuted (wantedOrder != grainOrder);
            if (wantedOrder != grainOrder)
            {
                orderGain = std::max (0.0f, orderGain - orderFade);
                if (orderGain <= 0.0f)
                    grainOrder = wantedOrder;
            }
            else
            {
                orderGain = std::min (1.0f, orderGain + orderFade);
            }
            const auto share = grainAmount.getNextValue() * orderGain;

            // The granulator runs once a sample, where Order puts it
            // (docs/grains.md, "Signal flow"). Pre: in stereo, before the
            // algorithms; the mono algorithms take the average of its outputs
            // (docs/gerzon.md, "Stereo input").
            float inLeft = left[i], inRight = right[i];
            if (grainOrder != params::GrainOrder::post)
                granulator.processCloud (left[i], right[i], share > 0.0f, cloudLeft, cloudRight);
            if (grainOrder == params::GrainOrder::pre && share > 0.0f)
            {
                inLeft = (1.0f - share) * inLeft + share * cloudLeft;
                inRight = (1.0f - share) * inRight + share * cloudRight;
            }

            // Frozen, Feedback sends the cloud into the algorithm as well
            // (docs/grain-wash.md, "Freeze send"); in Post, the last
            // sample's cloud.
            if (const auto send = granulator.freezeSend(); send > 0.0f)
            {
                inLeft += send * cloudLeft;
                inRight += send * cloudRight;
            }

            const auto fadingOut = algorithms.fadingOut();
            const auto active = processAlgorithm (algorithms.active(), inLeft, inRight);

            // Both run, both fed the input, until the fade ends.
            const auto old = fadingOut != liv::dsp::AlgorithmCrossfade::none ? processAlgorithm (fadingOut, inLeft, inRight) : liv::dsp::WetParts {};
            float wetLeft = 0.0f, wetRight = 0.0f;
            liv::dsp::mixFade (active, old, algorithms.nextGains(), wetLeft, wetRight);

            // Post: the grains read the algorithms' output. Post and Parallel
            // blend the cloud into the wet by the share.
            if (grainOrder == params::GrainOrder::post)
                granulator.processCloud (wetLeft, wetRight, share > 0.0f, cloudLeft, cloudRight);
            if (grainOrder != params::GrainOrder::pre && share > 0.0f)
            {
                wetLeft = (1.0f - share) * wetLeft + share * cloudLeft;
                wetRight = (1.0f - share) * wetRight + share * cloudRight;
            }

            const auto m = mix.getNextValue();
            left[i] = (1.0f - m) * left[i] + m * wetLeft;
            right[i] = (1.0f - m) * right[i] + m * wetRight;
        }
    }

    for (int channel = 0; channel < juce::jmin (buffer.getNumChannels(), plugin::PeakMeter::numChannels); ++channel)
        outputMeter.record (channel, buffer.getMagnitude (channel, 0, numSamples));
}

bool PluginProcessor::startRender()
{
    if (audition == nullptr)
        return false;

    // The copy is built as a plain processor (the wrapper type for new
    // processors is back to Undefined), so it has no audition of its own.
    juce::MemoryBlock settings;
    getStateInformation (settings);
    auto copy = std::make_unique<PluginProcessor> (plugin::Audition::Options { {}, false, {} });
    copy->setStateInformation (settings.getData(), static_cast<int> (settings.getSize()));
    copy->renderTempo = audition->getTempo();
    copy->tapeSeed = tapeSeed;
    copy->tapeEcho.setSeed (tapeSeed);
    return audition->startRender (std::move (copy));
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (const auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (state.state.getType()))
    {
        auto saved = juce::ValueTree::fromXml (*xml);

        // A parameter that a project from an older version doesn't have goes to
        // its default. JUCE would leave it where it is now, which could change
        // how the project sounds (docs/buffer-and-sync.md, "Nothing changes
        // until you ask").
        for (auto* parameter : getParameters())
            if (const auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter); ranged != nullptr && ! saved.getChildWithProperty ("id", ranged->paramID).isValid())
                saved.appendChild (juce::ValueTree { "PARAM", { { "id", ranged->paramID }, { "value", ranged->convertFrom0to1 (ranged->getDefaultValue()) } } }, nullptr);

        state.replaceState (saved);
    }
}

juce::AudioProcessorParameter* PluginProcessor::getBypassParameter() const
{
    return state.getParameter (params::bypass);
}

// The plugin's entry point: JUCE's wrappers call this to make an instance.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginProcessor();
}
