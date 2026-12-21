#pragma once

#include "Units.h"

#include <algorithm>
#include <cmath>
#include <numbers>

// Switching between modes (docs/moorer.md, "Switching").
//
// Every mode's processor is prepared up front; this decides which run and how
// loud each is. When the wanted mode changes, the new mode fades in and the
// old one fades out over the fade time, with equal-power gains
// (sin² + cos² = 1); then the old one stops. A mode that fades in from
// silence must be reset first: begin() says which.

namespace liv::dsp
{
    class ModeCrossfade
    {
    public:
        static constexpr int none = -1;

        void prepare (double sampleRate, units::Seconds fade = units::Seconds { 0.05 })
        {
            fadeSamples = std::max (1, static_cast<int> (std::lround (fade.value * sampleRate)));
            done = fadeSamples;
        }

        // Makes `mode` the only one running, at once: after prepare and bypass.
        void jumpTo (int mode)
        {
            current = mode;
            previous = none;
            done = fadeSamples;
        }

        // Call once per block, before the samples, with the mode the
        // parameter asks for. Returns the mode to reset before it runs, or
        // `none`.
        //
        // - The same mode as now: nothing changes.
        // - The mode that is fading out: the fade turns round from where it
        //   is. That mode is still running, so it isn't reset.
        // - Another mode, while a fade runs: it waits for the fade to end,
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

        // The mode fading out, or `none`.
        int fadingOut() const { return isFading() ? previous : none; }
        bool isFading() const { return previous != none && done < fadeSamples; }

        // One sample's gains, then a step along the fade. Once the fade ends
        // the old mode's gain is 0 and fadingOut() is `none`.
        void next (float& gainActive, float& gainOld)
        {
            if (! isFading())
            {
                gainActive = 1.0f;
                gainOld = 0.0f;
                return;
            }

            const auto angle = 0.5 * std::numbers::pi * static_cast<double> (done) / fadeSamples;
            gainActive = static_cast<float> (std::sin (angle));
            gainOld = static_cast<float> (std::cos (angle));
            if (++done >= fadeSamples)
                previous = none;
        }

        int lengthInSamples() const { return fadeSamples; }

    private:
        int current = 0, previous = none;
        int fadeSamples = 2400, done = 2400;   // samples of the fade so far
    };
}
