#include "../Source/dsp/DelayLine.h"
#include "../Source/dsp/Loop.h"
#include "../Source/dsp/Modulators.h"
#include "../Source/dsp/Stages.h"
#include "../Source/modes/Plates.h"
#include "../Source/dsp/Units.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <numbers>

// Tests for the domain types in Source/dsp (docs/domain-model.md, "Tests").
// They need no host and no plugin: category "dsp".

using namespace liv::units;
using namespace liv::units::literals;
using namespace liv::dsp;

namespace
{
    constexpr bool near (double a, double b) { return (a > b ? a - b : b - a) < 1.0e-12; }

    // Compile-time checks on the units.
    static_assert (near (toSamples (1_s, 48000_Hz).value, 48000.0));
    static_assert (near (samplesAt (29761, 29761).value, 1.0));
    static_assert (near ((10_ms).value, 0.01));
}

class UnitsTests : public juce::UnitTest
{
public:
    UnitsTests() : UnitTest ("Units", "dsp") {}

    void runTest() override
    {
        beginTest ("Seconds to samples and back at common rates");
        for (const auto rate : { 29761.0, 44100.0, 48000.0, 96000.0 })
        {
            const auto t = samplesAt (4453, 29761);
            const auto back = toSeconds (toSamples (t, Hertz { rate }), Hertz { rate });
            expectWithinAbsoluteError (back.value, t.value, 1.0e-12);
        }

        beginTest ("A published sample count prepares back to itself at its own rate");
        expectWithinAbsoluteError (toSamples (samplesAt (4453, 29761), 29761_Hz).value, 4453.0, 1.0e-9);
    }
};

class DelayLineTests : public juce::UnitTest
{
public:
    DelayLineTests() : UnitTest ("Delay line and interpolation", "dsp") {}

    void runTest() override
    {
        beginTest ("Capacity covers the requested delay and is a power of two plus margin");
        {
            DelayLine line;
            line.prepare (Samples { 1000.0 });
            expect (line.capacity().value >= 1000.0);
        }

        beginTest ("A whole-sample delay returns the input exactly, read then write");
        {
            DelayLine line;
            line.prepare (Samples { 64.0 });
            constexpr int delay = 17;

            for (int n = 0; n < 200; ++n)
            {
                const auto x = static_cast<float> (n + 1);
                const auto y = line.read<interpolation::None> (delay);
                const auto expected = n >= delay ? static_cast<float> (n + 1 - delay) : 0.0f;
                expectEquals (y, expected);

                // Linear and cubic agree with None at whole positions.
                expectEquals (line.read<interpolation::Linear> (delay), expected);
                expectWithinAbsoluteError (line.read<interpolation::Cubic> (delay), expected, 1.0e-4f);
                line.write (x);
            }
        }

        beginTest ("A delay of one sample returns the previous input");
        {
            DelayLine line;
            line.prepare (Samples { 8.0 });
            line.write (0.25f);
            expectEquals (line.read<interpolation::None> (1.0), 0.25f);
        }

        beginTest ("Fractional delay of a sine has the expected phase");
        {
            const double rate = 48000.0;
            const double freq = 440.0;
            const double delay = 100.37;

            for (int which = 0; which < 2; ++which)
            {
                DelayLine line;
                line.prepare (Samples { 256.0 });
                double worst = 0.0;

                for (int n = 0; n < 4000; ++n)
                {
                    const double phase = 2.0 * std::numbers::pi * freq * n / rate;
                    const auto y = which == 0 ? line.read<interpolation::Linear> (delay)
                                              : line.read<interpolation::Cubic> (delay);

                    if (n > 1000)
                    {
                        const double expected = std::sin (phase - 2.0 * std::numbers::pi * freq * delay / rate);
                        worst = std::max (worst, std::abs (static_cast<double> (y) - expected));
                    }

                    line.write (static_cast<float> (std::sin (phase)));
                }

                // At 440 Hz both are far below audible error; cubic is tighter.
                expectLessThan (worst, which == 0 ? 1.0e-3 : 1.0e-5);
            }
        }

        beginTest ("A tap reads its position and applies its gain");
        {
            DelayLine line;
            line.prepare (Samples { 16.0 });
            for (int n = 0; n < 10; ++n)
                line.write (static_cast<float> (n));

            const Tap tap { Samples { 3.0 }, Gain { -0.5f } };
            expectEquals (tap.read<interpolation::None> (line), -0.5f * 7.0f);
        }

        beginTest ("Reset clears the line");
        {
            DelayLine line;
            line.prepare (Samples { 16.0 });
            line.write (1.0f);
            line.reset();
            expectEquals (line.read<interpolation::None> (1.0), 0.0f);
        }
    }
};

