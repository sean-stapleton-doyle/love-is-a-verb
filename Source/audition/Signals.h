#pragma once

#include "Source.h"
#include "../dsp/Random.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>
#include <vector>

// The built-in test signals (docs/audition.md, "Signals"). Each is made at the
// rate asked for, peaks at -6 dBFS and, apart from the one-sample click,
// starts and ends at zero. The noise uses fixed seeds, so a signal is the
// same on every call. No JUCE.

namespace liv::audition
{
    enum class Signal
    {
        click,
        noiseBurst,
        drums,
        pluck,
        electricPiano,
    };

    inline constexpr std::array<Signal, 5> allSignals { Signal::click, Signal::noiseBurst, Signal::drums, Signal::pluck, Signal::electricPiano };

    // -6 dBFS.
    inline const float signalPeak = static_cast<float> (std::pow (10.0, -6.0 / 20.0));

    constexpr std::string_view nameOf (Signal s)
    {
        switch (s)
        {
            case Signal::click:      return "Click";
            case Signal::noiseBurst: return "Noise burst";
            case Signal::drums:      return "Drums";
            case Signal::pluck:      return "Pluck";
            case Signal::electricPiano: return "Electric piano";
        }
        return {};
    }

    // Seconds, except the click, which is one sample at any rate.
    constexpr double lengthOf (Signal s)
    {
        switch (s)
        {
            case Signal::click:      return 0.0;
            case Signal::noiseBurst: return 0.05;
            case Signal::drums:      return 2.4;   // one bar of 4/4 at 100 BPM
            case Signal::pluck:      return 2.4;
            case Signal::electricPiano: return 4.0;
        }
        return 0.0;
    }

    namespace detail
    {
        inline constexpr double twoPi = 2.0 * std::numbers::pi;

        inline std::size_t samplesFor (double seconds, double rate)
        {
            return static_cast<std::size_t> (std::lround (seconds * rate));
        }

        // Raised-cosine fades at both ends, so the first and last samples are 0.
        inline void fadeEnds (std::vector<float>& x, double rate, double fadeIn, double fadeOut)
        {
            if (x.empty())
                return;

            const auto in = std::max<std::size_t> (1, samplesFor (fadeIn, rate));
            const auto out = std::max<std::size_t> (1, samplesFor (fadeOut, rate));

            for (std::size_t i = 0; i < std::min (in, x.size()); ++i)
                x[i] *= static_cast<float> (0.5 - 0.5 * std::cos (std::numbers::pi * static_cast<double> (i) / static_cast<double> (in)));

            for (std::size_t i = 0; i < std::min (out, x.size()); ++i)
                x[x.size() - 1 - i] *= static_cast<float> (0.5 - 0.5 * std::cos (std::numbers::pi * static_cast<double> (i) / static_cast<double> (out)));
        }

        inline void normalise (std::vector<float>& x)
        {
            float peak = 0.0f;
            for (const auto v : x)
                peak = std::max (peak, std::abs (v));

            if (peak > 0.0f)
                for (auto& v : x)
                    v *= signalPeak / peak;
        }

        // Exponential decay reaching -60 dB after `t60` seconds.
        inline double decay (double t, double t60) { return std::exp (-6.907755278982137 * t / t60); }

        inline std::vector<float> noiseBurst (double rate)
        {
            std::vector<float> x (samplesFor (lengthOf (Signal::noiseBurst), rate));
            dsp::Random random (0x6E6F697365ull);

            constexpr double attack = 0.002;
            for (std::size_t i = 0; i < x.size(); ++i)
            {
                const auto t = static_cast<double> (i) / rate;
                const auto envelope = t < attack ? t / attack : decay (t - attack, 0.03);
                x[i] = static_cast<float> (random.bipolar() * envelope);
            }

            fadeEnds (x, rate, 0.0, 0.005);
            return x;
        }

        inline void addKick (std::vector<float>& x, std::size_t start, double rate)
        {
            double phase = 0.0;
            const auto n = samplesFor (0.4, rate);
            for (std::size_t i = 0; i < n && start + i < x.size(); ++i)
            {
                const auto t = static_cast<double> (i) / rate;
                const auto frequency = 50.0 + 100.0 * std::exp (-t / 0.03);  // 150 Hz falling to 50 Hz
                phase += twoPi * frequency / rate;
                x[start + i] += static_cast<float> (std::sin (phase) * decay (t, 0.35));
            }
        }

        inline void addSnare (std::vector<float>& x, std::size_t start, double rate, dsp::Random& random)
        {
            const auto n = samplesFor (0.3, rate);
            double previous = 0.0;
            for (std::size_t i = 0; i < n && start + i < x.size(); ++i)
            {
                const auto t = static_cast<double> (i) / rate;
                const auto white = random.bipolar();
                const auto bright = white - previous;   // first difference: a gentle high-pass
                previous = white;
                const auto tone = std::sin (twoPi * 180.0 * t) * decay (t, 0.1);
                x[start + i] += static_cast<float> (0.5 * bright * decay (t, 0.18) + 0.4 * tone);
            }
        }

