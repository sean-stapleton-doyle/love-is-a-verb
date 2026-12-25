#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Filters.h"
#include "AlgorithmCrossfade.h"
#include "Random.h"
#include "Saturation.h"
#include "Spring.h"
#include "Tape.h"
#include "TapeDescription.h"
#include "Transport.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

// The tape echo (docs/tape-echo.md): a three-head tape loop whose speed sets
// every delay, with the tape curve and the playback loss inside the feedback
// loop, and two springs beside it.
//
//   u = Preamp (Predelay (in))
//   tape ← TapeCurve (RecordBandPass (u + feedback + noise))
//   t = SoftLimit (Tone (PlaybackLoss (Σ heads chosen)))
//   feedback = β t / heads, β = 1.5 × Intensity
//   out L, R = Echo × t + Spring × Spring L, R (u)

namespace liv::dsp
{
    //==========================================================================
    // Settings: what the adapter sets from the parameters, once per block.
    //==========================================================================

    // Which heads each choice of the Heads parameter plays, in its order:
    // 1, 2, 3, 1+2, 2+3, 1+3, 1+2+3.
    inline constexpr std::array<std::array<bool, tapeHeadCount>, 7> headChoices {{
        {{ true, false, false }}, {{ false, true, false }}, {{ false, false, true }},
        {{ true, true, false }}, {{ false, true, true }}, {{ true, false, true }},
        {{ true, true, true }},
    }};

    struct TapeEchoSettings
    {
        units::Seconds predelay { 0.0 };
        int heads = 0;                // an index into headChoices
        double repeatRate = 0.5;      // 0 slowest .. 1 fastest
        float intensity = 0.3f;
        float echoLevel = 0.5f;
        float springLevel = 0.3f;
        double bassDb = 0.0, trebleDb = 0.0;
        double inputDb = 0.0, tapeDriveDb = 0.0;
        double wowFlutter = 0.3;
    };

    // The motor's target speed: v_min (v_max / v_min)^p.
    inline double targetSpeed (const TapeEchoDescription& d, double repeatRate)
    {
        return d.slowestSpeed * std::pow (d.fastestSpeed / d.slowestSpeed, std::clamp (repeatRate, 0.0, 1.0));
    }

    // The last of the heads a choice plays, which is heard as the end of the
    // pattern.
    inline std::size_t lastHead (int heads)
    {
        const auto& chosen = headChoices[static_cast<std::size_t> (std::clamp (heads, 0, 6))];
        std::size_t last = 0;
        for (std::size_t k = 0; k < tapeHeadCount; ++k)
            if (chosen[k])
                last = k;
        return last;
    }

    // The shortest and longest delay the tape's speeds give a head.
    inline TimeLimits headLimits (const TapeEchoDescription& d, std::size_t head)
    {
        return { { headDistance (d, head) / d.fastestSpeed }, { headDistance (d, head) / d.slowestSpeed } };
    }

    // The Repeat rate at which a head plays this far behind: targetSpeed,
    // turned round (docs/buffer-and-sync.md, "Tape echo").
    inline double repeatRateFor (const TapeEchoDescription& d, std::size_t head, units::Seconds delay)
    {
        return std::log (headDistance (d, head) / delay.value / d.slowestSpeed) / std::log (d.fastestSpeed / d.slowestSpeed);
    }

    inline double fromDb (double db) { return std::pow (10.0, db / 20.0); }

    // How much a repeat keeps each pass: β times the larger shelf's gain,
    // at least 1 (docs/tape-echo.md, "Tail length"). At 1 or more the loop
    // sustains itself.
    inline double gainPerPass (const TapeEchoDescription& d, const TapeEchoSettings& s)
    {
        const auto tone = std::max ({ 1.0, fromDb (s.bassDb), fromDb (s.trebleDb) });
        return static_cast<double> (d.largestLoopGain * s.intensity) * tone;
    }

    // How long the tail lasts after the input stops: the longest chosen
    // head's repeats falling 60 dB, plus the springs' decay; infinite when
    // the loop sustains itself. Predelay isn't counted: the adapter adds it,
    // as for every algorithm.
    inline units::Seconds tapeEchoTail (const TapeEchoDescription& d, const TapeEchoSettings& s)
    {
        auto springs = 0.0;
        for (const auto& spring : d.springs)
            springs = std::max (springs, spring.decay.value);

        const auto gain = gainPerPass (d, s);
        if (gain >= 1.0)
            return units::Seconds { std::numeric_limits<double>::infinity() };

        const auto longest = headDistance (d, lastHead (s.heads)) / targetSpeed (d, s.repeatRate);

        const auto passes = gain > 1.0e-6 ? 3.0 / -std::log10 (gain) : 1.0;
        return units::Seconds { longest * std::max (1.0, passes) + springs };
    }

    //==========================================================================
    // The algorithm
    //==========================================================================

    class TapeEcho
    {
    public:
        explicit TapeEcho (const TapeEchoDescription& description, std::uint64_t seed = Random::defaultSeed)
            : d (description), transport (seed), noise (seed ^ 0x5DEECE66Dull), noiseSeed (seed ^ 0x5DEECE66Dull),
              springs { Spring (seed + 1), Spring (seed + 2) } {}

        // The flutter, the noise and the springs' wander all come from this
        // seed. Takes effect at the next reset (prepare resets).
        void setSeed (std::uint64_t seed)
        {
            transport.setSeed (seed);
            noiseSeed = seed ^ 0x5DEECE66Dull;
            springs[0].setSeed (seed + 1);
            springs[1].setSeed (seed + 2);
        }

