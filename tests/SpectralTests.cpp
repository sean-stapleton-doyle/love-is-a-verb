#include "../Source/dsp/Fft.h"
#include "../Source/dsp/Filters.h"
#include "../Source/dsp/Random.h"
#include "../Source/dsp/Resonator.h"
#include "../Source/dsp/Spectral.h"
#include "../Source/modes/Resonators.h"
#include "../Source/modes/Spectrals.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <vector>

// Tests for the spectral and resonator modes and their FFT
// (docs/clouds-rings-beads.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::units::literals;
using namespace liv::dsp;

namespace
{
    constexpr double tau = 2.0 * std::numbers::pi;

    double db (double ratio) { return 20.0 * std::log10 (std::max (ratio, 1.0e-12)); }

    double level (const std::vector<float>& x, double from, double to, double rate)
    {
        auto sum = 0.0;
        const auto a = static_cast<std::size_t> (from * rate), b = std::min (x.size(), static_cast<std::size_t> (to * rate));
        for (auto i = a; i < b; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (b - a));
    }

    // The amplitude of x at one frequency over a span, under a Hann window.
    double toneAt (const std::vector<float>& x, double frequency, double from, double to, double rate)
    {
        const auto a = static_cast<std::size_t> (from * rate), b = static_cast<std::size_t> (to * rate);
        auto re = 0.0, im = 0.0, weights = 0.0;
        for (auto i = a; i < b; ++i)
        {
            const auto w = 0.5 - 0.5 * std::cos (tau * static_cast<double> (i - a) / static_cast<double> (b - a));
            const auto angle = tau * frequency * static_cast<double> (i) / rate;
            re += w * static_cast<double> (x[i]) * std::cos (angle);
            im += w * static_cast<double> (x[i]) * std::sin (angle);
            weights += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / weights;
    }

    // The loudest frequency near a guess, by narrowing in on it.
    double loudestNear (const std::vector<float>& x, double guess, double reach, double from, double to, double rate)
    {
        auto best = guess;
        for (auto step = reach / 10.0; step > guess * 1.0e-5; step /= 5.0)
        {
            auto loudest = -1.0;
            const auto centre = best;
            for (int i = -10; i <= 10; ++i)
                if (const auto level = toneAt (x, centre + i * step, from, to, rate); level > loudest)
                {
                    loudest = level;
                    best = centre + i * step;
                }
        }
        return best;
    }

    // Pink noise, by Paul Kellet's filter; of level 1 or so.
    class Pink
    {
    public:
        float next()
        {
            const auto w = noise.bipolar();
            b0 = 0.99765 * b0 + w * 0.0990460;
            b1 = 0.96300 * b1 + w * 0.2965164;
            b2 = 0.57000 * b2 + w * 1.0526913;
            return static_cast<float> (0.25 * (b0 + b1 + b2 + w * 0.1848));
        }

    private:
        Random noise { 31 };
        double b0 = 0.0, b1 = 0.0, b2 = 0.0;
    };

    struct Stereo
    {
        std::vector<float> left, right;
    };

    template <typename Mode>
    Stereo play (Mode& mode, double seconds, double rate, const std::function<std::pair<float, float> (double, int)>& input)
    {
        Stereo out;
        for (int n = 0; n < static_cast<int> (seconds * rate); ++n)
        {
            const auto [l, r] = input (n / rate, n);
            WetParts p;
            if constexpr (requires { mode.processParts (l, r); })
                p = mode.processParts (l, r);
            else
                p = mode.processParts (0.5f * (l + r));
            out.left.push_back (p.left);
            out.right.push_back (p.right);
        }
        return out;
    }
}

class FftTests : public juce::UnitTest
{
public:
    FftTests() : UnitTest ("FFT", "dsp") {}

