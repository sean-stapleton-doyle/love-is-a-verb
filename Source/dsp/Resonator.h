#pragma once

#include "Concepts.h"
#include "AlgorithmCrossfade.h"
#include "Saturation.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

// The resonator algorithm (docs/clouds-rings-beads.md, "Resonator algorithm"): a bank
// of band-pass filters, one a partial, struck by the input. After the modal
// resonator of Mutable Instruments Rings (Copyright 2015 Emilie Gillet, MIT
// licence; rings/dsp/resonator.cc). The spacing of the partials and their
// weights are its; decay, level and stereo are our own.

namespace liv::dsp
{
    inline constexpr std::size_t resonatorPartials = 64;

    struct ResonatorDescription
    {
        units::Seconds longestPredelay;
        double highestPartial;        // as a share of the sample rate; above it a partial is off
        double darkest;               // each partial's decay against the one before, at Brightness 0
        double pinkLevel;             // the level pink noise of level 1 comes out at
        double largestGain;           // before the filters
        float limitKnee, limitCeiling;
        units::Seconds limitRelease;
    };

    constexpr bool isValid (const ResonatorDescription& d)
    {
        return d.longestPredelay.value > 0.0
            && d.highestPartial > 0.1 && d.highestPartial < 0.5
            && d.darkest > 0.0 && d.darkest < 1.0
            && d.pinkLevel > 0.0 && d.pinkLevel <= 1.0
            && d.largestGain >= 1.0
            && d.limitKnee > 0.0f && d.limitKnee < d.limitCeiling
            && d.limitRelease.value > 0.0;
    }

    struct ResonatorSettings
    {
        units::Seconds predelay { 0.0 };
        units::Seconds decayTime { 2.0 };   // of the fundamental
        float pitch = 48.0f;                // a MIDI note number; 60 is middle C, C4 here
        float structure = 0.28f;            // squeezed .. harmonic .. stretched
        float brightness = 0.5f;
        float position = 0.3f;
        float width = 1.0f;
    };

    // How much each gap between partials grows by, for Structure 0 to 1: the
    // curve of rings/resources/lookup_tables.py.
    inline double stiffnessFor (double structure)
    {
        const auto g = std::clamp (structure, 0.0, 1.0);
        if (g < 0.25)
            return -(0.25 - g) * 0.25;
        if (g < 0.3)
            return 0.0;
        if (g < 0.9)
            return 0.01 * std::pow (10.0, (g - 0.3) / 0.6 * 2.005) - 0.01;
        const auto h = (g - 0.9) / 0.1;
        return 1.5 - 0.5 * std::cos (h * h * std::numbers::pi);
    }

    inline double noteFrequency (double note) { return 440.0 * std::exp2 ((note - 69.0) / 12.0); }

    class Resonator
    {
    public:
        explicit Resonator (const ResonatorDescription& d)
            : desc (d), predelay ({}, d.longestPredelay) {}

        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            predelay.prepare (c);
            limiter.prepare (sampleRate, desc.limitRelease.value);
            limiter.setShape (desc.limitKnee, desc.limitCeiling);
            smoothing = 1.0 - std::exp (-controlPeriod / (0.05 * sampleRate));
            reset();
        }

        void reset()
        {
            predelay.reset();
            limiter.reset();
            first.fill (0.0);
            second.fill (0.0);
            sinceControl = 0;
            now = settings;
            settled = false;
            control();
        }

        // Once per block. Only changes numbers; the bank moves there itself,
        // with a 50 ms time constant.
        void set (const ResonatorSettings& s)
        {
            settings = s;
            predelay.setLength (s.predelay);
        }

        WetParts processParts (float mono)
        {
            if (++sinceControl >= controlPeriod)
            {
                sinceControl = 0;
                control();
            }

            // Trapezoidal state-variable filters (Zavalishin, "The Art of VA
            // Filter Design", 2018), whose state stays sound while their
            // settings move. Eight at a time, for the compiler; in double,
            // because a 30 s decay loses about a millionth a sample.
            constexpr std::size_t lanes = 8;
            const auto x = static_cast<double> (predelay.process (mono));
            std::array<double, lanes> sumLeft {}, sumRight {};
            for (std::size_t start = 0; start < running; start += lanes)
                for (std::size_t j = 0; j < lanes; ++j)
                {
                    const auto i = start + j;
                    const auto v3 = x - second[i];
                    const auto v1 = a1[i] * first[i] + a2[i] * v3;
                    const auto v2 = second[i] + a2[i] * first[i] + a3[i] * v3;
                    first[i] = 2.0 * v1 - first[i];
                    second[i] = 2.0 * v2 - second[i];
                    sumLeft[j] += left[i] * v1;
                    sumRight[j] += right[i] * v1;
                }

            WetParts p;
            for (std::size_t j = 0; j < lanes; ++j)
            {
                p.left += static_cast<float> (sumLeft[j]);
                p.right += static_cast<float> (sumRight[j]);
            }
            limiter.processStereo (p.left, p.right);
            return p;
        }

        // The partials that sound, and the frequency of each; for tests.
        int partials() const { return sounding; }
        double partialFrequency (std::size_t i) const { return frequencies[i]; }

        const ResonatorDescription& description() const { return desc; }

    private:
        static constexpr int controlPeriod = 32;

