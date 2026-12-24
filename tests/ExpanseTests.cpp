#include "../Source/dsp/Expanse.h"
#include "../Source/algorithms/Expanses.h"
#include "Signals.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

// Tests for the turning matrix and the Expanse algorithm (docs/expanse.md,
// "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::dsp;
using namespace liv::testing;

namespace
{
    constexpr double rate = 48000.0;

    std::unique_ptr<ExpanseReverb> make (const ExpanseSettings& s, double sampleRate = rate)
    {
        auto r = std::make_unique<ExpanseReverb> (liv::algorithms::expanse, liv::algorithms::expanseStyles);
        r->set (s);
        r->prepare ({ sampleRate, 64 });
        return r;
    }

    // No motion or colour, for measuring the network.
    ExpanseSettings plain (double decay, double delay, float warp, float density)
    {
        ExpanseSettings s;
        s.decayTime = { decay };
        s.delay = { delay };
        s.warp = warp;
        s.density = density;
        s.depth = 0.0f;
        s.tone = { 20000.0 };
        s.lowCut = { 20.0 };
        return s;
    }

    std::function<std::pair<float, float> (double, int)> noiseFor (double seconds)
    {
        // Pink: the lines' motion costs the top octave a little on every pass, which a
        // test with white noise would mistake for a shorter Decay.
        return [seconds, noise = Pink {}, other = Pink {}, skipped = false] (double t, int) mutable {
            if (! skipped)
                for (int i = 0; i < 5000; ++i)   // so that the sides differ
                    other.next();
            skipped = true;
            return t < seconds ? std::pair { 0.4f * noise.next(), 0.4f * other.next() } : std::pair { 0.0f, 0.0f };
        };
    }

    double both (const Stereo& x, double from, double to)
    {
        return db (std::hypot (level (x.left, from, to, rate), level (x.right, from, to, rate)));
    }

    // The time to fall 60 dB, from two long spans, each a whole number of
    // Delays, so that the echoes' own pattern doesn't tilt it.
    double fallTime (const Stereo& x, double start, double span, double apart)
    {
        return 60.0 * apart / (both (x, start, start + span) - both (x, start + apart, start + apart + span));
    }
}

class TurningMatrixTests : public juce::UnitTest
{
public:
    TurningMatrixTests() : UnitTest ("Turning matrix", "dsp") {}

    void runTest() override
    {
        Random random { 21 };
        const auto any = [&] {
            std::array<float, 16> v {};
            for (auto& x : v)
                x = static_cast<float> (random.bipolar());
            return v;
        };
        const auto energy = [] (const std::array<float, 16>& v) {
            auto e = 0.0;
            for (const auto x : v)
                e += static_cast<double> (x) * static_cast<double> (x);
            return e;
        };

        beginTest ("at 45 degrees it is the Hadamard matrix");
        for (int run = 0; run < 20; ++run)
        {
            auto a = any(), b = a;
            turningMatrix (a, {});
            hadamard (b);
            for (std::size_t i = 0; i < 16; ++i)
                expectWithinAbsoluteError (a[i], b[i], 1.0e-6f);
        }

        beginTest ("energy is kept while every angle moves");
        {
            auto v = any();
            const auto before = energy (v);
            for (int n = 0; n < 100000; ++n)
                turningMatrix (v, { Turn::at (n * 1.0e-3), Turn::at (n * 3.1e-4), Turn::at (n * 7.0e-5), Turn::at (1.0) });
            expectWithinAbsoluteError (energy (v) / before, 1.0, 0.01);
        }

        beginTest ("a step at 0 degrees keeps its two halves apart");
        {
            auto v = any();
            for (std::size_t i = 0; i < 16; ++i)
                if (((i >> 1) & 1) != 0)
                    v[i] = 0.0f;
            for (int n = 0; n < 50; ++n)
                turningMatrix (v, { Turn {}, Turn::at (0.0), Turn {}, Turn {} });
            for (std::size_t i = 0; i < 16; ++i)
                if (((i >> 1) & 1) != 0)
                    expect (juce::exactlyEqual (std::abs (v[i]), 0.0f));
        }
    }
};

class ExpanseEchoTests : public juce::UnitTest
{
public:
    ExpanseEchoTests() : UnitTest ("Expanse echoes", "dsp") {}

