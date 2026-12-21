#pragma once

#include "DelayLine.h"
#include "Filters.h"
#include "Random.h"
#include "TapeDescription.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

// The tape's moving parts (docs/tape-echo.md, "The transport"): the motor,
// wow and flutter, and the tape itself with its heads.

namespace liv::dsp
{
    //==========================================================================
    // Transport: the tape speed (docs/tape-echo.md, "Motor", "Wow and flutter")
    //==========================================================================

    // The tape speed, one sample at a time: v = v̄ (1 + ε). The mean speed v̄
    // follows the target through a one-pole lag, quicker up than down; ε is
    // the capstan and the pinch roller, each a sinusoid whose phase follows
    // the mean speed (f = v̄ / 2πr) with harmonics 2 and 3 at -6 and -12 dB,
    // plus a drift: white noise through a 1 Hz lowpass.
    //
    // The phases and the noise come from the seed, so reset() replays the
    // same wobble and two instances with different seeds wobble apart.
    class TapeTransport
    {
    public:
        explicit TapeTransport (std::uint64_t instanceSeed = Random::defaultSeed) : seed (instanceSeed), random (instanceSeed) {}

        void prepare (double rate, const TapeEchoDescription& d)
        {
            sampleRate = rate;
            up = 1.0 - std::exp (-1.0 / (rate * d.motorUp.value));
            down = 1.0 - std::exp (-1.0 / (rate * d.motorDown.value));
            parts[0].radius = d.capstanRadius;
            parts[1].radius = d.pinchRollerRadius;
            largestFlutter = d.largestFlutter;
            largestDrift = d.largestDrift;

            drift.set (biquad::lowpass (d.driftCutoff, rate));
            // White noise of variance 1/3 (uniform in [-1, 1)) through a
            // second-order Butterworth lowpass at fc comes out with variance
            // (1/3) · 2 · ENBW / fs, where its equivalent noise bandwidth is
            // fc · (π/4) / sin (π/4). This scales the drift to unit variance.
            const auto enbw = d.driftCutoff.value * (std::numbers::pi / 4.0) / std::sin (std::numbers::pi / 4.0);
            driftScale = 1.0 / std::sqrt ((1.0 / 3.0) * 2.0 * enbw / rate);
            reset (target);
        }

        // Starts again at `speed`, with no lag, and replays the same wobble.
        void reset (double speed)
        {
            random.reseed (seed);
            target = speed;
            meanSpeed = speed;
            drift.reset();
            for (auto& p : parts)
            {
                p.phase = 2.0 * std::numbers::pi * random.uniform();
                for (auto& o : p.offsets)
                    o = 2.0 * std::numbers::pi * random.uniform();
            }
            epsilon = 0.0;
        }

        void setTarget (double speed) { target = speed; }

        // Takes effect at the next reset.
        void setSeed (std::uint64_t instanceSeed) { seed = instanceSeed; }

        // 0..1: Wow and flutter, scaling every disturbance.
        void setWowFlutter (double amount) { wowFlutter = amount; }

        // The tape speed for this sample, in m/s.
        double next()
        {
            meanSpeed += (target > meanSpeed ? up : down) * (target - meanSpeed);

            auto periodic = 0.0;
            for (auto& p : parts)
            {
                periodic += std::sin (p.phase + p.offsets[0])
                          + 0.5 * std::sin (2.0 * p.phase + p.offsets[1])
                          + 0.25 * std::sin (3.0 * p.phase + p.offsets[2]);
                p.phase += meanSpeed / (p.radius * sampleRate);
                if (p.phase > 2.0 * std::numbers::pi)
                    p.phase -= 2.0 * std::numbers::pi;
            }

            const auto wander = driftScale * drift.process (random.bipolar());
            epsilon = wowFlutter * (largestFlutter * (capstanOn ? periodic : 0.0) + largestDrift * (driftOn ? wander : 0.0));
            return meanSpeed * (1.0 + epsilon);
        }

        double mean() const { return meanSpeed; }
        double targetSpeed() const { return target; }

        // ε for the last sample: the fraction the speed differs from the mean.
        double flutter() const { return epsilon; }

        // For tests: take the sinusoids or the drift out.
        void enableParts (bool sinusoids, bool wander)
        {
            capstanOn = sinusoids;
            driftOn = wander;
        }

        // The frequency of a part's fundamental at the mean speed: 0 is the
        // capstan, 1 the pinch roller.
        double partFrequency (std::size_t part) const
        {
            return meanSpeed / (2.0 * std::numbers::pi * parts[part].radius);
        }

    private:
        struct Part
        {
            double radius = 0.002;
            double phase = 0.0;
            std::array<double, 3> offsets {};
        };