        // Allocates. Call from prepare, never from the audio thread.
        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            transport.prepare (sampleRate, d);
            tape.prepare (sampleRate, d, TapeCurve::latency);
            predelayLine.prepare (units::Samples { 0.5 * sampleRate + 4.0 });
            recordLow.set (biquad::highpass (d.recordLow, sampleRate));
            recordHigh.set (biquad::lowpass (d.recordHigh, sampleRate));
            headFade = static_cast<float> (1.0 / (0.01 * sampleRate));
            limiter.prepare (sampleRate, d.limitRelease.value);
            limiter.setShape (d.limitKnee, d.limitCeiling);
            for (std::size_t i = 0; i < springs.size(); ++i)
                springs[i].prepare (sampleRate, d.springs[i]);
            set (settings);
            reset();
        }

        // Empties the tape and every filter, and starts the motor at its
        // target speed.
        void reset()
        {
            const auto speed = targetSpeed (d, settings.repeatRate);
            transport.reset (speed);
            tape.reset (speed);
            predelayLine.reset();
            preamp.reset();
            curve.reset();
            recordLow.reset();
            recordHigh.reset();
            loss.reset();
            bass.reset();
            treble.reset();
            limiter.reset();
            noise.reseed (noiseSeed);
            for (auto& spring : springs)
                spring.reset();
            feedback = 0.0f;
            for (std::size_t k = 0; k < tapeHeadCount; ++k)
                headGains[k] = headTargets[k];
            countdown = 0;
        }

        void set (const TapeEchoSettings& s)
        {
            settings = s;
            transport.setTarget (targetSpeed (d, s.repeatRate));
            transport.setWowFlutter (s.wowFlutter);
            preamp.setGain (fromDb (s.inputDb));
            curve.setCurve (d.curveGain, fromDb (s.tapeDriveDb));
            bass.set (biquad::lowShelf (d.bassCorner, fromDb (s.bassDb), sampleRate));
            treble.set (biquad::highShelf (d.trebleCorner, fromDb (s.trebleDb), sampleRate));
            beta = d.largestLoopGain * s.intensity;
            predelaySamples = std::max (0.0, s.predelay.value * sampleRate);

            const auto& chosen = headChoices[static_cast<std::size_t> (std::clamp (s.heads, 0, 6))];
            for (std::size_t k = 0; k < tapeHeadCount; ++k)
                headTargets[k] = chosen[k] ? 1.0f : 0.0f;
        }

        // One sample of the mono input; the echo is the same on both sides,
        // the springs one each.
        WetParts processParts (float in)
        {
            // The playback loss follows the mean speed, every 32 samples.
            if (countdown-- <= 0)
            {
                // Kept below Nyquist, for low host rates.
                loss.set (biquad::lowpass (units::Hertz { std::min (d.lossPerSpeed * transport.mean(), 0.45 * sampleRate) }, sampleRate));
                countdown = 31;
            }

            predelayLine.write (in);
            const auto dry = predelaySamples >= 1.0 ? predelayLine.read<interpolation::Linear> (std::max (1.0, predelaySamples)) : in;
            const auto u = preamp.process (dry);

            // Record: the input, the last sample's feedback and a little
            // noise, so that the loop can start from silence.
            const auto hiss = static_cast<float> (1.0e-4 * noise.bipolar());
            const auto banded = recordHigh.process (recordLow.process (static_cast<double> (u + feedback + hiss)));
            tape.record (curve.process (static_cast<float> (banded)), transport.next());

            // Play: each head's gain fades towards its target over 10 ms.
            auto sum = 0.0f, heads = 0.0f;
            for (std::size_t k = 0; k < tapeHeadCount; ++k)
            {
                headGains[k] += std::clamp (headTargets[k] - headGains[k], -headFade, headFade);
                if (headGains[k] > 0.0f)
                    sum += headGains[k] * tape.play (k);
                heads += headGains[k];
            }

            // The soft limit sits inside the loop: above the threshold it lowers
            // the loop's gain until the sustained tone settles under the
            // ceiling, and it holds the first repeats of a loud input there too.
            const auto t = limiter.process (static_cast<float> (treble.process (bass.process (loss.process (static_cast<double> (sum))))));
            feedback = beta * t / std::max (1.0f, heads);

            // The springs hear the preamp, not the tape. With Spring at 0
            // they still run, so that turning it up brings in a tail
            // already going.
            const auto springLeft = springs[0].process (u);
            const auto springRight = springs[1].process (u);

            WetParts p;
            p.left = settings.echoLevel * t + settings.springLevel * springLeft;
            p.right = settings.echoLevel * t + settings.springLevel * springRight;
            return p;
        }

        // For tests and the page: the echo before Echo's level, the tape.
        float lastFeedback() const { return feedback; }
        const TapeDelay& tapeHeads() const { return tape; }
        const TapeTransport& motor() const { return transport; }
        void enableFlutterParts (bool sinusoids, bool drift) { transport.enableParts (sinusoids, drift); }

    private:
        const TapeEchoDescription& d;
        double sampleRate = 48000.0;
        TapeEchoSettings settings;

        TapeTransport transport;
        TapeDelay tape;
        DelayLine predelayLine;
        double predelaySamples = 0.0;
        Preamp preamp;
        TapeCurve curve;
        Biquad recordLow, recordHigh, loss, bass, treble;
        SoftLimiter limiter;
        Random noise;
        std::uint64_t noiseSeed;

        std::array<Spring, 2> springs;
        std::array<float, tapeHeadCount> headGains {}, headTargets {};
        float headFade = 0.002f;
        float beta = 0.45f;
        float feedback = 0.0f;
        int countdown = 0;
    };
}
