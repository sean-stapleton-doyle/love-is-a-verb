#pragma once

#include "Concepts.h"
#include "Fft.h"
#include "AlgorithmCrossfade.h"
#include "Random.h"
#include "Stages.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

// The spectral algorithm (docs/clouds-rings-beads.md, "Spectral algorithm"): a stereo
// phase vocoder whose bins each hold their loudest sound and let it fade.
// After the spectral algorithm of Mutable Instruments Clouds (Copyright 2014
// Emilie Gillet, MIT licence; clouds/dsp/pvoc/), written afresh.

namespace liv::dsp
{
    struct SpectralDescription
    {
        units::Seconds shortestFrame;      // a frame is the next power of two of samples
        units::Seconds longestPredelay;
        units::Hertz dampingOff;           // Damping at or above this does nothing
        double widestShift;                // semitones
        float incoherentPower;             // the power frames keep once their phases are random
        float holdExcessDb;                // see SpectralReverb::holdMakeup
    };

    constexpr bool isValid (const SpectralDescription& d)
    {
        return d.shortestFrame.value > 0.0 && d.shortestFrame.value <= 0.2
            && d.longestPredelay.value > 0.0
            && d.dampingOff.value > 0.0
            && d.widestShift > 0.0
            && d.incoherentPower > 0.0f && d.incoherentPower <= 1.0f
            && d.holdExcessDb >= 0.0f;
    }

    struct SpectralSettings
    {
        units::Seconds predelay { 0.0 };
        units::Seconds decayTime { 2.0 };   // Smear: how long a bin takes to fall 60 dB
        units::Hertz damping { 20000.0 };
        float warp = 0.0f;                  // -1 .. 1
        float shift = 0.0f;                 // semitones
        float phase = 0.5f;                 // 0 .. 1
        float refresh = 1.0f;               // 0 held .. 1
        float width = 1.0f;
    };

    // The samples in a frame at a rate; also how late the wet sound comes.
    inline std::size_t spectralFrame (const SpectralDescription& d, double sampleRate)
    {
        return std::bit_ceil (static_cast<std::size_t> (std::ceil (d.shortestFrame.value * sampleRate)));
    }

    // Approximations without calls or branches, so that the compiler can work
    // out several bins at once.
    namespace fast
    {
        // To about 1e-5 rad.
        inline float atan2 (float y, float x)
        {
            constexpr auto pi = std::numbers::pi_v<float>;
            const auto ax = std::abs (x), ay = std::abs (y);
            const auto a = std::min (ax, ay) / (std::max (ax, ay) + 1.0e-30f);
            const auto s = a * a;
            const auto r = a * (0.99997726f + s * (-0.33262347f + s * (0.19354346f + s * (-0.11643287f + s * (0.05265332f + s * -0.01172120f)))));
            const auto octant = ay > ax ? 0.5f * pi - r : r;
            const auto half = x < 0.0f ? pi - octant : octant;
            return y < 0.0f ? -half : half;
        }

        // For x in -pi/2 .. pi/2, to about 1e-6.
        inline float sineNear (float x)
        {
            const auto s = x * x;
            return x * (0.9999966f + s * (-0.16664824f + s * (0.00830629f + s * -0.00018363f)));
        }

        // For x in -pi .. pi.
        inline float cosine (float x) { return sineNear (0.5f * std::numbers::pi_v<float> - std::abs (x)); }

        inline float sine (float x)
        {
            constexpr auto quarter = 0.5f * std::numbers::pi_v<float>;
            const auto folded = quarter - std::abs (std::abs (x) - quarter);
            return x < 0.0f ? -sineNear (folded) : sineNear (folded);
        }

        // Into -pi .. pi.
        inline float wrap (float x)
        {
            constexpr auto turn = 2.0f * std::numbers::pi_v<float>;
            return x - turn * std::floor (x / turn + 0.5f);
        }
    }

    class SpectralReverb
    {
    public:
        static constexpr std::size_t overlap = 4;

        explicit SpectralReverb (const SpectralDescription& d)
            : desc (d), predelayLeft ({}, d.longestPredelay), predelayRight ({}, d.longestPredelay) {}

