#include "../Source/algorithms/Expanses.h"
#include "../Source/dsp/Expanse.h"
#include "Signals.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

// Tests for Expanse's styles (docs/algorithms-and-styles.md, "Tests").
// Category "dsp".

using namespace liv::units;
using namespace liv::dsp;
using namespace liv::testing;

namespace
{
    constexpr double rate = 48000.0;
    constexpr std::array styleNames { "Wide", "Gather", "Cluster", "Swell", "Twins", "Halo" };
    enum Style { wide, gather, cluster, swell, twins, halo };
    constexpr std::array everyStyle { wide, gather, cluster, swell, twins, halo };

    std::unique_ptr<ExpanseReverb> make (const ExpanseSettings& s, double sampleRate = rate)
    {
        auto r = std::make_unique<ExpanseReverb> (liv::algorithms::expanse, liv::algorithms::expanseStyles);
        r->set (s);
        r->prepare ({ sampleRate, 64 });
        return r;
    }

    // Without motion or colour.
    ExpanseSettings plain (Style style, float density = 0.8f, double delay = 0.6, double decay = 20.0, float warp = 0.6f)
    {
        ExpanseSettings s;
        s.style = style;
        s.density = density;
        s.delay = { delay };
        s.decayTime = { decay };
        s.warp = warp;
        s.depth = 0.0f;
        s.tone = { 20000.0 };
        s.lowCut = { 20.0 };
        return s;
    }

    // A click 10 ms in.
    constexpr double clickAt = 0.01;
    std::pair<float, float> click (double, int n)
    {
        const auto x = n == static_cast<int> (clickAt * rate) ? 1.0f : 0.0f;
        return { x, x };
    }

    double both (const Stereo& x, double from, double to, double sampleRate = rate)
    {
        return db (std::hypot (level (x.left, from, to, sampleRate), level (x.right, from, to, sampleRate)));
    }

    // The share of samples beyond one deviation against noise's (Abel and
    // Huang's echo density), in 50 ms spans over 100 ms.
    double density (const Stereo& out, double from)
    {
        auto sum = 0.0;
        for (int k = 0; k < 2; ++k)
        {
            const auto a = clickAt + from + 0.05 * k, sd = level (out.left, a, a + 0.05, rate);
            auto beyond = 0;
            for (auto i = static_cast<std::size_t> (a * rate); i < static_cast<std::size_t> ((a + 0.05) * rate); ++i)
                beyond += static_cast<double> (std::abs (out.left[i])) > sd ? 1 : 0;
            sum += beyond / (0.05 * rate) / 0.3173 / 2.0;
        }
        return sum;
    }

    std::function<std::pair<float, float> (double, int)> pinkFor (double seconds, float loud = 0.4f)
    {
        return [seconds, loud, a = Pink {}, b = Pink {}, skipped = false] (double t, int) mutable {
            if (! skipped)
                for (int i = 0; i < 5000; ++i)
                    b.next();
            skipped = true;
            return t < seconds ? std::pair { loud * a.next(), loud * b.next() } : std::pair { 0.0f, 0.0f };
        };
    }
}

class ExpanseStyleTests : public juce::UnitTest
{
public:
    ExpanseStyleTests() : UnitTest ("Expanse styles", "dsp") {}

