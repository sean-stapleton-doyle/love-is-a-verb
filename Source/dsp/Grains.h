#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Envelopes.h"
#include "Pan.h"
#include "Random.h"
#include "Transport.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>

// Grains, the emitter that births them and the cloud that holds them
// (docs/domain-model.md, "Granular" and "The granulator").
//
// A grain is a transient, enveloped, moving read of a delay line, the history.
// Times here are in samples at the current rate; EmitterSettings holds them in
// seconds and the emitter converts.

namespace liv::dsp
{
    // What the emitter decides for one grain.
    struct GrainSpec
    {
        double position = 0.0;  // source position: samples behind the write head at onset
        int length = 2;         // duration in samples, at least 2
        double rate = 1.0;      // playback rate; 1 is the original pitch
        float pan = 0.0f;       // -1 left .. 1 right
        GrainEnvelope envelope {};
    };

    // The read invariants. A grain born p samples behind the write head and
    // read at rate r is, n samples later, p + n·(h − r) samples behind it,
    // where h is how far the head moves a sample: 1, or 0 while the history
    // is frozen (docs/grains.md, "Freeze"). Over its life that read must stay
    // at or after the interpolator's minimum delay (it can't read the future:
    // p ≥ (r − h)·d + minimum) and inside the history
    // (max (p, p + (h − r)·d) ≤ capacity).
    template <Interpolator I>
    constexpr bool readsInside (const GrainSpec& g, double historyCapacity, double headStep = 1.0)
    {
        const auto end = g.position + static_cast<double> (g.length) * (headStep - g.rate);
        return g.length >= 2
            && std::min (g.position, end) >= I::minimumDelay
            && std::max (g.position, end) <= historyCapacity;
    }

    class Grain
    {
    public:
        void start (const GrainSpec& spec)
        {
            delay = spec.position;
            rate = spec.rate;
            length = spec.length;
            age = 0;
            envelope = spec.envelope;
            gains = panGains (spec.pan);
        }

        bool finished() const { return age >= length; }

        // Adds this sample of the grain to left and right, then moves on.
        // headStep is how far the write head moves after this sample: 1, or
        // 0 while the history is frozen. A grain born before Freeze turns
        // on or off can find its read running past an end of the history;
        // it is held there, where the history holds the silence the
        // recording faded to.
        // The two histories must have the same capacity.
        template <Interpolator I>
        void process (const DelayLine& historyLeft, const DelayLine& historyRight, float& left, float& right, double headStep = 1.0)
        {
            // The first and last samples land on the envelope's zeros.
            const auto phase = static_cast<float> (age) / static_cast<float> (length - 1);
            const auto e = envelope.at (phase);
            const auto x = e * historyLeft.read<I> (delay);
            const auto y = e * historyRight.read<I> (delay);
            left += gains.leftFromLeft * x + gains.leftFromRight * y;
            right += gains.rightFromLeft * x + gains.rightFromRight * y;
            delay = std::clamp (delay + headStep - rate, I::minimumDelay, historyLeft.capacity().value);
            ++age;
        }

        // A mono history: both sides read the same line.
        template <Interpolator I>
        void process (const DelayLine& history, float& left, float& right, double headStep = 1.0)
        {
            process<I> (history, history, left, right, headStep);
        }

    private:
        double delay = 0.0;
        double rate = 1.0;
        int length = 0;
        int age = 0;
        GrainEnvelope envelope;
        PanGains gains;
    };

    struct EmitterSettings
    {
        units::Seconds duration { 0.04 };
        units::Hertz density { 50.0 };
        Timing timing = Timing::random;
        units::Seconds position { 0.05 };
        units::Seconds positionSpray { 0.02 };
        float pitch = 0.0f;       // semitones
        float pitchSpray = 0.0f;  // semitones
        float shape = 0.5f;       // 0 square .. 1/3 decay .. 1/2 bell .. 1 reverse
        float width = 0.5f;       // 0 .. 1, see panSprayFor
        float reverse = 0.0f;     // the chance, 0 .. 1, that a grain reads backwards
    };