    void runTest() override
    {
        for (const std::size_t size : { 4096u, 8192u, 16384u })
        {
            Fft fft;
            fft.prepare (size);
            Spectrum A, B;
            A.resize (size / 2 + 1);
            B.resize (size / 2 + 1);

            beginTest ("forward then inverse returns both inputs, size " + juce::String (static_cast<int> (size)));
            Random noise { 2 };
            std::vector<float> a (size), b (size), c (size), d (size);
            for (std::size_t i = 0; i < size; ++i)
            {
                a[i] = static_cast<float> (noise.bipolar());
                b[i] = static_cast<float> (noise.bipolar());
            }
            fft.forward (a.data(), b.data(), A, B);
            fft.inverse (A, B, c.data(), d.data());
            auto worst = 0.0f;
            for (std::size_t i = 0; i < size; ++i)
                worst = std::max ({ worst, std::abs (a[i] - c[i]), std::abs (b[i] - d[i]) });
            expectLessThan (worst, 1.0e-5f);

            beginTest ("a sine at bin k has its energy in bin k, size " + juce::String (static_cast<int> (size)));
            constexpr std::size_t ka = 37, kb = 1001;
            for (std::size_t i = 0; i < size; ++i)
            {
                const auto t = tau * static_cast<double> (i) / static_cast<double> (size);
                a[i] = static_cast<float> (std::sin (t * ka));
                b[i] = static_cast<float> (std::cos (t * kb));
            }
            fft.forward (a.data(), b.data(), A, B);
            const auto half = 0.5f * static_cast<float> (size);
            expectWithinAbsoluteError (A.im[ka] / half, -1.0f, 1.0e-4f);
            expectWithinAbsoluteError (B.re[kb] / half, 1.0f, 1.0e-4f);
            auto stray = 0.0f;
            for (std::size_t k = 0; k <= size / 2; ++k)
            {
                if (k != ka)
                    stray = std::max (stray, std::hypot (A.re[k], A.im[k]) / half);
                if (k != kb)
                    stray = std::max (stray, std::hypot (B.re[k], B.im[k]) / half);
            }
            expectLessThan (stray, 1.0e-4f);
        }
    }
};

class SpectralModeTests : public juce::UnitTest
{
public:
    SpectralModeTests() : UnitTest ("Spectral mode", "dsp") {}

    static std::unique_ptr<SpectralReverb> make (const SpectralSettings& s, double rate = 48000.0)
    {
        auto mode = std::make_unique<SpectralReverb> (liv::modes::spectralCloud);
        mode->set (s);
        mode->prepare ({ rate, 512 });
        return mode;
    }