    void runTest() override
    {
        std::vector<Stereo> clicks;
        for (const auto style : everyStyle)
        {
            ExpanseSettings s;
            s.style = style;
            auto r = make (s);
            clicks.push_back (play (*r, 6.0, rate, click));
            juce::String line = juce::String (styleNames[style]) + ": density at 0.4, 0.7, 1.3, 2, 3 and 5 s:";
            for (const auto t : { 0.4, 0.7, 1.3, 2.0, 3.0, 5.0 })
                line += " " + juce::String (density (clicks.back(), t), 2);
            logMessage (line);
        }

        beginTest ("Gather starts sparser than Wide and gets as dense as noise");
        expectLessThan (density (clicks[gather], 0.7), 0.5 * density (clicks[wide], 0.7));
        expectGreaterThan (density (clicks[gather], 5.0), 0.85);

        beginTest ("Cluster is at least twice as dense as Wide at first");
        expectGreaterThan (density (clicks[cluster], 0.4), 2.0 * density (clicks[wide], 0.4));

        beginTest ("each style is within 3 dB of Wide");
        {
            auto reference = 0.0;
            for (const auto style : everyStyle)
            {
                ExpanseSettings s;
                s.style = style;
                auto r = make (s);
                const auto steady = both (play (*r, 24.0, rate, pinkFor (24.0)), 16.0, 24.0);
                if (style == wide)
                    reference = steady;
                logMessage (juce::String (styleNames[style]) + ": " + juce::String (steady - reference, 2) + " dB, lines at most " + juce::String (r->tankLevel(), 2));
                expectWithinAbsoluteError (steady, reference, 3.0, styleNames[style]);
            }
        }

        beginTest ("the soft limit isn't reached at the defaults by loud pink noise");
        for (const auto style : everyStyle)
        {
            ExpanseSettings s;
            s.style = style;
            auto r = make (s);
            Pink left, right;
            for (int i = 0; i < 9999; ++i)
                right.next();
            auto tank = 0.0f;
            for (int n = 0; n < static_cast<int> (30.0 * rate); ++n)
            {
                r->processParts (0.35f * left.next(), 0.35f * right.next());
                tank = std::max (tank, r->tankLevel());
            }
            logMessage (juce::String (styleNames[style]) + ": lines at most " + juce::String (tank, 2));
            expectLessThan (tank, liv::algorithms::expanse.limitKnee, styleNames[style]);
        }

        beginTest ("the tail falls 60 dB in Decay, within 10%");
        for (const auto style : everyStyle)
            for (const auto& [decay, delay, warp, dense] : { std::tuple { 1.0, 0.05, 0.5f, 1.0f }, { 20.0, 0.6, 0.6f, 0.8f }, { 120.0, 0.1, 1.0f, 1.0f } })
            {
                auto r = make (plain (style, dense, delay, decay, warp));
                const auto span = delay * std::ceil (std::max (0.25, 0.1 * std::min (decay, 30.0)) / delay);
                const auto apart = delay * std::ceil (std::min (decay * 0.4, 16.0) / delay);
                // Halo's reverb first gathers, for a time that goes with its own Decay.
                const auto start = 0.4 + 7.0 * delay + (style == halo ? 0.15 * decay : 0.0);
                const auto out = play (*r, start + apart + span + 0.1, rate, pinkFor (0.3));
                const auto got = 60.0 * apart / (both (out, start, start + span) - both (out, start + apart, start + apart + span));
                logMessage (juce::String (styleNames[style]) + ", Decay " + juce::String (decay) + ": " + juce::String (got, 2) + " s");
                expectWithinAbsoluteError (got, decay, 0.1 * decay, styleNames[style]);
            }

        beginTest ("no NaN, denormal or growth over the ranges while styles change, at 44.1, 48, 96 and 192 kHz");
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const juce::ScopedNoDenormals noDenormals;
            Random random { 23 };
            const auto between = [&] (double a, double b) { return a + random.uniform() * (b - a); };
            const auto part = [&] { return static_cast<float> (random.uniform()); };
            auto r = make ({}, sampleRate);
            Pink noise;
            auto finite = true;
            auto peak = 0.0f;
            for (int i = 0; i < 90; ++i)
            {
                ExpanseSettings s;
                s.style = static_cast<int> (random.uniform() * 6.0);
                s.decayTime = { between (1.0, 120.0) };
                s.delay = { between (0.05, 2.0) };
                s.warp = part();
                s.density = part();
                s.tone = { between (1000.0, 20000.0) };
                s.lowCut = { between (20.0, 500.0) };
                s.rate = { between (0.02, 5.0) };
                s.depth = part();
                r->set (s);
                for (int n = 0; n < static_cast<int> (between (0.01, 0.2) * sampleRate); ++n)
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
        for (const auto style : everyStyle)
            for (const auto sampleRate : { 48000.0, 192000.0 })
            {
                const juce::ScopedNoDenormals noDenormals;
                ExpanseSettings s;
                s.style = style;
                auto r = make (s, sampleRate);
                Pink noise;
                std::vector<float> x;
                for (int n = 0; n < static_cast<int> (2.0 * sampleRate); ++n)
                    x.push_back (0.3f * noise.next());
                auto sink = 0.0f;
                const auto from = std::chrono::steady_clock::now();
                for (const auto v : x)
                    sink += r->processParts (v, v).left;
                const auto took = std::chrono::duration<double> (std::chrono::steady_clock::now() - from).count();
                logMessage (juce::String (styleNames[style]) + " at " + juce::String (sampleRate / 1000.0) + " kHz: " + juce::String (50.0 * took, 2) + " % of a core"
                            + (juce::exactlyEqual (sink, 12345.0f) ? "!" : ""));
            }
    }
};

class ExpanseSwellAndTwinsTests : public juce::UnitTest
{
public:
    ExpanseSwellAndTwinsTests() : UnitTest ("Expanse swell and twins", "dsp") {}