    // How far grains are panned at a Width: sparse grains stay near the
    // centre and a dense cloud spreads (docs/clouds-rings-beads.md, "Width").
    // fill is how many grains overlap on average.
    inline float panSprayFor (float width, double fill)
    {
        return width * static_cast<float> (0.25 + 0.75 * std::clamp (fill / 4.0, 0.0, 1.0));
    }

    // Decides when grains are born and draws each one's parameters. Spray is
    // a uniform spread of ± the spray around the set value. A drawn position
    // is moved as little as needed to keep the read invariants; a grain that
    // can't keep them at any position is refused and counted.
    template <Interpolator I = interpolation::Cubic>
    class Emitter
    {
    public:
        void prepare (const ProcessContext& context, units::Samples historyCapacity)
        {
            sampleRate = context.sampleRate;
            capacity = historyCapacity.value;
            beatStep = Transport {}.quartersPerSecond() / sampleRate;
            envelopeLength = 0;
            set (settings);
            reset();
        }

        void reset (std::uint64_t seed = Random::defaultSeed)
        {
            random.reseed (seed);
            countdown = 0.0;
            refusals = 0;
            lastOnset = onsetBefore (beat);
        }

        void set (const EmitterSettings& s)
        {
            const auto noteChanged = s.timing != settings.timing;
            const auto length = lengthOf (s);
            if (length != envelopeLength || std::abs (s.shape - settings.shape) > 0.0f)
                envelope = GrainEnvelope { s.shape, length, sampleRate };
            envelopeLength = length;
            settings = s;
            if (noteChanged)
                lastOnset = onsetBefore (beat);
        }

        // The host's tempo and position, for the note lengths
        // (docs/clouds-rings-beads.md, "Timing"). Once a block, before its
        // first sample. While the host plays, the beat follows its position,
        // so grains land on the grid after a jump; while it is stopped the
        // beat runs on at the last tempo.
        void setTransport (const Transport& t)
        {
            beatStep = t.quartersPerSecond() / sampleRate;
            if (t.playing)
            {
                // Two samples of slack: rounding isn't a jump.
                const auto jumped = ! wasPlaying || std::abs (t.position - beat) > 2.0 * beatStep;
                beat = t.position;
                if (jumped)
                    lastOnset = onsetBefore (beat);
            }
            wasPlaying = t.playing;
        }

        // Grains a second: Density, or what the note length makes it.
        double density() const
        {
            const auto note = noteOf (settings.timing);
            return note > 0.0 ? beatStep * sampleRate / note : settings.density.value;
        }

        // How many grains overlap on average.
        double fill() const { return density() * settings.duration.value; }

        float panSpray() const { return panSprayFor (settings.width, fill()); }

        const GrainEnvelope& grainEnvelope() const { return envelope; }

        // How far the write head moves a sample: 1, or 0 while the history
        // is frozen. Grains are drawn to read inside the history for it.
        void setHeadStep (double step) { headStep = step; }

        // Call once per sample. Returns true when a grain is born on this
        // sample, with its parameters in spec.
        bool next (GrainSpec& spec)
        {
            if (noteOf (settings.timing) > 0.0)
                return advanceBeat() && draw (spec);

            beat += beatStep;
            countdown -= 1.0;
            if (countdown > 0.0)
                return false;

            countdown += interval();
            return draw (spec);
        }

        // In place of next while no grain may be born: keeps the beat.
        void rest()
        {
            if (noteOf (settings.timing) > 0.0)
                advanceBeat();
            else
                beat += beatStep;
        }

        std::uint64_t refused() const { return refusals; }

    private:
        // The number of the last onset before a beat, so that one exactly on
        // it is still to come. The millionth absorbs rounding: at any tempo
        // it is under a tenth of a sample.
        std::int64_t onsetBefore (double at) const
        {
            const auto note = noteOf (settings.timing);
            return note > 0.0 ? static_cast<std::int64_t> (std::ceil (at / note - 1.0e-6)) - 1 : 0;
        }

        // Moves on a sample. True when this one is at, or the first after, a
        // multiple of the note length.
        bool advanceBeat()
        {
            const auto onset = static_cast<std::int64_t> (std::floor (beat / noteOf (settings.timing) + 1.0e-6));
            beat += beatStep;
            if (onset <= lastOnset)
                return false;
            lastOnset = onset;
            return true;
        }

