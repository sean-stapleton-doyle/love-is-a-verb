#include "../Source/dsp/LineMotion.h"
#include "../Source/algorithms/Ambients.h"
#include "../Source/algorithms/Expanses.h"

#include <juce_core/juce_core.h>

#include <cmath>

// Tests for the delay lines' motion (docs/lfos.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::dsp;

class LineMotionTests : public juce::UnitTest
{
public:
    LineMotionTests() : UnitTest ("Line motion", "dsp") {}

    void runTest() override
    {
        const auto make = [] (double rate, float depth)
        {
            LineMotion<fdnLines> m (liv::algorithms::ambientSpace.speeds, liv::algorithms::ambientSpace.excursion);
            m.set ({ rate }, depth);
            m.reset();
            return m;
        };
        constexpr Seconds step { 0.001 };

        beginTest ("Rate is the lines' average speed, and no two are equal");
        for (const auto* speeds : { &liv::algorithms::ambientSpace.speeds, &liv::algorithms::expanseWide.speeds })
        {
            const LineMotion<fdnLines> m (*speeds, { 0.008 });
            auto sum = 0.0;
            for (std::size_t i = 0; i < fdnLines; ++i)
            {
                sum += m.ratio (i);
                for (std::size_t j = 0; j < i; ++j)
                    expectGreaterThan (std::abs (m.ratio (i) - m.ratio (j)), 0.01);
            }
            expectWithinAbsoluteError (sum / fdnLines, 1.0, 1.0e-12);
        }

        beginTest ("no line moves faster than the largest bend, or further than its room");
        for (const auto rate : { 0.02, 0.167, 1.0, 5.0 })
        {
            auto m = make (rate, 1.0f);
            m.setRoom (3, { 0.0015 });
            auto fastest = 0.0, furthest = 0.0;
            std::array<double, fdnLines> last {};
            for (std::size_t i = 0; i < fdnLines; ++i)
                last[i] = m.offset (i).value;
            for (int n = 0; n < 60000; ++n)
            {
                m.advance (step, 0.02);
                for (std::size_t i = 0; i < fdnLines; ++i)
                {
                    const auto x = m.offset (i).value;
                    fastest = std::max (fastest, std::abs (x - last[i]) / step.value);
                    furthest = std::max (furthest, std::abs (x));
                    last[i] = x;
                    if (i == 3)
                        expectLessOrEqual (std::abs (x), 0.0015);
                }
            }
            logMessage ("Rate " + juce::String (rate) + " Hz: up to " + juce::String (1000.0 * furthest, 2) + " ms, bending by " + juce::String (100.0 * fastest, 2) + " %");
            expectLessOrEqual (fastest, 1.0001 * largestBend);
            expectLessOrEqual (furthest, 0.008);
            if (rate >= 1.0)
                expectGreaterThan (fastest, 0.95 * largestBend);
        }

        beginTest ("turning Rate or Depth adds no more than the largest bend again");
        {
            auto m = make (0.02, 0.0f);
            auto fastest = 0.0;
            std::array<double, fdnLines> last {};
            for (int n = 0; n < 12000; ++n)
            {
                if (n % 1500 == 0)
                    m.set ({ n % 4500 == 0 ? 5.0 : 0.02 }, n % 3000 == 0 ? 1.0f : 0.0f);
                m.advance (step, 0.02);
                for (std::size_t i = 0; i < fdnLines; ++i)
                {
                    const auto x = m.offset (i).value;
                    fastest = std::max (fastest, std::abs (x - last[i]) / step.value);
                    last[i] = x;
                }
            }
            logMessage ("Turning both: bending by up to " + juce::String (100.0 * fastest, 2) + " %");
            expectLessThan (fastest, 2.0 * largestBend);
        }

        beginTest ("at Depth 0 nothing moves");
        {
            auto m = make (5.0, 0.0f);
            for (int n = 0; n < 1000; ++n)
            {
                m.advance (step, 0.02);
                for (std::size_t i = 0; i < fdnLines; ++i)
                    expect (juce::exactlyEqual (m.offset (i).value, 0.0));
            }
        }
    }
};

static LineMotionTests lineMotionTests;