    void runTest() override
    {
        beginTest ("Swell is loudest 2.5 to 4 Delays after a click, and quiet in the first Delay");
        for (const auto delay : { 0.3, 0.6, 1.2 })
        {
            auto r = make (plain (swell, 0.8f, delay));
            const auto out = play (*r, 8.0 * delay, rate, click);
            auto loudest = -200.0, at = 0.0;
            for (auto t = clickAt; t < 7.5 * delay; t += 0.05)
                if (const auto l = both (out, t, t + 0.1); l > loudest)
                    loudest = l, at = t - clickAt;
            const auto early = both (out, clickAt, clickAt + delay);
            logMessage ("Delay " + juce::String (delay) + ": loudest at " + juce::String (at, 2) + " s; the first Delay " + juce::String (early - loudest, 1) + " dB");
            expectGreaterOrEqual (at, 2.5 * delay - 0.05);
            expectLessOrEqual (at, 4.0 * delay);
            expectLessThan (early, loudest - 20.0);
        }

        beginTest ("Twins comes in pairs, 3/8 of a Delay apart, the second 2 dB down");
        for (const auto delay : { 0.2, 0.6, 2.0 })
        {
            auto r = make (plain (twins, 0.0f, delay));
            const auto out = play (*r, 3.6 * delay, rate, click);
            for (int k = 1; k <= 2; ++k)
            {
                const auto peakNear = [&] (double t) {
                    auto best = 0.0f;
                    auto where = 0.0;
                    for (auto i = static_cast<std::size_t> ((t - 0.02) * rate); i < static_cast<std::size_t> ((t + 0.02) * rate); ++i)
                        if (std::abs (out.left[i]) > best)
                            best = std::abs (out.left[i]), where = static_cast<double> (i) / rate;
                    return std::pair { static_cast<double> (best), where };
                };
                const auto [a, first] = peakNear (clickAt + k * delay);
                const auto [b, second] = peakNear (clickAt + (k + 0.375) * delay);
                expectWithinAbsoluteError (second - first, 0.375 * delay, 0.001);
                expectWithinAbsoluteError (db (b / a), -2.0, 0.5);
            }
        }
    }
};

class ExpanseHaloTests : public juce::UnitTest
{
public:
    ExpanseHaloTests() : UnitTest ("Expanse halo", "dsp") {}

    void runTest() override
    {
        // The click's echoes alone, then what lies between them.
        const auto echo = [] (const Stereo& x, int k) { return both (x, clickAt + 0.6 * k - 0.001, clickAt + 0.6 * k + 0.001) + 20.0 * std::log10 (std::sqrt (0.002)); };
        const auto between = [] (const Stereo& x, int k) { return both (x, clickAt + 0.6 * k + 0.05, clickAt + 0.6 * k + 0.58) + 20.0 * std::log10 (std::sqrt (0.53)); };

        beginTest ("the echoes are the same at every Density, with no reverb at 0");
        {
            auto r = make (plain (halo, 0.0f));
            const auto dry = play (*r, 6.0, rate, click);
            for (int k = 1; k <= 8; ++k)
            {
                expectLessThan (between (dry, k), echo (dry, k) - 60.0);
                if (k > 1)
                    expectWithinAbsoluteError (echo (dry, k) - echo (dry, k - 1), -1.8, 0.1);
            }
            for (const auto dense : { 0.25f, 0.5f, 1.0f })
            {
                auto wet = make (plain (halo, dense));
                const auto out = play (*wet, 6.0, rate, click);
                juce::String line = "Density " + juce::String (dense) + ": reverb against the echo";
                auto least = 200.0, most = -200.0;
                for (int k = 1; k <= 8; ++k)
                {
                    const auto balance = between (out, k) - echo (dry, k);
                    line += " " + juce::String (balance, 1);
                    least = std::min (least, balance), most = std::max (most, balance);

                    // The echo's own sample, on top of the reverb.
                    const auto i = static_cast<std::size_t> (std::lround ((clickAt + 0.6 * k) * rate));
                    const auto near = static_cast<double> (std::abs (out.left[i])), alone = static_cast<double> (std::abs (dry.left[i]));
                    expectWithinAbsoluteError (db (near / alone), 0.0, 1.0, "echo " + juce::String (k));
                }
                logMessage (line + " dB");
                expectLessThan (most - least, 3.0);
            }
        }
    }
};

class ExpanseStyleChangeTests : public juce::UnitTest
{
public:
    ExpanseStyleChangeTests() : UnitTest ("Expanse style changes", "dsp") {}

