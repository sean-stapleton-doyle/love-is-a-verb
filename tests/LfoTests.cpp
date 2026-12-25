#include "../Source/dsp/Lfo.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

// Tests for the LFOs on their own (docs/lfos.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::dsp;

class LfoTests : public juce::UnitTest
{
public:
    LfoTests() : UnitTest ("LFO", "dsp") {}

    static std::vector<double> run (LfoShape shape, double rate, double step, int steps, std::uint64_t seed = 1)
    {
        Lfo lfo { seed };
        lfo.reset();
        std::vector<double> out;
        for (int n = 0; n < steps; ++n)
        {
            out.push_back (lfo.value (shape));
            lfo.advance ({ rate }, { step });
        }
        return out;
    }

    void runTest() override
    {
        const auto shapes = { LfoShape::sine, LfoShape::triangle, LfoShape::random };

        beginTest ("every shape starts from 0, stays within 1 and never jumps");
        for (const auto shape : shapes)
            for (const auto rate : { 0.01, 0.3, 2.0 })
            {
                const auto step = 0.001 / rate;   // a thousand steps a cycle
                const auto x = run (shape, rate, step, 50000);
                expectWithinAbsoluteError (x.front(), 0.0, 1.0e-12);
                auto steepest = 0.0, largest = 0.0;
                for (std::size_t n = 0; n < x.size(); ++n)
                {
                    largest = std::max (largest, std::abs (x[n]));
                    if (n > 0)
                        steepest = std::max (steepest, std::abs (x[n] - x[n - 1]));
                }
                expectLessOrEqual (largest, 1.0);
                expectGreaterThan (largest, 0.9);
                expectLessThan (steepest, 0.0065);
            }

        beginTest ("Sine and Triangle repeat at Rate, within 0.1%");
        for (const auto shape : { LfoShape::sine, LfoShape::triangle })
            for (const auto rate : { 0.01, 0.05, 2.0 })
            {
                const auto step = 1.0e-4 / rate;
                const auto x = run (shape, rate, step, 205000);
                auto first = 0.0, last = 0.0;
                auto crossings = 0;
                for (std::size_t n = 1; n < x.size(); ++n)
                    if (x[n - 1] < 0.0 && x[n] >= 0.0)
                    {
                        last = static_cast<double> (n) - x[n] / (x[n] - x[n - 1]);
                        if (crossings++ == 0)
                            first = last;
                    }
                const auto cycle = (last - first) / (crossings - 1) * step;
                expectWithinAbsoluteError (cycle * rate, 1.0, 0.001);
            }

        beginTest ("Random averages near 0, repeats with its seed and differs with another");
        {
            const auto x = run (LfoShape::random, 1.0, 0.1, 40000, 5), same = run (LfoShape::random, 1.0, 0.1, 40000, 5), other = run (LfoShape::random, 1.0, 0.1, 40000, 6);
            auto sum = 0.0, product = 0.0, power = 0.0;
            for (std::size_t n = 0; n < x.size(); ++n)
            {
                sum += x[n];
                product += x[n] * other[n];
                power += x[n] * x[n];
            }
            expect (x == same);
            expectLessThan (std::abs (sum / static_cast<double> (x.size())), 0.05);
            expectLessThan (std::abs (product / power), 0.1);
        }

        beginTest ("a new Target or Shape waits for the fade, and nothing jumps");
        {
            RoutedLfo lfo { 3 };
            LfoSettings s { { 2.0 }, LfoShape::sine, 1.0f, LfoTarget::tone };
            lfo.set (s);
            lfo.reset();
            constexpr Seconds step { 64.0 / 48000.0 };
            for (int n = 0; n < 94; ++n)   // to a quarter of a cycle: the top
                lfo.advance (step);
            expectWithinAbsoluteError (lfo.push(), 0.5f, 0.001f);
            s.target = LfoTarget::width;
            s.shape = LfoShape::random;
            lfo.set (s);
            auto last = lfo.push();
            auto ticks = 0;
            while (lfo.target() == LfoTarget::tone && ticks < 100)
            {
                lfo.advance (step);
                expectLessThan (std::abs (lfo.push() - last), 0.05f);
                last = lfo.push();
                ++ticks;
            }
            logMessage ("The target changes after " + juce::String (1000.0 * ticks * step.value, 1) + " ms");
            expectWithinAbsoluteError (ticks * step.value, 0.02, 0.002);
            expectWithinAbsoluteError (last, 0.0f, 1.0e-6f);
            expect (lfo.target() == LfoTarget::width);
        }

        songTests();
    }

    // A synced LFO, played by a host at 120 BPM in steps of 64 samples.
    static constexpr double stepSeconds = 64.0 / 48000.0, quartersPerStep = 2.0 * stepSeconds;

    static LfoSettings synced (LfoShape shape, double quarters)
    {
        return { { 2.0 / quarters }, shape, 1.0f, LfoTarget::tone, quarters };
    }

    static RoutedLfo started (const LfoSettings& s, std::uint64_t seed = 3)
    {
        RoutedLfo lfo { seed };
        lfo.set (s);
        lfo.reset();
        return lfo;
    }

    // Plays on from `from` quarters; returns the pushes.
    static std::vector<float> play (RoutedLfo& lfo, double from, int steps, bool playing = true)
    {
        std::vector<float> out;
        for (int n = 0; n < steps; ++n)
        {
            lfo.advance ({ stepSeconds }, { playing ? from + n * quartersPerStep : from, playing });
            out.push_back (lfo.push());
        }
        return out;
    }