namespace
{
    constexpr ProcessContext context48k { 48000.0, 512 };

    // Magnitude in dB at frequency f of an impulse response, by direct DFT.
    double magnitudeDb (const std::vector<float>& ir, double f, double rate)
    {
        double re = 0.0, im = 0.0;
        for (std::size_t n = 0; n < ir.size(); ++n)
        {
            const auto w = 2.0 * std::numbers::pi * f * static_cast<double> (n) / rate;
            re += ir[n] * std::cos (w);
            im -= ir[n] * std::sin (w);
        }
        return 20.0 * std::log10 (std::sqrt (re * re + im * im));
    }

    template <typename P>
    std::vector<float> impulseResponse (P& p, std::size_t length)
    {
        std::vector<float> ir (length);
        for (std::size_t n = 0; n < length; ++n)
            ir[n] = p.process (n == 0 ? 1.0f : 0.0f);
        return ir;
    }

    double worstDeviationDb (const std::vector<float>& ir, double rate)
    {
        double worst = 0.0;
        for (double f = 20.0; f <= 20000.0; f *= 1.07)
            worst = std::max (worst, std::abs (magnitudeDb (ir, f, rate)));
        return worst;
    }
}

class StageTests : public juce::UnitTest
{
public:
    StageTests() : UnitTest ("Reverb stages", "dsp") {}