        int lengthOf (const EmitterSettings& s) const
        {
            return std::max (2, static_cast<int> (std::lround (s.duration.value * sampleRate)));
        }

        double interval()
        {
            const auto mean = sampleRate / std::max (settings.density.value, 1.0e-3);
            return settings.timing == Timing::even ? mean : random.exponential (mean);
        }

        bool draw (GrainSpec& spec)
        {
            const auto length = envelopeLength;
            const auto semitones = static_cast<double> (settings.pitch) + static_cast<double> (settings.pitchSpray) * random.bipolar();
            auto rate = std::exp2 (semitones / 12.0);

            // A reversed grain reads at -r: its read moves away from the
            // write head by 1 + r samples a sample (docs/grains.md,
            // "Reverse"). Drawn only when Reverse is on, so that at 0 the
            // grains are the ones they were before it existed.
            if (settings.reverse > 0.0f && random.uniform() < static_cast<double> (settings.reverse))
                rate = -rate;

            const auto travel = static_cast<double> (length) * (headStep - rate);   // change in delay over the life

            // Earliest and latest onset positions that keep the whole read
            // inside, a thousandth of a sample in from each bound so that
            // rounding can't take the last read past it.
            constexpr double margin = 1.0e-3;
            const auto lowest = I::minimumDelay + std::max (0.0, -travel) + margin;
            const auto highest = capacity - std::max (0.0, travel) - margin;

            const auto wanted = (settings.position.value + settings.positionSpray.value * random.bipolar()) * sampleRate;
            const auto pan = static_cast<float> (static_cast<double> (panSpray()) * random.bipolar());

            if (lowest > highest)
            {
                ++refusals;
                return false;
            }

            spec.position = std::clamp (wanted, lowest, highest);
            spec.length = length;
            spec.rate = rate;
            spec.pan = pan;
            spec.envelope = envelope;
            assert (readsInside<I> (spec, capacity, headStep));
            return true;
        }

        EmitterSettings settings;
        double headStep = 1.0;
        Random random;
        double sampleRate = 48000.0;
        double capacity = 0.0;
        double countdown = 0.0;
        double beat = 0.0;          // in quarter notes
        double beatStep = 2.0 / 48000.0;
        std::int64_t lastOnset = 0;
        bool wasPlaying = false;
        GrainEnvelope envelope;     // for the settings' Shape and Duration
        int envelopeLength = 0;
        std::uint64_t refusals = 0;
    };

    // The live grains, at most Capacity of them. When the cloud is full a new
    // grain is dropped and counted: a live grain is never cut off, because
    // that clicks. Finished grains leave by swapping with the last live one,
    // so processing costs only the live grains.
    template <std::size_t Capacity, Interpolator I = interpolation::Cubic>
    class Cloud
    {
    public:
        static constexpr std::size_t capacity = Capacity;

        void reset()
        {
            live = 0;
            drops = 0;
        }

        bool spawn (const GrainSpec& spec)
        {
            if (live == Capacity)
            {
                ++drops;
                return false;
            }

            grains[live++].start (spec);
            return true;
        }

        // The sum of the live grains for this sample. Read, then write: call
        // before writing this sample's input to the history. headStep is 0
        // when no sample will be written: the history is frozen.
        void process (const DelayLine& history, float& left, float& right, double headStep = 1.0)
        {
            process (history, history, left, right, headStep);
        }

        // A stereo history: one line a side, of the same capacity.
        void process (const DelayLine& historyLeft, const DelayLine& historyRight, float& left, float& right, double headStep = 1.0)
        {
            left = 0.0f;
            right = 0.0f;

            for (std::size_t i = 0; i < live;)
            {
                grains[i].template process<I> (historyLeft, historyRight, left, right, headStep);

                if (grains[i].finished())
                    grains[i] = grains[--live];
                else
                    ++i;
            }
        }

        std::size_t liveCount() const { return live; }
        std::uint64_t dropped() const { return drops; }

    private:
        std::array<Grain, Capacity> grains {};
        std::size_t live = 0;
        std::uint64_t drops = 0;
    };
}