    // The steepest step, the one from `last` included.
    static float steepest (float last, const std::vector<float>& x)
    {
        auto most = 0.0f;
        for (const auto v : x)
        {
            most = std::max (most, std::abs (v - last));
            last = v;
        }
        return most;
    }

    void songTests()
    {
        const auto shapes = { LfoShape::sine, LfoShape::triangle, LfoShape::random };
        constexpr auto settled = static_cast<std::size_t> (40);   // two 20 ms fades, and a few steps

        beginTest ("synced, the same bar gives the same value: from the song's start, after a jump and in a loop");
        for (const auto shape : shapes)
            for (const auto cycle : { 1.0, 6.0, 4.0 / 3.0, 32.0 })
            {
                constexpr auto barNine = 32.0;
                constexpr auto steps = 6000;   // four bars
                auto direct = started (synced (shape, cycle));
                const auto wanted = play (direct, barNine, steps);

                auto through = started (synced (shape, cycle));
                static_cast<void> (play (through, 0.0, static_cast<int> (std::lround (barNine / quartersPerStep))));
                const auto reached = play (through, barNine, steps);

                auto jumped = started (synced (shape, cycle));
                static_cast<void> (play (jumped, 3.3, 777));
                std::vector<std::vector<float>> passes { play (jumped, barNine, steps) };
                for (int k = 0; k < 2; ++k)
                    passes.push_back (play (jumped, barNine, steps));

                auto apart = 0.0f;
                for (std::size_t n = settled; n < wanted.size(); ++n)
                {
                    apart = std::max (apart, std::abs (reached[n] - wanted[n]));
                    for (const auto& pass : passes)
                        apart = std::max (apart, std::abs (pass[n] - wanted[n]));
                }
                expectLessThan (apart, 1.0e-5f);
                if (cycle < 32.0)   // half of a long Random cycle may hardly move
                    expectGreaterThan (*std::max_element (wanted.begin(), wanted.end()) - *std::min_element (wanted.begin(), wanted.end()), 0.02f);
            }

        beginTest ("a cycle lasts the note: Sine and Triangle are at 0 on it and at their top a quarter of the way");
        for (const auto shape : { LfoShape::sine, LfoShape::triangle })
        {
            auto lfo = started (synced (shape, 4.0));
            lfo.advance ({ stepSeconds }, { 36.0, true });
            expectWithinAbsoluteError (lfo.push(), 0.0f, 1.0e-6f);
            lfo = started (synced (shape, 4.0));
            lfo.advance ({ stepSeconds }, { 37.0, true });
            expectWithinAbsoluteError (lfo.push(), 0.5f, 1.0e-6f);
        }

        beginTest ("a jump, a start, a new note and a change to or from Free fade: nothing steps");
        for (const auto shape : shapes)
        {
            // 15 steps cross the whole fade; a cycle of 4 quarters adds little.
            constexpr auto most = 0.05f;
            auto lfo = started (synced (shape, 4.0));
            auto last = play (lfo, 0.0, 401).back();
            const auto go = [&] (double from, bool playing)
            {
                const auto x = play (lfo, from, 200, playing);
                expectLessThan (steepest (last, x), most);
                last = x.back();
            };
            go (41.7, true);                  // a jump
            go (42.0, false);                 // stopped
            go (17.2, true);                  // started elsewhere
            lfo.set (synced (shape, 6.0));    // a new note
            go (17.2 + 200 * quartersPerStep, true);
            auto unsynced = synced (shape, 6.0);
            unsynced.cycle = 0.0;
            lfo.set (unsynced);
            go (17.2 + 400 * quartersPerStep, true);
            lfo.set (synced (shape, 4.0));
            go (17.2 + 600 * quartersPerStep, true);
        }

        beginTest ("while the host is stopped it runs on");
        {
            auto lfo = started (synced (LfoShape::sine, 4.0));
            static_cast<void> (play (lfo, 0.0, 100));
            const auto on = play (lfo, 100 * quartersPerStep, 1500, false);
            const auto wanted = [] (int n) { return 0.5f * static_cast<float> (std::sin (0.5 * std::numbers::pi * n * quartersPerStep)); };
            for (int n = 0; n < 1500; n += 50)
                expectWithinAbsoluteError (on[static_cast<std::size_t> (n)], wanted (100 + n), 1.0e-4f);
        }

        beginTest ("synced Random averages near 0, uses its whole range, and differs between the two LFOs");
        {
            SongLfo one { 0x4C464F31 }, two { 0x4C464F32 };
            auto sum = 0.0, power = 0.0, product = 0.0, next = 0.0, most = 0.0, before = 0.0;
            constexpr auto cycles = 20000;
            for (int k = -cycles / 2; k < cycles / 2; ++k)
            {
                one.moveTo (k);
                two.moveTo (k);
                const auto a = one.value (LfoShape::random), b = two.value (LfoShape::random);
                expect (std::abs (a) <= 1.0 && juce::exactlyEqual (a, one.glideFrom()));
                sum += a, power += a * a, product += a * b, next += a * before;
                most = std::max (most, std::abs (a));
                before = a;
            }
            expectLessThan (std::abs (sum / cycles), 0.03);
            expectLessThan (std::abs (product / power), 0.05);
            expectLessThan (std::abs (next / power), 0.05);
            expectGreaterThan (most, 0.99);
        }
    }
};

static LfoTests lfoTests;