    void runTest() override
    {
        beginTest ("at Warp 0 the echoes fall in equal steps, at every Density");
        for (const auto density : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            // Bursts of noise shorter than the delay, with the smear's tail.
            auto r = make (plain (10.0, 0.5, 0.0f, density));
            const auto out = play (*r, 4.5, rate, noiseFor (0.05));
            for (int k = 1; k < 8; ++k)
            {
                // The smear outlasts one Delay a little at high Densities.
                const auto step = both (out, 0.5 * k, 0.5 * k + 0.45) - both (out, 0.5 * (k + 1), 0.5 * (k + 1) + 0.45);
                expectWithinAbsoluteError (step, 3.0, density > 0.0f ? 0.4 : 0.1, "Density " + juce::String (density) + ", echo " + juce::String (k));
            }
        }

        beginTest ("at Density 0 a sound from the left answers from the right, then the left");
        {
            auto r = make (plain (10.0, 0.5, 0.7f, 0.0f));
            const auto out = play (*r, 2.2, rate, [] (double, int n) { return std::pair { n == 0 ? 1.0f : 0.0f, 0.0f }; });
            for (int k = 1; k <= 4; ++k)
            {
                const auto l = db (level (out.left, 0.5 * k - 0.01, 0.5 * k + 0.05, rate)), q = db (level (out.right, 0.5 * k - 0.01, 0.5 * k + 0.05, rate));
                if (k % 2 == 1)
                    expectGreaterThan (l, q + 60.0);
                else
                    expectGreaterThan (q, l + 60.0);
            }
        }

        beginTest ("the tail falls 60 dB in Decay, within 10%");
        for (const auto& [decay, delay, warp, density] : { std::tuple { 1.0, 0.05, 0.5f, 1.0f }, { 5.0, 0.3, 1.0f, 0.8f }, { 20.0, 0.6, 0.6f, 0.8f },
                                                           { 20.0, 2.0, 0.6f, 1.0f }, { 120.0, 0.6, 0.3f, 0.5f }, { 120.0, 0.1, 1.0f, 1.0f } })
            for (const auto& [speed, depth] : { std::pair { 0.2, 0.0f }, { 0.02, 1.0f }, { 5.0, 1.0f } })
            {
                auto s = plain (decay, delay, warp, density);
                s.rate = { speed };
                s.depth = depth;
                auto r = make (s);
                const auto span = delay * std::ceil (std::max (0.25, 0.1 * std::min (decay, 30.0)) / delay);
                const auto apart = delay * std::ceil (std::min (decay * 0.4, 16.0) / delay);
                const auto start = 0.4 + 4.0 * delay;
                const auto out = play (*r, start + apart + span + 0.1, rate, noiseFor (0.3));
                const auto got = fallTime (out, start, span, apart);
                logMessage ("Decay " + juce::String (decay) + ", Delay " + juce::String (delay) + ", Warp " + juce::String (warp) + ", Density " + juce::String (density)
                            + ", Rate " + juce::String (speed) + ", Depth " + juce::String (depth) + ": " + juce::String (got, 2) + " s");
                expectWithinAbsoluteError (got, decay, 0.1 * decay);
            }

        beginTest ("Tone is where the tail falls twice as fast");
        {
            auto s = plain (6.0, 0.2, 0.6f, 0.8f);
            s.tone = { 2000.0 };
            auto r = make (s);
            const auto out = play (*r, 5.0, rate, [] (double t, int) {
                auto x = 0.0;
                if (t < 0.5)
                    for (int i = -5; i <= 5; ++i)
                        x += 0.05 * std::sin (tau * (2000.0 + 13.0 * i) * t + i * i);
                return std::pair { static_cast<float> (x), static_cast<float> (x) };
            });
            expectWithinAbsoluteError (fallTime (out, 1.2, 1.0, 2.0), 3.0, 0.4);
        }
    }
};

class ExpanseWashTests : public juce::UnitTest
{
public:
    ExpanseWashTests() : UnitTest ("Expanse wash", "dsp") {}