    void runTest() override
    {
        beginTest ("changing style makes no click");
        for (const auto from : everyStyle)
            for (const auto to : everyStyle)
            {
                if (from == to)
                    continue;
                auto s = plain (from, 0.6f, 0.4, 8.0, 0.5f);
                auto r = make (s);
                Biquad first, second;
                first.set (biquad::highpass ({ 3000.0 }, rate));
                second.set (biquad::highpass ({ 3000.0 }, rate));
                auto loudest = 0.0, above = 0.0;
                for (int n = 0; n < static_cast<int> (6.0 * rate); ++n)
                {
                    if (n == static_cast<int> (4.0 * rate))
                    {
                        s.style = to;
                        r->set (s);
                    }
                    const auto x = static_cast<float> (0.3 * std::min (1.0, n / (0.2 * rate)) * std::sin (tau * 220.0 * n / rate));
                    const auto y = static_cast<double> (r->processParts (x, x).left);
                    const auto high = std::abs (second.process (first.process (y)));
                    if (n > static_cast<int> (3.0 * rate))
                    {
                        loudest = std::max (loudest, std::abs (y));
                        above = std::max (above, high);
                    }
                }
                const auto got = db (above / loudest);
                logMessage (juce::String (styleNames[from]) + " to " + styleNames[to] + ": " + juce::String (got, 1) + " dB above 3 kHz");
                expectLessThan (got, -60.0, juce::String (styleNames[from]) + " to " + styleNames[to]);
            }

        beginTest ("the tail rings on through a change");
        for (const auto to : { gather, swell, twins })
        {
            auto s = plain (wide), changed = s;
            changed.style = to;
            auto stays = make (s), moves = make (s);
            auto a = 0.0, b = 0.0;
            auto noise = pinkFor (1.0);
            for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
            {
                if (n == static_cast<int> (2.0 * rate))
                    moves->set (changed);
                const auto [x, y] = noise (n / rate, n);
                const auto p = static_cast<double> (stays->processParts (x, y).left), q = static_cast<double> (moves->processParts (x, y).left);
                if (n > static_cast<int> (2.5 * rate))
                    a += p * p, b += q * q;
            }
            expectWithinAbsoluteError (10.0 * std::log10 (b / a), 0.0, 1.5, styleNames[to]);
        }

        beginTest ("after a change it sounds like one that started in the new style, once the old tail is gone");
        for (const auto to : everyStyle)
        {
            auto s = plain (to == halo ? wide : halo, 0.8f, 0.3, 1.0);
            auto r = make (s);
            for (int n = 0; n < 4800; ++n)
                r->processParts (0.5f, -0.5f);
            s.style = to;
            r->set (s);
            for (int n = 0; n < static_cast<int> (12.0 * rate); ++n)
                r->processParts (0.0f, 0.0f);
            auto fresh = make (s);
            const auto x = play (*r, 1.5, rate, click), y = play (*fresh, 1.5, rate, click);
            auto difference = 0.0f, most = 0.0f;
            for (std::size_t i = 0; i < x.left.size(); ++i)
            {
                difference = std::max (difference, std::abs (x.left[i] - y.left[i]));
                most = std::max (most, std::abs (y.left[i]));
            }
            expectLessThan (db (static_cast<double> (difference / most)), -60.0, styleNames[to]);
        }

        beginTest ("60 s of loud noise while styles change doesn't grow");
        {
            auto s = plain (wide, 1.0f, 0.1, 120.0, 1.0f);
            auto r = make (s);
            Random random { 5 };
            auto during = 0.0f, before = 0.0f, after = 0.0f;
            for (int n = 0; n < static_cast<int> (80.0 * rate); ++n)
            {
                if (n % 6000 == 0 && n < static_cast<int> (60.0 * rate))
                {
                    s.style = static_cast<int> (random.uniform() * 6.0);
                    r->set (s);
                }
                const auto x = n < static_cast<int> (60.0 * rate) ? static_cast<float> (random.bipolar()) : 0.0f;
                const auto p = r->processParts (x, x);
                during = std::max ({ during, std::abs (p.left), std::abs (p.right) });
                const auto second = n / static_cast<int> (rate);
                if (second == 61) before = std::max (before, std::abs (p.left));
                if (second == 79) after = std::max (after, std::abs (p.left));
            }
            logMessage ("peak " + juce::String (during, 2) + "; 18 s of silence later " + juce::String (db (static_cast<double> (after / before)), 1) + " dB");
            expectLessThan (during, 8.0f);
            expectLessThan (after, before);
        }
    }
};

static ExpanseStyleTests expanseStyleTests;
static ExpanseSwellAndTwinsTests expanseSwellAndTwinsTests;
static ExpanseHaloTests expanseHaloTests;
static ExpanseStyleChangeTests expanseStyleChangeTests;
