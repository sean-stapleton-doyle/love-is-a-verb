#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Envelopes.h"
#include "Random.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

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
        EnvelopeShape shape = EnvelopeShape::tukey;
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
        void start (const GrainSpec& spec, const EnvelopeTable& table)
        {
            delay = spec.position;
            rate = spec.rate;
            length = spec.length;
            age = 0;
            envelope = &table;

            // The pan of a stereo source (docs/grain-wash.md, "Stereo
            // history"): centred, each side reads its own channel; panned
            // towards a side, that side takes s of the other channel and the
            // other side keeps k of its own, with s = sin (|p| pi/2) and
            // k = cos (|p| pi/2). That keeps the power of uncorrelated sides.
            const auto p = std::clamp (spec.pan, -1.0f, 1.0f);
            const auto half = std::abs (p) * 0.5f * std::numbers::pi_v<float>;
            const auto s = std::sin (half), k = std::max (0.0f, std::cos (half));   // cos rounds below 0 at a hard pan
            if (p <= 0.0f)
                gains = { 1.0f, s, 0.0f, k };
            else
                gains = { k, 0.0f, s, 1.0f };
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
            const auto e = envelope->at (phase);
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
        const EnvelopeTable* envelope = nullptr;
        struct Gains
        {
            float leftFromLeft = 0.0f, leftFromRight = 0.0f;
            float rightFromLeft = 0.0f, rightFromRight = 0.0f;
        } gains;
    };

    enum class Timing { synchronous, asynchronous };

    struct EmitterSettings
    {
        units::Seconds duration { 0.04 };
        units::Hertz density { 50.0 };
        Timing timing = Timing::asynchronous;
        units::Seconds position { 0.05 };
        units::Seconds positionSpray { 0.02 };
        float pitch = 0.0f;       // semitones
        float pitchSpray = 0.0f;  // semitones
        EnvelopeShape shape = EnvelopeShape::tukey;
        float panSpray = 0.5f;    // 0 .. 1
        float reverse = 0.0f;     // the chance, 0 .. 1, that a grain reads backwards
    };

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
            reset();
        }

        void reset (std::uint64_t seed = Random::defaultSeed)
        {
            random.reseed (seed);
            countdown = 0.0;
            refusals = 0;
        }

        void set (const EmitterSettings& s) { settings = s; }

        // How far the write head moves a sample: 1, or 0 while the history
        // is frozen. Grains are drawn to read inside the history for it.
        void setHeadStep (double step) { headStep = step; }

        // Call once per sample. Returns true when a grain is born on this
        // sample, with its parameters in spec.
        bool next (GrainSpec& spec)
        {
            countdown -= 1.0;
            if (countdown > 0.0)
                return false;

            countdown += interval();
            return draw (spec);
        }

        std::uint64_t refused() const { return refusals; }

    private:
        double interval()
        {
            const auto mean = sampleRate / std::max (settings.density.value, 1.0e-3);
            return settings.timing == Timing::synchronous ? mean : random.exponential (mean);
        }

        bool draw (GrainSpec& spec)
        {
            const auto length = std::max (2, static_cast<int> (std::lround (settings.duration.value * sampleRate)));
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
            const auto pan = static_cast<float> (static_cast<double> (settings.panSpray) * random.bipolar());

            if (lowest > highest)
            {
                ++refusals;
                return false;
            }

            spec.position = std::clamp (wanted, lowest, highest);
            spec.length = length;
            spec.rate = rate;
            spec.pan = pan;
            spec.shape = settings.shape;
            assert (readsInside<I> (spec, capacity, headStep));
            return true;
        }

        EmitterSettings settings;
        double headStep = 1.0;
        Random random;
        double sampleRate = 48000.0;
        double capacity = 0.0;
        double countdown = 0.0;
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

        // Builds the envelope tables: not on the audio thread.
        explicit Cloud (const EnvelopeShapes& shapes = {})
        {
            for (std::size_t i = 0; i < envelopeShapeCount; ++i)
                tables[i] = tableFor (static_cast<EnvelopeShape> (i), shapes);
        }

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

            grains[live++].start (spec, tables[static_cast<std::size_t> (spec.shape)]);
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
        std::array<EnvelopeTable, envelopeShapeCount> tables {};
        std::size_t live = 0;
        std::uint64_t drops = 0;
    };
}