    void runTest() override
    {
        beginTest ("at Density 1 a click becomes as dense as noise within 5 s, and the sides differ");
        {
            auto s = plain (20.0, 0.6, 0.6f, 1.0f);
            auto r = make (s);
            const auto out = play (*r, 8.0, rate, [] (double, int n) { const auto x = n == 0 ? 1.0f : 0.0f; return std::pair { x, x }; });

            // The share of samples beyond one deviation, against noise's
            // 0.3173 (Abel and Huang's echo density), in 50 ms spans.
            const auto density = [&] (double from) {
                auto sum = 0.0;
                for (int k = 0; k < 10; ++k)
                {
                    const auto a = from + 0.05 * k, sd = level (out.left, a, a + 0.05, rate);
                    auto beyond = 0;
                    for (auto i = static_cast<std::size_t> (a * rate); i < static_cast<std::size_t> ((a + 0.05) * rate); ++i)
                        beyond += static_cast<double> (std::abs (out.left[i])) > sd ? 1 : 0;
                    sum += beyond / (0.05 * rate) / 0.3173 / 10.0;
                }
                return sum;
            };
            logMessage ("echo density at 0.6, 1.2, 2, 3 and 4.5 s: " + juce::String (density (0.6), 2) + ", " + juce::String (density (1.2), 2) + ", "
                        + juce::String (density (2.0), 2) + ", " + juce::String (density (3.0), 2) + ", " + juce::String (density (4.5), 2));
            expectGreaterThan (density (4.5), 0.85);

            auto cross = 0.0, l = 0.0, q = 0.0;
            for (auto i = static_cast<std::size_t> (3.0 * rate); i < out.left.size(); ++i)
            {
                const auto a = static_cast<double> (out.left[i]), b = static_cast<double> (out.right[i]);
                cross += a * b, l += a * a, q += b * b;
            }
            logMessage ("the sides' correlation: " + juce::String (cross / std::sqrt (l * q), 2));
            expectLessThan (std::abs (cross / std::sqrt (l * q)), 0.5);
        }

        beginTest ("steady noise is within 12 dB from the shortest Delay to the longest");
        {
            auto least = 200.0, most = -200.0;
            for (const auto delay : { 0.05, 0.2, 0.6, 2.0 })
            {
                auto r = make (plain (20.0, delay, 0.6f, 0.8f));
                const auto l = both (play (*r, 24.0, rate, noiseFor (24.0)), 18.0, 24.0);
                logMessage ("Delay " + juce::String (delay) + " s: " + juce::String (l, 1) + " dB");
                least = std::min (least, l), most = std::max (most, l);
            }
            expectLessThan (most - least, 12.0);
        }

        beginTest ("full noise for 60 s at the longest Decay stays bounded, and dies after");
        {
            auto s = plain (120.0, 0.05, 1.0f, 1.0f);
            s.depth = 1.0f;
            auto r = make (s);
            Random noise { 3 };
            auto peak = 0.0f, during = 0.0f, after = 0.0f;
            for (int n = 0; n < static_cast<int> (110.0 * rate); ++n)
            {
                const auto x = n < static_cast<int> (60.0 * rate) ? static_cast<float> (noise.bipolar()) : 0.0f;
                const auto p = r->processParts (x, x);
                peak = std::max ({ peak, std::abs (p.left), std::abs (p.right) });
                if (n / static_cast<int> (rate) == 59) during = std::max (during, std::abs (p.left));
                if (n / static_cast<int> (rate) == 109) after = std::max (after, std::abs (p.left));
            }
            logMessage ("peak " + juce::String (peak, 2) + ", 50 s after the noise " + juce::String (db (after / during), 1) + " dB");
            expectLessThan (peak, 8.0f);
            expectLessThan (db (after / during), -20.0);
        }

        beginTest ("the soft limit isn't reached at the defaults by loud pink noise");
        {
            auto r = make ({});
            Pink left, right;
            for (int i = 0; i < 9999; ++i)
                right.next();
            auto tank = 0.0f;
            for (int n = 0; n < static_cast<int> (40.0 * rate); ++n)
            {
                r->processParts (0.35f * left.next(), 0.35f * right.next());
                tank = std::max (tank, r->tankLevel());
            }
            logMessage ("lines at most " + juce::String (tank, 2) + " of " + juce::String (liv::algorithms::expanse.limitKnee, 2));
            expectLessThan (tank, liv::algorithms::expanse.limitKnee);
        }
    }
};

class ExpanseControlTests : public juce::UnitTest
{
public:
    ExpanseControlTests() : UnitTest ("Expanse controls", "dsp") {}

