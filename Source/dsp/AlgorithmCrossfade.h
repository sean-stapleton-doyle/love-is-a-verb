#pragma once

#include "Units.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// Switching between algorithms (docs/moorer.md, "Switching").
//
// Every algorithm's processor is prepared up front; this decides which run and how
// loud each is. When the wanted algorithm changes, the new algorithm fades in and the
// old one fades out over the fade time, with equal-power gains
// (sin² + cos² = 1); then the old one stops. An algorithm that fades in from
// silence must be reset first: begin() says which.
//
// The early reflections of the Moorer and FDN algorithms are the same signal in
// both, so across a fade between them they add as one: they fade linearly
// (the gains sum to 1), and the late tails, which are unrelated, fade with
// equal power (docs/fdn.md, "Switching").

namespace liv::dsp
{
    // One sample of an algorithm's wet output, in the parts the fade treats apart.
    struct WetParts
    {
        float early = 0.0f;   // the same on both channels
        float left = 0.0f, right = 0.0f;
    };

    struct FadeGains
    {
        float active = 1.0f, old = 0.0f;               // equal power: active² + old² = 1
        float activeLinear = 1.0f, oldLinear = 0.0f;   // linear: they sum to 1
    };

    // The faded output: early parts linearly, late parts with equal power.
    inline void mixFade (const WetParts& active, const WetParts& old, const FadeGains& g, float& outLeft, float& outRight)
    {
        const auto early = g.activeLinear * active.early + g.oldLinear * old.early;
        outLeft = early + g.active * active.left + g.old * old.left;
        outRight = early + g.active * active.right + g.old * old.right;
    }

    class AlgorithmCrossfade
    {
    public:
        static constexpr int none = -1;

        void prepare (double sampleRate, units::Seconds fade = units::Seconds { 0.05 })
        {
            fadeSamples = std::max (1, static_cast<int> (std::lround (fade.value * sampleRate)));
            done = fadeSamples;
        }

        // Makes `algorithm` the only one running, at once: after prepare and bypass.
        void jumpTo (int algorithm)
        {
            current = algorithm;
            previous = none;
            done = fadeSamples;
        }

        // Call once per block, before the samples, with the algorithm the
        // parameter asks for. Returns the algorithm to reset before it runs, or
        // `none`.
        //
        // - The same algorithm as now: nothing changes.
        // - The algorithm that is fading out: the fade turns round from where it
        //   is. That algorithm is still running, so it isn't reset.
        // - Another algorithm, while a fade runs: it waits for the fade to end,
        //   and a later block asks again.
        int begin (int wanted)
        {
            if (wanted == current)
                return none;

            if (isFading())
            {
                if (wanted != previous)
                    return none;
                previous = current;
                current = wanted;
                done = fadeSamples - done;
                return none;
            }

            previous = current;
            current = wanted;
            done = 0;
            return wanted;
        }

        int active() const { return current; }

        // The algorithm fading out, or `none`.
        int fadingOut() const { return isFading() ? previous : none; }
        bool isFading() const { return previous != none && done < fadeSamples; }

        // One sample's gains, then a step along the fade. Once the fade ends
        // the old algorithm's gains are 0 and fadingOut() is `none`.
        FadeGains nextGains()
        {
            if (! isFading())
                return {};

            const auto t = static_cast<double> (done) / fadeSamples;
            const auto angle = 0.5 * std::numbers::pi * t;
            const FadeGains g { static_cast<float> (std::sin (angle)), static_cast<float> (std::cos (angle)),
                                static_cast<float> (t), static_cast<float> (1.0 - t) };
            if (++done >= fadeSamples)
                previous = none;
            return g;
        }

        // The equal-power gains alone.
        void next (float& gainActive, float& gainOld)
        {
            const auto g = nextGains();
            gainActive = g.active;
            gainOld = g.old;
        }

        int lengthInSamples() const { return fadeSamples; }

    private:
        int current = 0, previous = none;
        int fadeSamples = 2400, done = 2400;   // samples of the fade so far
    };
}
