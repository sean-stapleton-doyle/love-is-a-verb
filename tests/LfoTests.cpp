#include "../Source/dsp/Lfo.h"

#include <juce_core/juce_core.h>

#include <cmath>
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
    }
};

static LfoTests lfoTests;