    void runTest() override
    {
        constexpr double rate = 48000.0;
        const auto tone = [] (double frequency, double until = 1.0e9)
        {
            return [frequency, until] (double t, int)
            {
                const auto x = t < until ? static_cast<float> (0.5 * std::sin (tau * frequency * t)) : 0.0f;
                return std::pair { x, x };
            };
        };
        SpectralSettings plain;
        plain.phase = 0.0f;
        plain.decayTime = 200_ms;

        beginTest ("an impulse comes out a frame later: 4096 samples at 48 kHz, 8192 at 96, 16384 at 192");
        for (const auto& [sampleRate, frame] : { std::pair { 44100.0, 4096 }, { 48000.0, 4096 }, { 96000.0, 8192 }, { 192000.0, 16384 } })
        {
            const auto mode = make (plain, sampleRate);
            expectEquals (static_cast<int> (mode->latency()), frame);
            const auto out = play (*mode, 1.0, sampleRate, [] (double, int n) { return n == 3000 ? std::pair { 1.0f, 0.0f } : std::pair { 0.0f, 0.0f }; });
            const auto loudest = std::max_element (out.left.begin(), out.left.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
            expectEquals (static_cast<int> (loudest - out.left.begin()), 3000 + frame);
            expectLessThan (level (out.right, 0.0, 1.0, sampleRate), 1.0e-6);
        }

        beginTest ("Warp 0 leaves a tone in place, Shift 12 takes 440 Hz to 880");
        for (const auto& [shift, expected] : { std::pair { 0.0f, 440.0 }, { 12.0f, 880.0 }, { -12.0f, 220.0 }, { 7.0f, 659.26 } })
        {
            auto s = plain;
            s.shift = shift;
            const auto mode = make (s);
            const auto out = play (*mode, 3.0, rate, tone (440.0));
            const auto found = loudestNear (out.left, expected, 20.0, 1.0, 3.0, rate);
            const auto at = toneAt (out.left, found, 1.0, 3.0, rate);
            logMessage ("shift " + juce::String (shift, 0) + ": " + juce::String (found, 2) + " Hz, " + juce::String (db (at / 0.5), 1) + " dB, all of it " + juce::String (db (level (out.left, 1.0, 3.0, rate) / 0.3536), 1) + " dB");
            expectWithinAbsoluteError (found, expected, 2.0);
            expectWithinAbsoluteError (db (at / 0.5), -2.5, 2.5);   // moved lobes add up less than whole
        }

        beginTest ("Warp moves a tone, and it stays one tone");
        for (const auto warp : { -1.0f, 1.0f })
        {
            auto s = plain;
            s.warp = warp;
            const auto expected = 24000.0 * std::pow (2000.0 / 24000.0, std::exp2 (-0.5 * static_cast<double> (warp)));
            const auto mode = make (s);
            const auto out = play (*mode, 3.0, rate, tone (2000.0));
            const auto found = loudestNear (out.left, expected, 60.0, 1.0, 3.0, rate);
            const auto at = db (toneAt (out.left, found, 1.0, 3.0, rate) / (level (out.left, 1.0, 3.0, rate) * std::numbers::sqrt2));
            logMessage ("warp " + juce::String (warp, 0) + ": " + juce::String (found, 1) + " Hz of " + juce::String (expected, 1) + ", " + juce::String (at, 1) + " dB of the whole");
            expectWithinAbsoluteError (found, expected, 10.0);
            expectGreaterThan (at, -3.0);
        }

        beginTest ("a tone that stops falls 60 dB in Decay, within 15%, and sooner above Damping");
        for (const auto decay : { 1.0, 3.0 })
        {
            // Five tones close together and random phases, so that their
            // beating averages out; and a line through the level, above half
            // the tones' frequency: the click as they stop fills every bin,
            // and the low ones fall more slowly.
            const auto fallTime = [&] (double frequency, double damping, double wanted)
            {
                SpectralSettings s;
                s.decayTime = Seconds { decay };
                s.phase = 1.0f;
                s.damping = Hertz { damping };
                const auto mode = make (s);
                const auto out = play (*mode, 1.4 + 0.8 * wanted, rate, [frequency] (double t, int)
                {
                    auto x = 0.0;
                    for (int i = -2; t < 1.0 && i <= 2; ++i)
                        x += 0.15 * std::sin (tau * frequency * (1.0 + 0.11 * i) * t);
                    return std::pair { static_cast<float> (x), static_cast<float> (x) };
                });
                std::vector<float> high (out.left.size());
                std::array<Biquad, 3> filters;
                for (auto& f : filters)
                    f.set (biquad::highpass ({ 0.6 * frequency }, rate));
                for (std::size_t i = 0; i < high.size(); ++i)
                {
                    auto x = static_cast<double> (out.left[i]);
                    for (auto& f : filters)
                        x = f.process (x);
                    high[i] = static_cast<float> (x);
                }

                constexpr int points = 16;
                const auto width = 0.8 * wanted / points;
                auto mt = 0.0, my = 0.0, tt = 0.0, ty = 0.0;
                for (int i = 0; i < points; ++i)
                {
                    const auto t = i * width, y = db (level (high, 1.2 + t, 1.2 + t + width, rate));
                    mt += t / points;
                    my += y / points;
                    tt += t * t / points;
                    ty += t * y / points;
                }
                return -60.0 * (tt - mt * mt) / (ty - mt * my);
            };
            expectWithinAbsoluteError (fallTime (500.0, 20000.0, decay), decay, 0.15 * decay);
            expectWithinAbsoluteError (fallTime (4000.0, 2000.0, 0.5 * decay), 0.5 * decay, 0.15 * decay);
        }

        beginTest ("Refresh 0 holds the level within 1 dB for 10 s, and lets nothing new in");
        {
            SpectralSettings s;
            s.phase = 0.0f;
            const auto mode = make (s);
            play (*mode, 1.0, rate, tone (440.0));
            s.refresh = 0.0f;
            mode->set (s);
            const auto out = play (*mode, 11.0, rate, tone (1000.0));
            expectWithinAbsoluteError (db (level (out.left, 10.0, 11.0, rate) / level (out.left, 0.5, 1.0, rate)), 0.0, 1.0);
            expectLessThan (db (toneAt (out.left, 1000.0, 5.0, 7.0, rate) / toneAt (out.left, 440.0, 5.0, 7.0, rate)), -40.0);
        }

        beginTest ("noise comes out within 3 dB of its input over the range of Phase");
        for (const auto phase : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            juce::String line = "noise at Phase " + juce::String (phase, 2) + ":";
            for (const auto decay : { 0.2, 2.0, 10.0, 30.0 })
            {
                SpectralSettings s;
                s.phase = phase;
                s.decayTime = Seconds { decay };
                const auto mode = make (s);
                Random noise { 9 };
                const auto out = play (*mode, 6.0, rate, [&noise] (double, int)
                                       { return std::pair { static_cast<float> (0.3 * noise.bipolar()), static_cast<float> (0.3 * noise.bipolar()) }; });
                const auto gain = db (level (out.left, 4.0, 6.0, rate) / (0.3 / std::numbers::sqrt3));
                line << " " << juce::String (gain, 1) << " dB at " << juce::String (decay, 1) << " s";
                    expectWithinAbsoluteError (gain, 0.0, 3.0);
            }
            logMessage (line);
        }

        beginTest ("no NaN, denormal or growth over the ranges, at 44.1, 48, 96 and 192 kHz");
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Random pick { 23 };
            const auto mode = make ({}, sampleRate);
            auto finite = true, denormal = false;
            auto loudest = 0.0f;
            for (int block = 0; block < static_cast<int> (3.0 * sampleRate / 512.0); ++block)
            {
                if (block % 20 == 0)
                {
                    SpectralSettings s;
                    s.predelay = Seconds { 0.5 * pick.uniform() };
                    s.decayTime = Seconds { 0.2 + 29.8 * pick.uniform() * pick.uniform() };
                    s.damping = Hertz { 1000.0 + 19000.0 * pick.uniform() };
                    s.warp = static_cast<float> (pick.bipolar());
                    s.shift = static_cast<float> (12.0 * pick.bipolar());
                    s.phase = static_cast<float> (pick.uniform());
                    s.refresh = static_cast<float> (pick.uniform());
                    s.width = static_cast<float> (pick.uniform());
                    mode->set (s);
                }
                for (int n = 0; n < 512; ++n)
                {
                    const auto p = mode->processParts (static_cast<float> (pick.bipolar()), static_cast<float> (pick.bipolar()));
                    finite = finite && std::isfinite (p.left) && std::isfinite (p.right);
                    denormal = denormal || std::fpclassify (p.left) == FP_SUBNORMAL;
                    loudest = std::max ({ loudest, std::abs (p.left), std::abs (p.right) });
                }
            }
            expect (finite);
            expect (! denormal);
            expectLessThan (loudest, 12.0f);
        }

        beginTest ("CPU time, and the longest block of 64 samples (a measure, not a check)");
        for (const auto sampleRate : { 48000.0, 96000.0, 192000.0 })
        {
            SpectralSettings s;
            s.shift = 3.0f;
            s.warp = 0.3f;
            const auto mode = make (s, sampleRate);
            Random noise { 3 };
            std::vector<double> times;
            auto sink = 0.0f;
            for (int block = 0; block < static_cast<int> (4.0 * sampleRate / 64.0); ++block)
            {
                s.shift = block % 2 == 0 ? 3.0f : 3.01f;   // moving, so that the map is worked out each time
                mode->set (s);
                std::array<float, 64> in {};
                for (auto& x : in)
                    x = static_cast<float> (noise.bipolar());
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (const auto x : in)
                    sink += mode->processParts (x, -x).left;
                times.push_back (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0));
            }
            expect (std::isfinite (sink));
            auto sum = 0.0;
            for (const auto t : times)
                sum += t;
            std::sort (times.begin(), times.end());
            const auto blockTime = 64.0 / sampleRate;
            logMessage ("CPU: spectral at " + juce::String (sampleRate / 1000.0, 0) + " kHz, " + juce::String (100.0 * sum / 4.0, 2) + " % of a core; a frame's block takes "
                        + juce::String (100.0 * times[times.size() * 995 / 1000] / blockTime, 0) + " % of its time (99.5th percentile), " + juce::String (100.0 * times.back() / blockTime, 0) + " % at worst");
        }
    }
};