        inline void addHat (std::vector<float>& x, std::size_t start, double rate, dsp::Random& random)
        {
            const auto n = samplesFor (0.08, rate);
            double previous = 0.0;
            for (std::size_t i = 0; i < n && start + i < x.size(); ++i)
            {
                const auto t = static_cast<double> (i) / rate;
                const auto white = random.bipolar();
                const auto bright = white - previous;
                previous = white;
                x[start + i] += static_cast<float> (0.15 * bright * decay (t, 0.05));
            }
        }

        inline std::vector<float> drums (double rate)
        {
            std::vector<float> x (samplesFor (lengthOf (Signal::drums), rate));
            dsp::Random random (0x6472756D73ull);

            constexpr double beat = 0.6;   // 100 BPM
            for (int eighth = 0; eighth < 8; ++eighth)
            {
                const auto at = samplesFor (eighth * beat / 2.0, rate);
                if (eighth == 0 || eighth == 4)
                    addKick (x, at, rate);
                if (eighth == 2 || eighth == 6)
                    addSnare (x, at, rate, random);
                addHat (x, at, rate, random);
            }

            fadeEnds (x, rate, 0.0, 0.02);
            return x;
        }

        // Karplus-Strong: a delay of one period, filled with noise, fed back
        // through a two-point average.
        inline void addPluck (std::vector<float>& x, std::size_t start, double frequency, double rate, dsp::Random& random)
        {
            const auto period = std::max<std::size_t> (2, static_cast<std::size_t> (std::lround (rate / frequency)));
            std::vector<double> line (period);
            for (auto& v : line)
                v = random.bipolar();

            // Loss per pass, so each note falls 60 dB in about 2 s whatever its pitch.
            const auto loss = std::pow (10.0, -3.0 * static_cast<double> (period) / (2.0 * rate));

            std::size_t index = 0;
            for (std::size_t i = start; i < x.size(); ++i)
            {
                const auto next = (index + 1) % period;
                const auto out = line[index];
                line[index] = loss * 0.5 * (line[index] + line[next]);
                index = next;
                x[i] += static_cast<float> (out);
            }
        }

        inline std::vector<float> pluck (double rate)
        {
            std::vector<float> x (samplesFor (lengthOf (Signal::pluck), rate));
            dsp::Random random (0x706C75636Bull);

            // A2, E3, A3, C#4: an A major arpeggio, one note per beat at 100 BPM.
            constexpr std::array frequencies { 110.0, 164.81, 220.0, 277.18 };
            for (std::size_t note = 0; note < frequencies.size(); ++note)
                addPluck (x, samplesFor (static_cast<double> (note) * 0.6, rate), frequencies[note], rate, random);

            fadeEnds (x, rate, 0.001, 0.02);
            return x;
        }

        // One note of a tine piano. The tine is a sine bent by itself, as its
        // pickup bends it: bright when struck, nearly plain as it rings. The
        // strike adds a short, high "ting" that is out of tune with the note.
        inline void addTine (std::vector<float>& x, std::size_t start, double frequency, double rate)
        {
            const auto high = std::min (1.0, 220.0 / frequency);   // higher notes are plainer and die sooner
            for (std::size_t i = start; i < x.size(); ++i)
            {
                const auto t = static_cast<double> (i - start) / rate;
                const auto angle = twoPi * frequency * t;
                const auto bend = high * (0.25 + 0.9 * decay (t, 1.8));
                const auto tine = std::sin (angle + bend * std::sin (angle)) * decay (t, 5.0 + 4.0 * high);
                const auto ting = 0.12 * std::sin (6.27 * angle) * decay (t, 0.35);
                x[i] += static_cast<float> ((tine + ting) * std::min (1.0, t / 0.003));
            }
        }

        inline std::vector<float> electricPiano (double rate)
        {
            std::vector<float> x (samplesFor (lengthOf (Signal::electricPiano), rate));

            // C3, G3, B3, D4, E4: a C major ninth, rolled a little, held for
            // 3.4 s and let go.
            constexpr std::array frequencies { 130.81, 196.0, 246.94, 293.66, 329.63 };
            for (std::size_t note = 0; note < frequencies.size(); ++note)
                addTine (x, samplesFor (static_cast<double> (note) * 0.014, rate), frequencies[note], rate);

            fadeEnds (x, rate, 0.001, 0.6);
            return x;
        }
    }

    // The signal at the given rate, ready for the player.
    inline Source makeSignal (Signal s, double rate)
    {
        std::vector<float> x;

        switch (s)
        {
            case Signal::click:      x = { 1.0f }; break;
            case Signal::noiseBurst: x = detail::noiseBurst (rate); break;
            case Signal::drums:      x = detail::drums (rate); break;
            case Signal::pluck:      x = detail::pluck (rate); break;
            case Signal::electricPiano: x = detail::electricPiano (rate); break;
        }

        detail::normalise (x);
        return Source::mono (std::string { nameOf (s) }, rate, std::move (x));
    }
}