        std::uint64_t seed;
        Random random;
        double sampleRate = 48000.0;
        double up = 0.0, down = 0.0;
        double target = 0.25, meanSpeed = 0.25;
        std::array<Part, 2> parts;
        Biquad drift;
        double driftScale = 1.0;
        double largestFlutter = 0.0, largestDrift = 0.0, wowFlutter = 0.0;
        double epsilon = 0.0;
        bool capstanOn = true, driftOn = true;
    };

    //==========================================================================
    // The tape and its heads (docs/tape-echo.md, "Tape position and heads")
    //==========================================================================

    // Two buffers written each sample: the recorded signal and the tape's
    // position X (double: it grows without end, so 1000 m is taken off
    // whenever it passes that). Each head keeps a fractional read index into
    // them, the sample whose tape is now at the head: the one with
    // X[now] - X[index] = the head's distance. Each sample the index moves on
    // by the speed now over the speed when it was recorded, then one Newton
    // step corrects what is left, clamped to half a sample.
    //
    // So a head's delay is its distance over the speed, and after a change
    // of speed its pitch is the speed now over the speed when the tape was
    // recorded (docs/Space_Echo_Design_Research.md, "Governing relation"):
    // neither needs code of its own.
    //
    // `latency` is how many samples late the signal reaches record(): the
    // tape curve's resamplers. Each head reads that much sooner, so its
    // delay from the input stays its distance over the speed.
    class TapeDelay
    {
    public:
        // Allocates. Call from prepare, never from the audio thread.
        void prepare (double rate, const TapeEchoDescription& d, double latencySamples = 0.0)
        {
            sampleRate = rate;
            latency = latencySamples;
            const auto needed = static_cast<std::size_t> (std::ceil (d.tapeLength.value * rate)) + 8;
            std::size_t size = 1;
            while (size < needed)
                size <<= 1;
            signal.assign (size, 0.0f);
            position.assign (size, 0.0);
            mask = size - 1;
            for (std::size_t k = 0; k < tapeHeadCount; ++k)
                distances[k] = headDistance (d, k);
            reset (0.25);
        }

        // Empties the tape, as if it had run at `speed` for ever.
        void reset (double speed)
        {
            std::fill (signal.begin(), signal.end(), 0.0f);
            newest = static_cast<std::int64_t> (signal.size());
            const auto step = speed / sampleRate;
            for (std::size_t i = 0; i < position.size(); ++i)
            {
                const auto index = newest - static_cast<std::int64_t> (i);
                position[static_cast<std::size_t> (index) & mask] = -static_cast<double> (i) * step;
            }
            for (std::size_t k = 0; k < tapeHeadCount; ++k)
                heads[k] = static_cast<double> (newest) - distances[k] / step;
        }

        // Writes one sample at the record head, the tape having moved on at
        // `speed`, then moves every head.
        void record (float x, double speed)
        {
            auto here = position[static_cast<std::size_t> (newest) & mask] + speed / sampleRate;
            ++newest;
            if (here > 1000.0)
            {
                for (auto& p : position)
                    p -= 1000.0;
                here -= 1000.0;
            }
            signal[static_cast<std::size_t> (newest) & mask] = x;
            position[static_cast<std::size_t> (newest) & mask] = here;

            for (std::size_t k = 0; k < tapeHeadCount; ++k)
            {
                auto r = heads[k] + speed / speedAt (heads[k]);
                const auto error = here - positionAt (r) - distances[k];
                r += std::clamp (error * sampleRate / speedAt (r), -0.5, 0.5);
                heads[k] = std::clamp (r, static_cast<double> (newest) - static_cast<double> (mask) + 4.0,
                                          static_cast<double> (newest) - 2.0 - latency);
            }
        }

        // What head k plays now.
        float play (std::size_t head) const
        {
            const auto delay = static_cast<double> (newest) + 1.0 - (heads[head] + latency);
            return interpolation::Cubic::read (signal, static_cast<std::size_t> (newest + 1) & mask, delay);
        }

        // Head k's delay now, in seconds, from the record head (latency not
        // counted).
        double delay (std::size_t head) const { return (static_cast<double> (newest) - heads[head]) / sampleRate; }

    private:
        double positionAt (double index) const
        {
            const auto whole = std::floor (index);
            const auto t = index - whole;
            const auto i = static_cast<std::size_t> (static_cast<std::int64_t> (whole)) & mask;
            return position[i] + t * (position[(i + 1) & mask] - position[i]);
        }

        // The speed the tape had when sample `index` was recorded.
        double speedAt (double index) const
        {
            const auto i = static_cast<std::size_t> (static_cast<std::int64_t> (std::floor (index))) & mask;
            const auto v = (position[(i + 1) & mask] - position[i]) * sampleRate;
            return std::max (v, 1.0e-3);
        }

        double sampleRate = 48000.0, latency = 0.0;
        std::vector<float> signal;
        std::vector<double> position;
        std::size_t mask = 0;
        std::int64_t newest = 0;
        std::array<double, tapeHeadCount> distances {};
        std::array<double, tapeHeadCount> heads {};
    };
}