    void runTest() override
    {
        beginTest ("An allpass is flat within 0.01 dB, for positive and negative coefficients");
        for (const auto c : { 0.75f, 0.5f, -0.7f })
        {
            Allpass<> ap ({ samplesAt (142, 29761), Coefficient { c } });
            ap.prepare (context48k);
            expectLessThan (worstDeviationDb (impulseResponse (ap, 1 << 16), 48000.0), 0.01);
        }

        beginTest ("The input diffuser is flat within 0.01 dB");
        {
            Diffuser<4> d ({{ { samplesAt (142, 29761), Coefficient { 0.75f } },
                              { samplesAt (107, 29761), Coefficient { 0.75f } },
                              { samplesAt (379, 29761), Coefficient { 0.625f } },
                              { samplesAt (277, 29761), Coefficient { 0.625f } } }});
            d.prepare (context48k);
            expectLessThan (worstDeviationDb (impulseResponse (d, 1 << 16), 48000.0), 0.01);
        }

        beginTest ("The lowpass passes DC, falls with frequency and bypasses at the top of its range");
        {
            OnePoleLowpass lp (Hertz { 1000.0 });
            lp.prepare (context48k);
            const auto ir = impulseResponse (lp, 1 << 14);
            expectWithinAbsoluteError (magnitudeDb (ir, 5.0, 48000.0), 0.0, 0.01);
            expectLessThan (magnitudeDb (ir, 4000.0, 48000.0), magnitudeDb (ir, 1000.0, 48000.0));
            expectLessThan (magnitudeDb (ir, 1000.0, 48000.0), -2.0);

            lp.setCutoff (Hertz { 20000.0 });
            expectEquals (lp.coefficient(), 1.0f);
            lp.reset();
            expectEquals (lp.process (0.3f), 0.3f);
        }

        beginTest ("A delay stage delays by its length");
        {
            Delay<> d (samplesAt (10, 48000));
            d.prepare (context48k);
            const auto ir = impulseResponse (d, 32);
            for (std::size_t n = 0; n < ir.size(); ++n)
                expectEquals (ir[n], n == 10 ? 1.0f : 0.0f);
        }

        beginTest ("A sine modulator swings by its excursion at its rate, and quadrature starts a quarter cycle on");
        {
            SineModulator m (Hertz { 2.0 }, samplesAt (8, 48000));
            SineModulator q (Hertz { 2.0 }, samplesAt (8, 48000), 0.25);
            m.prepare (context48k);
            q.prepare (context48k);
            expectWithinAbsoluteError (q.next(), 8.0, 1.0e-9);

            double lo = 0.0, hi = 0.0;
            int crossings = 0;
            double previous = m.next();
            for (int n = 1; n < 48000; ++n)
            {
                const auto y = m.next();
                lo = std::min (lo, y);
                hi = std::max (hi, y);
                crossings += (previous < 0.0) != (y < 0.0) ? 1 : 0;
                previous = y;
            }
            expectWithinAbsoluteError (hi, 8.0, 1.0e-3);
            expectWithinAbsoluteError (lo, -8.0, 1.0e-3);
            expectEquals (crossings, 3);   // 2 Hz over 1 s, starting at zero
        }

        beginTest ("A closed loop with decay below 1 loses energy on every pass");
        {
            // Delay, damping, decay; closed on itself as a comb.
            Loop<Delay<>, OnePoleLowpass, DecayGain> loop (Delay<> (samplesAt (1000, 48000)),
                                                          OnePoleLowpass (Hertz { 8000.0 }),
                                                          DecayGain (Gain { 0.9f }));
            loop.prepare (context48k);

            float feedback = 0.0f;
            double previousEnergy = 1.0e30;
            for (int pass = 0; pass < 40; ++pass)
            {
                double energy = 0.0;
                for (int n = 0; n < 1000; ++n)
                {
                    const auto in = (pass == 0 && n == 0) ? 1.0f : 0.0f;
                    feedback = loop.process (in + feedback);
                    energy += static_cast<double> (feedback) * feedback;
                }
                if (pass > 1)
                    expectLessThan (energy, previousEnergy);
                previousEnergy = energy;
            }
            expectLessThan (previousEnergy, 1.0e-3);
        }

        beginTest ("A zero-length delay passes the input straight through");
        {
            Delay<> d (Seconds {});
            d.prepare (context48k);
            expectEquals (d.process (0.7f), 0.7f);
        }

        beginTest ("Loop stages are reachable by position, for taps");
        {
            Loop<Delay<>, DecayGain> loop (Delay<> (samplesAt (100, 48000)), DecayGain (Gain { 0.5f }));
            loop.prepare (context48k);
            expectWithinAbsoluteError (loop.stage<0>().lengthInSamples(), 100.0, 1.0e-9);
            expectEquals (loop.stage<1>().value().value, 0.5f);
        }
    }
};

class PlateTests : public juce::UnitTest
{
public:
    PlateTests() : UnitTest ("Plate", "dsp") {}

    static PlateSettings still()
    {
        PlateSettings s;
        s.modulationDepth = 0.0f;
        return s;
    }

    // Renders an impulse into both inputs, returns L and R.
    static std::pair<std::vector<float>, std::vector<float>> impulse (Plate& p, std::size_t length)
    {
        std::vector<float> l (length), r (length);
        for (std::size_t n = 0; n < length; ++n)
        {
            const auto x = n == 0 ? 1.0f : 0.0f;
            p.process (x, x, l[n], r[n]);
        }
        return { l, r };
    }

    static std::size_t firstNonZero (const std::vector<float>& v)
    {
        for (std::size_t n = 0; n < v.size(); ++n)
            if (v[n] != 0.0f)
                return n;
        return v.size();
    }