    void runTest() override
    {
        beginTest ("moving a control makes no click");
        {
            using Change = void (*) (ExpanseSettings&);
            const std::pair<const char*, Change> changes[] {
                { "Delay", [] (ExpanseSettings& s) { s.delay = { 1.1 }; } },
                { "Warp", [] (ExpanseSettings& s) { s.warp = 1.0f; } },
                { "Density", [] (ExpanseSettings& s) { s.density = 0.1f; } },
                { "Rate", [] (ExpanseSettings& s) { s.rate = { 5.0 }; } },
                { "Depth", [] (ExpanseSettings& s) { s.depth = 1.0f; } },
                { "Width", [] (ExpanseSettings& s) { s.width = 0.2f; } },
                { "Tone", [] (ExpanseSettings& s) { s.tone = { 1500.0 }; } },
                { "Low cut", [] (ExpanseSettings& s) { s.lowCut = { 200.0 }; } },
                { "Decay", [] (ExpanseSettings& s) { s.decayTime = { 3.0 }; } },
            };
            for (const auto& [name, change] : changes)
            {
                auto s = plain (8.0, 0.4, 0.5f, 0.6f);
                auto r = make (s);
                Biquad first, second;
                first.set (biquad::highpass ({ 3000.0 }, rate));
                second.set (biquad::highpass ({ 3000.0 }, rate));
                auto loudest = 0.0, above = 0.0;
                for (int n = 0; n < static_cast<int> (6.0 * rate); ++n)
                {
                    if (n == static_cast<int> (4.0 * rate))
                    {
                        change (s);
                        r->set (s);
                    }
                    // Eased in, so that no onset goes round the lines.
                    const auto x = static_cast<float> (0.3 * std::min (1.0, n / (0.2 * rate)) * std::sin (tau * 220.0 * n / rate));
                    const auto y = static_cast<double> (r->processParts (x, x).left);
                    const auto high = std::abs (second.process (first.process (y)));
                    if (n > static_cast<int> (3.0 * rate))
                    {
                        loudest = std::max (loudest, std::abs (y));
                        above = std::max (above, high);
                    }
                }
                expectLessThan (db (above / loudest), -60.0, name);
            }
        }

        beginTest ("the block size changes nothing, and a reset forgets everything");
        {
            auto a = make ({}), b = make ({}), fresh = make ({});
            Pink noise;
            std::vector<float> x;
            for (int n = 0; n < 4 * 48000; ++n)
                x.push_back (noise.next());
            auto same = true;
            for (const auto v : x)
            {
                b->set ({});   // as in blocks of one sample
                same = same && juce::exactlyEqual (a->processParts (v, -v).left, b->processParts (v, -v).left);
            }
            expect (same);

            a->reset();
            same = true;
            for (const auto v : x)
            {
                const auto p = a->processParts (v, v), q = fresh->processParts (v, v);
                same = same && juce::exactlyEqual (p.left, q.left) && juce::exactlyEqual (p.right, q.right);
            }
            expect (same, "after a reset it sounds like a new one");
        }

        beginTest ("Width 0 gives both sides the same");
        {
            ExpanseSettings s;
            s.width = 0.0f;
            auto r = make (s);
            const auto out = play (*r, 2.0, rate, noiseFor (0.1));
            auto difference = 0.0f;
            for (std::size_t i = 0; i < out.left.size(); ++i)
                difference = std::max (difference, std::abs (out.left[i] - out.right[i]));
            expectLessThan (difference, 1.0e-6f);
        }

        beginTest ("no NaN, denormal or growth over the ranges, at 44.1, 48, 96 and 192 kHz");
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const juce::ScopedNoDenormals noDenormals;
            Random random { 17 };
            const auto between = [&] (double a, double b) { return a + random.uniform() * (b - a); };
            const auto part = [&] { return static_cast<float> (random.uniform()); };
            auto r = make ({}, sampleRate);
            Pink noise;
            auto finite = true;
            auto peak = 0.0f;
            const auto block = static_cast<int> (0.15 * sampleRate);
            for (int i = 0; i < 60; ++i)
            {
                ExpanseSettings s;
                s.predelay = { between (0.0, 0.5) };
                s.decayTime = { between (1.0, 120.0) };
                s.delay = { between (0.05, 2.0) };
                s.warp = part();
                s.density = part();
                s.tone = { between (1000.0, 20000.0) };
                s.lowCut = { between (20.0, 500.0) };
                s.rate = { between (0.02, 5.0) };
                s.depth = part();
                s.width = part();
                r->set (s);
                for (int n = 0; n < block; ++n)
                {
                    const auto p = r->processParts (noise.next(), noise.next());
                    finite = finite && std::isfinite (p.left) && std::isfinite (p.right) && std::fpclassify (p.left) != FP_SUBNORMAL;
                    peak = std::max ({ peak, std::abs (p.left), std::abs (p.right) });
                }
            }
            expect (finite);
            expectLessThan (peak, 8.0f);
        }

        beginTest ("CPU time (a measure, not a check)");
        for (const auto sampleRate : { 48000.0, 192000.0 })
        {
            const juce::ScopedNoDenormals noDenormals;
            auto r = make ({}, sampleRate);
            Pink noise;
            std::vector<float> x;
            for (int n = 0; n < static_cast<int> (4.0 * sampleRate); ++n)
                x.push_back (0.3f * noise.next());
            auto sum = 0.0f;
            const auto start = std::chrono::steady_clock::now();
            for (const auto v : x)
                sum += r->processParts (v, v).left;
            const auto took = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
            logMessage (juce::String (sampleRate / 1000.0) + " kHz: " + juce::String (100.0 * took / 4.0, 2) + " % of a core (" + juce::String (sum, 1) + ")");
        }
    }
};

static TurningMatrixTests turningMatrixTests;
static ExpanseEchoTests expanseEchoTests;
static ExpanseWashTests expanseWashTests;
static ExpanseControlTests expanseControlTests;