        // Allocates: not on the audio thread.
        void prepare (const ProcessContext& c)
        {
            sampleRate = c.sampleRate;
            predelayLeft.prepare (c);
            predelayRight.prepare (c);

            frame = spectralFrame (desc, sampleRate);
            hop = frame / overlap;
            bins = frame / 2 + 1;
            fft.prepare (frame);
            window.resize (frame);
            for (std::size_t i = 0; i < frame; ++i)
                window[i] = static_cast<float> (std::sin (std::numbers::pi * (static_cast<double> (i) + 0.5) / static_cast<double> (frame)));

            for (auto& s : sides)
            {
                for (auto* v : { &s.in, &s.out, &s.buffer })
                    v->assign (frame, 0.0f);
                for (auto* v : { &s.held, &s.lastPhase, &s.frequency, &s.angle, &s.magnitude })
                    v->assign (bins, 0.0f);
                s.spectrum.resize (bins);
            }
            for (auto* v : { &readFraction, &inverse0, &inverse1, &inverse2, &fall, &refreshed, &jitterLeft, &jitterRight })
                v->assign (bins, 0.0f);
            readBin.assign (bins, 0);
            nearestBin.assign (bins, 0);
            mappedWarp = mappedShift = 1.0e9f;
            reset();
        }

        void reset()
        {
            predelayLeft.reset();
            predelayRight.reset();
            for (auto& s : sides)
            {
                for (auto* v : { &s.in, &s.out, &s.held, &s.lastPhase, &s.angle })
                    std::fill (v->begin(), v->end(), 0.0f);
                for (std::size_t k = 0; k < bins; ++k)
                    s.frequency[k] = static_cast<float> (k);
            }
            random.reseed (Random::defaultSeed);
            position = 0;
            sinceFrame = 0;
        }

        // Once per block. Only changes numbers: each frame uses the latest.
        void set (const SpectralSettings& s)
        {
            settings = s;
            predelayLeft.setLength (s.predelay);
            predelayRight.setLength (s.predelay);
        }

        // One sample. The wet sound comes latency() samples after Predelay.
        WetParts processParts (float inLeft, float inRight)
        {
            sides[0].in[position] = predelayLeft.process (inLeft);
            sides[1].in[position] = predelayRight.process (inRight);
            const auto left = std::exchange (sides[0].out[position], 0.0f);
            const auto right = std::exchange (sides[1].out[position], 0.0f);
            position = (position + 1) & (frame - 1);

            if (++sinceFrame == hop)
            {
                sinceFrame = 0;
                processFrame();
            }

            const auto mean = 0.5f * (left + right);
            WetParts p;
            p.left = mean + settings.width * (left - mean);
            p.right = mean + settings.width * (right - mean);
            return p;
        }

        std::size_t latency() const { return frame; }
        const SpectralDescription& description() const { return desc; }

    private:
        struct Side
        {
            std::vector<float> in, out, buffer;   // rings of one frame, and a frame's worth to work in
            Spectrum spectrum;
            std::vector<float> held;              // each input bin's magnitude, as it fades
            std::vector<float> lastPhase;         // of the last frame
            std::vector<float> frequency;         // the sound's true frequency, in bins
            std::vector<float> angle;             // each output bin's running phase
            std::vector<float> magnitude;
        };