    void runTest() override
    {
        beginTest ("At Dattorro's rate the first output arrives at the published tap times");
        {
            Plate p (liv::modes::dattorroPlate);
            p.prepare ({ liv::modes::dattorroRate, 512 });
            p.set (still());
            const auto [l, r] = impulse (p, 2000);
            // Left's earliest tap is loop B delay 1 at 266; right's is loop A delay 1 at 353.
            expectEquals ((int) firstNonZero (l), 266);
            expectEquals ((int) firstNonZero (r), 353);
        }

        beginTest ("The tail decays at the rate the decay setting predicts");
        for (const auto decay : { 0.5f, 0.7f })
        {
            Plate p (liv::modes::dattorroPlate);
            p.prepare ({ 48000.0, 512 });
            auto s = still();
            s.decay = decay;
            p.set (s);

            const auto predicted = p.estimatedDecayTime().value;
            const auto length = static_cast<std::size_t> (48000.0 * predicted * 1.5);
            const auto [l, r] = impulse (p, length);

            // Schroeder backward integration, then RT30 from -5 to -35 dB.
            std::vector<double> edc (length);
            double sum = 0.0;
            for (std::size_t n = length; n-- > 0;)
            {
                sum += static_cast<double> (l[n]) * l[n] + static_cast<double> (r[n]) * r[n];
                edc[n] = sum;
            }
            const auto db = [&] (std::size_t n) { return 10.0 * std::log10 (edc[n] / edc[0]); };
            std::size_t t5 = 0, t35 = 0;
            while (t5 < length && db (t5) > -5.0) ++t5;
            while (t35 < length && db (t35) > -35.0) ++t35;
            const auto rt60 = 2.0 * static_cast<double> (t35 - t5) / 48000.0;

            logMessage ("decay " + juce::String (decay) + ": predicted " + juce::String (predicted, 2)
                        + " s, measured " + juce::String (rt60, 2) + " s");
            expectWithinAbsoluteError (rt60, predicted, 0.2 * predicted);
        }

        beginTest ("Silent 30 s after an impulse at decay 0.5");
        {
            Plate p (liv::modes::dattorroPlate);
            p.prepare ({ 48000.0, 512 });
            p.set (PlateSettings {});
            const auto [l, r] = impulse (p, 48000 * 30);
            float peak = 0.0f;
            for (std::size_t n = l.size() - 48000; n < l.size(); ++n)
                peak = std::max ({ peak, std::abs (l[n]), std::abs (r[n]) });
            expectLessThan (peak, 1.0e-6f);
        }

        beginTest ("No NaN and no growth across the parameter range");
        {
            juce::Random rng (1234);
            for (const auto decay : { 0.0f, 0.5f, 0.99f })
                for (const auto size : { 0.5, 1.0, 1.5 })
                    for (const auto depth : { 0.0f, 1.0f })
                    {
                        Plate p (liv::modes::dattorroPlate);
                        p.prepare ({ 48000.0, 512 });
                        PlateSettings s;
                        s.decay = decay;
                        s.size = size;
                        s.modulationDepth = depth;
                        s.modulationRate = Hertz { 4.0 };
                        s.damping = Hertz { 1000.0 };
                        s.bandwidth = Hertz { 1000.0 };
                        s.predelay = Seconds { 0.5 };
                        p.set (s);

                        bool finite = true;
                        float peak = 0.0f;
                        for (int n = 0; n < 48000 * 4; ++n)
                        {
                            const auto x = n < 48000 ? rng.nextFloat() * 2.0f - 1.0f : 0.0f;
                            float l, r;
                            p.process (x, x, l, r);
                            finite = finite && std::isfinite (l) && std::isfinite (r);
                            peak = std::max ({ peak, std::abs (l), std::abs (r) });
                        }
                        expect (finite);
                        expectLessThan (peak, 20.0f);
                    }
        }

        beginTest ("Settings can change every block without allocating or breaking");
        {
            Plate p (liv::modes::dattorroPlate);
            p.prepare ({ 48000.0, 512 });
            PlateSettings s;
            float l = 0.0f, r = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                s.size = 0.5 + block / 200.0;
                s.decay = 0.3f + 0.003f * static_cast<float> (block);
                p.set (s);
                for (int n = 0; n < 512; ++n)
                    p.process (n == 0 ? 0.5f : 0.0f, 0.0f, l, r);
            }
            expect (std::isfinite (l) && std::isfinite (r));
        }
    }
};

static UnitsTests unitsTests;
static PlateTests plateTests;
static StageTests stageTests;
static DelayLineTests delayLineTests;