class ResonatorTests : public juce::UnitTest
{
public:
    ResonatorTests() : UnitTest ("Resonator mode", "dsp") {}

    static std::unique_ptr<Resonator> make (const ResonatorSettings& s, double rate = 48000.0)
    {
        auto mode = std::make_unique<Resonator> (liv::modes::resonatorBank);
        mode->set (s);
        mode->prepare ({ rate, 512 });
        return mode;
    }

    void runTest() override
    {
        constexpr double rate = 48000.0;
        const auto impulse = [] (double, int n) { return n == 0 ? std::pair { 0.5f, 0.5f } : std::pair { 0.0f, 0.0f }; };

        beginTest ("an impulse rings at the Pitch, within a cent, and falls 60 dB in Decay, within 5%");
        for (const auto sampleRate : { 48000.0, 192000.0 })
            for (const auto pitch : { 24.0f, 48.0f, 69.0f, 96.0f })
            {
                ResonatorSettings s;
                s.pitch = pitch;
                s.decayTime = 2_s;
                const auto mode = make (s, sampleRate);
                const auto out = play (*mode, 2.2, sampleRate, impulse);
                const auto wanted = noteFrequency (static_cast<double> (pitch));
                const auto found = loudestNear (out.left, wanted, 0.02 * wanted, 0.2, 1.8, sampleRate);
                expectWithinAbsoluteError (1200.0 * std::log2 (found / wanted), 0.0, 1.0);
                const auto fell = db (toneAt (out.left, wanted, 0.1, 0.7, sampleRate) / toneAt (out.left, wanted, 1.3, 1.9, sampleRate));
                expectWithinAbsoluteError (60.0 * 1.2 / fell, 2.0, 0.1);
            }

        beginTest ("Structure 0.28 puts the partials at whole multiples, 0 squeezes them, 1 stretches them");
        {
            ResonatorSettings s;
            const auto harmonic = make (s);
            for (std::size_t i = 0; i < resonatorPartials; ++i)
                expectWithinAbsoluteError (harmonic->partialFrequency (i) / harmonic->partialFrequency (0), static_cast<double> (i + 1), 1.0e-6);
            s.structure = 0.0f;
            const auto squeezed = make (s);
            for (std::size_t i = 1; i < resonatorPartials; ++i)
                expect (squeezed->partialFrequency (i) > 0.0 && squeezed->partialFrequency (i) < harmonic->partialFrequency (i));
            s.structure = 1.0f;
            expectGreaterThan (make (s)->partialFrequency (1), 2.5 * harmonic->partialFrequency (1));
        }

        beginTest ("Width 1 puts the odd partials left only and the even right; 0 gives both sides the same");
        {
            ResonatorSettings s;
            const auto apart = play (*make (s), 1.5, rate, impulse);
            const auto f = noteFrequency (48.0);
            const auto across = [&] (const std::vector<float>& x, int partial) { return toneAt (x, partial * f, 0.1, 1.4, rate); };
            expectLessThan (db (across (apart.right, 1) / across (apart.left, 1)), -50.0);
            expectLessThan (db (across (apart.left, 2) / across (apart.right, 2)), -50.0);
            s.width = 0.0f;
            const auto together = play (*make (s), 0.5, rate, impulse);
            auto worst = 0.0f;
            for (std::size_t i = 0; i < together.left.size(); ++i)
                worst = std::max (worst, std::abs (together.left[i] - together.right[i]));
            expectLessThan (worst, 1.0e-6f);
        }

        beginTest ("Position takes partials away: at 0.5 every other even one");
        {
            ResonatorSettings s;
            s.brightness = 1.0f;
            s.position = 0.5f;   // cos (pi i / 2): 0 for every odd partial
            const auto out = play (*make (s), 1.0, rate, impulse);
            const auto f = noteFrequency (48.0);
            expectLessThan (db (toneAt (out.left, f, 0.1, 0.9, rate) / toneAt (out.right, 2.0 * f, 0.1, 0.9, rate)), -40.0);
        }

        beginTest ("a tone at the pitch stays under the ceiling at Decay 30 s");
        {
            ResonatorSettings s;
            s.decayTime = 30_s;
            const auto f = noteFrequency (48.0);
            const auto out = play (*make (s), 20.0, rate, [f] (double t, int) { const auto x = static_cast<float> (std::sin (tau * f * t)); return std::pair { x, x }; });
            const auto [low, high] = std::minmax_element (out.left.begin(), out.left.end());
            expectLessOrEqual (std::max (-*low, *high), 1.0f);
            expectGreaterThan (*high, 0.5f);
        }

        beginTest ("pink noise comes out between -12 and 0 dB of its level, whatever the settings");
        for (const auto decay : { 0.2, 2.0, 10.0, 30.0 })
        {
            juce::String line = "pink noise at Decay " + juce::String (decay, 1) + " s:";
            for (const auto pitch : { 24.0f, 48.0f, 96.0f })
                for (const auto& [structure, brightness] : { std::pair { 0.28f, 0.5f }, { 0.0f, 0.0f }, { 0.8f, 1.0f } })
                {
                    ResonatorSettings s;
                    s.decayTime = Seconds { decay };
                    s.pitch = pitch;
                    s.structure = structure;
                    s.brightness = brightness;
                    const auto mode = make (s);
                    Pink pink;
                    auto in = 0.0, out = 0.0;
                    const auto warm = static_cast<int> (std::min (decay, 8.0) * rate), end = warm + static_cast<int> ((decay > 20.0 ? 20.0 : 6.0) * rate);   // bands a few hundredths of a hertz wide wander
                    for (int n = 0; n < end; ++n)
                    {
                        const auto x = 0.2f * pink.next();
                        const auto p = mode->processParts (x);
                        if (n >= warm)
                        {
                            in += static_cast<double> (x * x);
                            out += 0.5 * static_cast<double> (p.left * p.left + p.right * p.right);
                        }
                    }
                    const auto gain = 10.0 * std::log10 (out / in);
                    line << " " << juce::String (gain, 1);
                    expectWithinAbsoluteError (gain, -6.0, 6.0);
                }
            logMessage (line + " dB");
        }

        beginTest ("no NaN, denormal or growth over the ranges, at 44.1, 48, 96 and 192 kHz");
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Random pick { 29 };
            const auto mode = make ({}, sampleRate);
            auto finite = true;
            auto loudest = 0.0f;
            for (int block = 0; block < static_cast<int> (2.0 * sampleRate / 512.0); ++block)
            {
                if (block % 10 == 0)
                {
                    ResonatorSettings s;
                    s.predelay = Seconds { 0.5 * pick.uniform() };
                    s.decayTime = Seconds { 0.2 + 29.8 * pick.uniform() };
                    s.pitch = static_cast<float> (24.0 + 72.0 * pick.uniform());
                    s.structure = static_cast<float> (pick.uniform());
                    s.brightness = static_cast<float> (pick.uniform());
                    s.position = static_cast<float> (pick.uniform());
                    s.width = static_cast<float> (pick.uniform());
                    mode->set (s);
                }
                for (int n = 0; n < 512; ++n)
                {
                    const auto p = mode->processParts (static_cast<float> (pick.bipolar()));
                    finite = finite && std::isfinite (p.left) && std::isfinite (p.right);
                    loudest = std::max ({ loudest, std::abs (p.left), std::abs (p.right) });
                }
            }
            expect (finite);
            expectLessOrEqual (loudest, 1.0f);
        }

        beginTest ("CPU time per second of audio (a measure, not a check)");
        for (const auto moving : { false, true })
        {
            ResonatorSettings s;
            s.pitch = 24.0f;
            s.brightness = 1.0f;
            const auto mode = make (s);
            Random noise { 3 };
            auto sink = 0.0f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int n = 0; n < static_cast<int> (5.0 * rate); ++n)
            {
                if (moving && n % 64 == 0)
                {
                    s.pitch = 24.0f + static_cast<float> (n % 4800) / 4800.0f;
                    mode->set (s);
                }
                sink += mode->processParts (static_cast<float> (noise.bipolar())).left;
            }
            const auto percent = (juce::Time::getMillisecondCounterHiRes() - t0) / 50.0;
            expect (std::isfinite (sink));
            logMessage ("CPU: resonator, " + juce::String (mode->partials()) + " partials, " + (moving ? "pitch moving" : "still") + ": " + juce::String (percent, 2) + " % of a core");
        }
    }
};

static FftTests fftTests;
static SpectralModeTests spectralModeTests;
static ResonatorTests resonatorTests;