        // Where each output bin reads (docs/clouds-rings-beads.md, "Warp and
        // Shift"): input = half · ((output / ratio) / half)^e, and back again
        // as a parabola about each input bin, for the frequencies.
        void makeMap()
        {
            if (std::abs (settings.warp - mappedWarp) + std::abs (settings.shift - mappedShift) <= 0.0f)
                return;
            mappedWarp = settings.warp;
            mappedShift = settings.shift;

            const auto half = static_cast<double> (bins - 1);
            const auto exponent = std::exp2 (0.5 * static_cast<double> (settings.warp));
            const auto ratio = std::exp2 (static_cast<double> (settings.shift) / 12.0);
            const auto bends = std::abs (exponent - 1.0) > 1.0e-6;
            const auto back = 1.0 / exponent;

            for (std::size_t k = 0; k < bins; ++k)
            {
                const auto x = static_cast<double> (k);
                const auto straight = x / ratio;
                const auto m = bends ? half * std::pow (straight / half, exponent) : straight;
                const auto inside = m <= half;
                const auto low = std::min (static_cast<std::size_t> (m), bins - 2);
                const auto fraction = m - static_cast<double> (low);
                // Outside, both ends of the reading are the last bin, which is silent.
                readBin[k] = inside ? static_cast<int> (low) : static_cast<int> (bins - 2);
                readFraction[k] = inside ? static_cast<float> (fraction) : 1.0f;
                nearestBin[k] = inside ? static_cast<int> (fraction < 0.5 ? low : low + 1) : static_cast<int> (bins - 1);

                const auto at = bends ? std::max (x, 0.5) : x;
                const auto y = bends ? ratio * half * std::pow (at / half, back) : ratio * x;
                const auto slope = bends ? y * back / at : ratio;
                inverse0[k] = static_cast<float> (y - slope * (at - x));
                inverse1[k] = static_cast<float> (slope);
                inverse2[k] = bends ? static_cast<float> (0.5 * slope * (back - 1.0) / at) : 0.0f;
            }
        }

        // What each bin's magnitude keeps a hop: 60 dB in Decay, sooner above
        // Damping, where the time falls as 1 / frequency.
        void makeFall()
        {
            const auto perHop = -std::numbers::ln10 * 3.0 * static_cast<double> (hop) / (std::max (settings.decayTime.value, 0.01) * sampleRate);
            const auto perBin = sampleRate / static_cast<double> (frame);
            const auto damped = settings.damping.value < desc.dampingOff.value * 0.9995;
            const auto corner = damped ? settings.damping.value / perBin : static_cast<double> (bins);

            const auto below = std::exp (perHop);
            const auto step = std::exp (perHop / corner);
            auto above = std::exp (perHop * std::ceil (corner) / corner);
            for (std::size_t k = 0; k < bins; ++k)
            {
                if (static_cast<double> (k) < corner)
                {
                    fall[k] = static_cast<float> (below);
                    continue;
                }
                fall[k] = static_cast<float> (above);
                above *= step;
            }
        }

        // Frames whose phases are random add by power, not in step. This makes
        // up the level that Phase loses.
        float phaseMakeup (float spread) const
        {
            const auto c = spread > 1.0e-4f ? std::sin (spread) / spread : 1.0f;
            const auto coherent = c * c;
            return 1.0f / std::sqrt (coherent + desc.incoherentPower * (1.0f - coherent));
        }

        // Holding each bin's loudest moment lifts noise, more the longer the
        // Smear, but not a steady tone. Half of what noise gains comes off.
        float holdMakeup() const
        {
            const auto framesHeld = settings.decayTime.value * sampleRate / static_cast<double> (hop);
            const auto excess = static_cast<double> (desc.holdExcessDb) * std::log10 (1.0 + framesHeld / 10.0);
            return static_cast<float> (std::pow (10.0, -0.5 * excess / 20.0));
        }

        void processFrame()
        {
            makeMap();
            makeFall();

            const auto older = frame - position;   // the ring's oldest sample sits at position
            for (auto& s : sides)
                for (std::size_t i = 0; i < frame; ++i)
                    s.buffer[i] = window[i] * s.in[i < older ? position + i : i - older];
            fft.forward (sides[0].buffer.data(), sides[1].buffer.data(), sides[0].spectrum, sides[1].spectrum);

            // One draw a bin for both sides, so that Refresh leaves the image alone.
            const auto spread = std::numbers::pi_v<float> * settings.phase * settings.phase;
            for (std::size_t k = 0; k < bins; ++k)
            {
                const auto bits = random.nextBits();
                const auto unit = [bits] (int shift) { return static_cast<float> ((bits >> shift) & 0xFFFFFu) * 0x1.0p-20f; };
                refreshed[k] = unit (4) < settings.refresh ? 1.0f : 0.0f;
                jitterLeft[k] = spread * (2.0f * unit (24) - 1.0f);
                jitterRight[k] = spread * (2.0f * unit (44) - 1.0f);
            }

            const auto level = phaseMakeup (spread) * holdMakeup();
            analyse (sides[0]);
            analyse (sides[1]);
            synthesise (sides[0], jitterLeft.data(), level);
            synthesise (sides[1], jitterRight.data(), level);

            fft.inverse (sides[0].spectrum, sides[1].spectrum, sides[0].buffer.data(), sides[1].buffer.data());
            // The squared sine windows of four frames add to 2.
            for (auto& s : sides)
                for (std::size_t i = 0; i < frame; ++i)
                    s.out[i < older ? position + i : i - older] += 0.5f * window[i] * s.buffer[i];
        }