        // Every 32 samples: moves the settings and works out the filters.
        void control()
        {
            auto far = 0.0;
            const auto move = [this, &far] (float& value, float target, float close)
            {
                const auto gap = target - value;
                far = std::max (far, static_cast<double> (std::abs (gap) / close));
                value = std::abs (gap) < close ? target : value + static_cast<float> (smoothing) * gap;
            };
            move (now.pitch, settings.pitch, 1.0e-4f);
            move (now.structure, settings.structure, 1.0e-5f);
            move (now.brightness, settings.brightness, 1.0e-4f);
            move (now.position, settings.position, 1.0e-4f);
            move (now.width, settings.width, 1.0e-4f);
            auto time = static_cast<float> (now.decayTime.value);
            move (time, static_cast<float> (settings.decayTime.value), 1.0e-3f);
            now.decayTime.value = static_cast<double> (time);
            if (far <= 0.0 && settled)
                return;
            settled = far <= 0.0;

            const auto fundamental = noteFrequency (static_cast<double> (now.pitch));
            const auto top = desc.highestPartial * sampleRate;
            const auto fades = 0.05 * sampleRate;   // so that a partial doesn't switch off at the top
            const auto shorter = desc.darkest + (1.0 - desc.darkest) * static_cast<double> (now.brightness);
            auto stiffness = stiffnessFor (static_cast<double> (now.structure));
            auto harmonic = fundamental, stretch = 1.0;
            auto time60 = std::max (now.decayTime.value, 0.01);
            sounding = 0;

            // Width 1 keeps the odd partials left and the even right; 0 puts
            // both in both, at the same power.
            const auto across = (1.0 - static_cast<double> (now.width)) * std::numbers::pi / 4.0;
            const auto near = std::cos (across), other = std::sin (across);

            for (std::size_t i = 0; i < resonatorPartials; ++i)
            {
                const auto f = harmonic * stretch;
                frequencies[i] = f;
                const auto edge = std::clamp ((top - f) / fades, 0.0, 1.0);
                auto amplitude = 0.0;
                if (edge > 0.0)
                {
                    sounding = static_cast<int> (i) + 1;
                    const auto w = 2.0 * std::numbers::pi * f / sampleRate;
                    const auto q = std::max (0.5, std::numbers::pi * f * time60 / std::log (1000.0));
                    // The bilinear transform narrows a filter near the top;
                    // w / sin w keeps its decay.
                    const auto k = w / std::sin (w) / q;
                    const auto g = std::tan (0.5 * w);
                    a1[i] = 1.0 / (1.0 + g * (g + k));
                    a2[i] = g * a1[i];
                    a3[i] = g * a2[i];
                    amplitude = edge * std::cos (2.0 * std::numbers::pi * static_cast<double> (i + 1) * 0.5 * static_cast<double> (now.position));
                    halfWidth[i] = 0.5 * f / q;
                    weight[i] = amplitude * halfWidth[i] / std::sqrt (f);
                    amplitude *= k;   // unity at the partial's own frequency
                }
                else
                {
                    a1[i] = a2[i] = a3[i] = 0.0;
                    first[i] = second[i] = 0.0;
                    weight[i] = 0.0;
                    halfWidth[i] = 1.0;
                }
                const auto odd = i % 2 == 0;
                left[i] = amplitude * (odd ? near : other);
                right[i] = amplitude * (odd ? other : near);

                stretch += stiffness;
                stiffness *= stiffness < 0.0 ? 0.93 : 0.98;
                harmonic += fundamental;
                time60 *= shorter;
            }
            running = (static_cast<std::size_t> (sounding) + 7) / 8 * 8;

            // Narrow filters pass little noise, and neighbours that overlap add
            // or cancel. The bank is scaled so that pink noise of level 1,
            // spread over the ten octaves of hearing, comes out at the same
            // level whatever the settings.
            const auto power = pinkPower (std::sin (2.0 * across));
            const auto gain = std::min (desc.largestGain, desc.pinkLevel / std::sqrt (std::max (power, 1.0e-12)));
            for (std::size_t i = 0; i < running; ++i)
            {
                left[i] *= gain;
                right[i] *= gain;
            }
        }

        // The mean power of the two sides for that noise, from the overlap of
        // each pair of partials, taken as Lorentz curves. crossed is how much
        // odd and even partials meet on a side: 0 at Width 1, 1 at 0.
        double pinkPower (double crossed) const
        {
            auto sum = 0.0;
            for (std::size_t i = 0; i < running; ++i)
            {
                auto row = 0.0;
                for (std::size_t j = 0; j < running; ++j)
                {
                    const auto widths = halfWidth[i] + halfWidth[j];
                    const auto apart = frequencies[i] - frequencies[j];
                    const auto meets = ((i ^ j) & 1u) == 0 ? 1.0 : crossed;
                    row += meets * weight[j] * widths / (widths * widths + apart * apart);
                }
                sum += weight[i] * row;
            }
            return std::max (0.0, sum) * std::numbers::pi / std::log (1000.0);
        }

        ResonatorDescription desc;
        double sampleRate = 48000.0;
        Delay<interpolation::Linear> predelay;
        ResonatorSettings settings, now;   // where the bank is going, and where it is
        SoftLimiter limiter;
        double smoothing = 0.01;
        int sinceControl = 0;
        bool settled = false;

        using Bank = std::array<double, resonatorPartials>;
        Bank first {}, second {}, a1 {}, a2 {}, a3 {}, left {}, right {}, frequencies {}, weight {}, halfWidth {};
        int sounding = 0;
        std::size_t running = 0;
    };
}