        void analyse (Side& s) const
        {
            constexpr auto quarterTurn = 0.5f * std::numbers::pi_v<float>;   // a bin's advance a hop, times its number
            const auto* re = s.spectrum.re.data();
            const auto* im = s.spectrum.im.data();
            auto* held = s.held.data();
            auto* last = s.lastPhase.data();
            auto* frequency = s.frequency.data();
            const auto* keeps = fall.data();
            const auto* hears = refreshed.data();

            for (std::size_t k = 0; k < bins; ++k)
            {
                const auto magnitude = std::sqrt (re[k] * re[k] + im[k] * im[k]);
                const auto phase = fast::atan2 (im[k], re[k]);
                // The advance beyond the bin's own, k quarter turns.
                const auto own = quarterTurn * static_cast<float> (static_cast<int> (k) & 3);
                const auto beyond = fast::wrap (phase - last[k] - own);
                last[k] = phase;

                const auto faded = keeps[k] * held[k];
                const auto louder = magnitude >= faded;
                const auto next = louder ? magnitude : faded;
                const auto heard = hears[k] > 0.5f;
                const auto measured = static_cast<float> (k) + beyond / quarterTurn;
                frequency[k] = heard && louder ? measured : frequency[k];
                const auto kept = heard ? next : held[k];
                held[k] = kept < 1.0e-12f ? 0.0f : kept;
            }
            held[bins - 1] = 0.0f;   // silent, so that a read past the top is too
        }

        void synthesise (Side& s, const float* jitter, float level)
        {
            constexpr auto quarterTurn = 0.5f * std::numbers::pi_v<float>;
            const auto* held = s.held.data();
            const auto* frequency = s.frequency.data();
            auto* angle = s.angle.data();
            auto* magnitude = s.magnitude.data();

            for (std::size_t k = 0; k < bins; ++k)
            {
                const auto low = static_cast<std::size_t> (readBin[k]);
                const auto near = static_cast<std::size_t> (nearestBin[k]);
                magnitude[k] = level * (held[low] + readFraction[k] * (held[low + 1] - held[low]));
                const auto off = frequency[near] - static_cast<float> (near);
                const auto mapped = inverse0[near] + off * (inverse1[near] + off * inverse2[near]);
                angle[k] += quarterTurn * mapped;
            }

            // Neighbouring bins of a tone in the middle of a frame alternate
            // in sign. A bin that reads elsewhere takes its own sign, not the
            // one it read.
            auto* re = s.spectrum.re.data();
            auto* im = s.spectrum.im.data();
            for (std::size_t k = 0; k < bins; ++k)
            {
                const auto turned = ((static_cast<int> (k) - nearestBin[k]) & 1) != 0 ? std::numbers::pi_v<float> : 0.0f;
                angle[k] = fast::wrap (angle[k]);
                const auto a = fast::wrap (angle[k] + turned + jitter[k]);
                re[k] = magnitude[k] * fast::cosine (a);
                im[k] = magnitude[k] * fast::sine (a);
            }
            im[0] = im[bins - 1] = 0.0f;
        }

        SpectralDescription desc;
        double sampleRate = 48000.0;
        SpectralSettings settings;
        Delay<interpolation::Linear> predelayLeft, predelayRight;
        std::size_t frame = 4096, hop = 1024, bins = 2049;
        Fft fft;
        std::vector<float> window;
        std::array<Side, 2> sides;
        std::vector<int> readBin, nearestBin;
        std::vector<float> readFraction, inverse0, inverse1, inverse2;
        std::vector<float> fall, refreshed, jitterLeft, jitterRight;
        float mappedWarp = 0.0f, mappedShift = 0.0f;
        Random random;
        std::size_t position = 0, sinceFrame = 0;
    };
}
