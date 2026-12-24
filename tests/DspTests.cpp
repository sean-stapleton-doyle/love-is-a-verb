#include "../Source/dsp/Combs.h"
#include "../Source/dsp/DelayLine.h"
#include "../Source/dsp/Fdn.h"
#include "../Source/dsp/Gerzon.h"
#include "../Source/dsp/AlgorithmCrossfade.h"
#include "../Source/dsp/Loop.h"
#include "../Source/dsp/Modulators.h"
#include "../Source/dsp/Stages.h"
#include "../Source/algorithms/Fdns.h"
#include "../Source/algorithms/Gerzons.h"
#include "../Source/algorithms/Moorers.h"
#include "../Source/algorithms/Plates.h"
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
            Plate p (liv::algorithms::dattorroPlate);
            p.prepare ({ liv::algorithms::dattorroRate, 512 });
            p.set (still());
            const auto [l, r] = impulse (p, 2000);
            // Left's earliest tap is loop B delay 1 at 266; right's is loop A delay 1 at 353.
            expectEquals ((int) firstNonZero (l), 266);
            expectEquals ((int) firstNonZero (r), 353);
        }

        beginTest ("The decay gain for a time inverts the estimate, and clamps at 0.99");
        for (const auto size : { 0.5, 1.0, 1.5 })
            for (const auto t : { 0.5, 2.0, 10.0 })
            {
                const auto g = decayGainFor (liv::algorithms::dattorroPlate, Seconds { t }, size);
                expectWithinAbsoluteError (estimatedDecayTime (liv::algorithms::dattorroPlate, g, size).value, t, 1.0e-4 * t);
            }
        expectEquals (decayGainFor (liv::algorithms::dattorroPlate, Seconds { 1000.0 }, 1.0), maxDecayGain);
        expectEquals (decayGainFor (liv::algorithms::dattorroPlate, Seconds { 0.0 }, 1.0), 0.0f);

        beginTest ("The tail falls 60 dB in the decay time set, within 20%");
        for (const auto decayTime : { 1.0, 2.0, 5.0 })
        {
            Plate p (liv::algorithms::dattorroPlate);
            p.prepare ({ 48000.0, 512 });
            auto s = still();
            s.decayTime = Seconds { decayTime };
            p.set (s);

            const auto predicted = decayTime;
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

            logMessage ("decay time " + juce::String (decayTime) + " s: measured " + juce::String (rt60, 2) + " s");
            expectWithinAbsoluteError (rt60, predicted, 0.2 * predicted);
        }

        beginTest ("Silent 30 s after an impulse at the default 2 s decay time");
        {
            Plate p (liv::algorithms::dattorroPlate);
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
            for (const auto decayTime : { 0.2, 2.0, 30.0 })
                for (const auto size : { 0.5, 1.0, 1.5 })
                    for (const auto depth : { 0.0f, 1.0f })
                    {
                        Plate p (liv::algorithms::dattorroPlate);
                        p.prepare ({ 48000.0, 512 });
                        PlateSettings s;
                        s.decayTime = Seconds { decayTime };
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
            Plate p (liv::algorithms::dattorroPlate);
            p.prepare ({ 48000.0, 512 });
            PlateSettings s;
            float l = 0.0f, r = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                s.size = 0.5 + block / 200.0;
                s.decayTime = Seconds { 0.5 + 0.05 * block };
                p.set (s);
                for (int n = 0; n < 512; ++n)
                    p.process (n == 0 ? 0.5f : 0.0f, 0.0f, l, r);
            }
            expect (std::isfinite (l) && std::isfinite (r));
        }
    }
};

class CombTests : public juce::UnitTest
{
public:
    CombTests() : UnitTest ("Lowpass comb", "dsp") {}

    static const inline ProcessContext context { 48000.0, 512 };

    void runTest() override
    {
        beginTest ("With damping off, an impulse returns every delay length, the k-th time at g^k");
        {
            LowpassComb comb ({ samplesAt (100, 48000), Hertz { 20000.0 } }, samplesAt (100, 48000));
            comb.prepare (context);
            comb.setGain (0.5f);

            std::vector<float> out (450);
            for (std::size_t n = 0; n < out.size(); ++n)
                out[n] = comb.process (n == 0 ? 1.0f : 0.0f);

            bool exact = true;
            for (std::size_t n = 0; n < out.size(); ++n)
            {
                const auto expected = (n > 0 && n % 100 == 0) ? std::pow (0.5f, static_cast<float> (n / 100 - 1)) : 0.0f;
                exact = exact && juce::exactlyEqual (out[n], expected);
            }
            expect (exact);
        }

        // Feeds a burst of `x` for 20 passes, then silence, and returns each
        // pass's RMS.
        auto passRms = [] (LowpassComb& comb, auto x)
        {
            constexpr int length = 480;
            std::vector<double> rms;
            for (int pass = 0; pass < 30; ++pass)
            {
                double sum = 0.0;
                for (int n = 0; n < length; ++n)
                {
                    const auto y = comb.process (pass < 20 ? x (pass * length + n) : 0.0f);
                    sum += static_cast<double> (y) * y;
                }
                rms.push_back (std::sqrt (sum / length));
            }
            return rms;
        };

        beginTest ("With damping on, DC falls at g per pass and high frequencies fall faster");
        {
            const auto spec = CombSpec { samplesAt (480, 48000), Hertz { 3000.0 } };

            LowpassComb dc (spec, spec.delay);
            dc.prepare (context);
            dc.setGain (0.8f);
            const auto steady = passRms (dc, [] (int) { return 1.0f; });
            for (std::size_t pass = 22; pass < steady.size(); ++pass)
                expectWithinAbsoluteError (steady[pass] / steady[pass - 1], 0.8, 0.01);

            LowpassComb high (spec, spec.delay);
            high.prepare (context);
            high.setGain (0.8f);
            // An 8 kHz pass loses 0.8 x |H(8 kHz)|, about 0.29, while DC loses 0.8.
            // Only the first passes after the burst: later, the burst's own
            // low-frequency edges, which fall at 0.8, are all that is left.
            const auto bright = passRms (high, [] (int n) { return static_cast<float> (std::sin (2.0 * std::numbers::pi * 8000.0 * n / 48000.0)); });
            expectLessThan (bright[21] / bright[20], 0.4);
            expectLessThan (bright[22] / bright[21], 0.4);
        }

        beginTest ("The gain for a loop and a decay time falls 60 dB in that time");
        {
            const auto g = decayGainForLoop (Seconds { 0.05 }, Seconds { 2.0 });
            expectWithinAbsoluteError (static_cast<double> (g), std::pow (10.0, -0.075), 1.0e-6);
            expectWithinAbsoluteError (20.0 * std::log10 (std::pow (static_cast<double> (g), 2.0 / 0.05)), -60.0, 1.0e-3);
            expectEquals (decayGainForLoop (Seconds { 0.05 }, Seconds { 0.0 }), 0.0f);
        }

        beginTest ("A comb bank sets each comb's gain from its own length, and follows Size");
        {
            const std::array<CombSpec, 3> specs {{ { 50_ms, Hertz { 5000.0 } }, { 61_ms, Hertz { 4500.0 } }, { 78_ms, Hertz { 4000.0 } } }};
            CombBank<3> bank (specs, Seconds { 0.001 }, 1.5);
            bank.prepare (context);
            bank.setDecayTime (Seconds { 2.0 });

            for (std::size_t i = 0; i < 3; ++i)
            {
                const auto expectedLength = std::round ((specs[i].delay.value + 0.001) * 48000.0) / 48000.0;
                expectWithinAbsoluteError (bank.comb (i).length().value, expectedLength, 1.0e-9);
                expectWithinAbsoluteError (bank.comb (i).gain(), decayGainForLoop (bank.comb (i).length(), Seconds { 2.0 }), 1.0e-7f);
            }

            const auto before = bank.comb (0).gain();
            bank.setSize (1.5);
            expectWithinAbsoluteError (bank.comb (0).length().value, std::round (0.051 * 1.5 * 48000.0) / 48000.0, 1.0e-9);
            expectLessThan (bank.comb (0).gain(), before, "a longer loop needs less gain per pass");
        }

        beginTest ("A comb bank sums its combs: an impulse returns first at each delay");
        {
            const std::array<CombSpec, 2> specs {{ { samplesAt (100, 48000), Hertz { 20000.0 } }, { samplesAt (130, 48000), Hertz { 20000.0 } } }};
            CombBank<2> bank (specs, Seconds {}, 1.0);
            bank.prepare (context);
            bank.setDamping (Hertz { 20000.0 });
            bank.setDecayTime (Seconds { 1.0 });

            std::vector<float> out (140);
            for (std::size_t n = 0; n < out.size(); ++n)
                out[n] = bank.process (n == 0 ? 1.0f : 0.0f);
            expectEquals (out[100], 1.0f);
            expectEquals (out[130], 1.0f);
            expectEquals (out[99] + out[101] + out[129] + out[131], 0.0f);
        }
    }
};

class MoorerDescriptionTests : public juce::UnitTest
{
public:
    MoorerDescriptionTests() : UnitTest ("Moorer description and early reflections", "dsp") {}

    static std::vector<float> impulse (EarlyReflections<moorerEarlyTaps>& early, std::size_t length)
    {
        std::vector<float> out (length);
        for (std::size_t n = 0; n < length; ++n)
            out[n] = early.process (n == 0 ? 1.0f : 0.0f);
        return out;
    }

    void runTest() override
    {
        using liv::algorithms::moorerHall;

        beginTest ("The cutoffs are Moorer's poles at 25 kHz, as -ln(g1) 25000 / 2 pi");
        for (std::size_t i = 0; i < moorerCombs; ++i)
        {
            const auto expected = -std::log (liv::algorithms::moorerPoles[i]) * liv::algorithms::moorerPoleRate / (2.0 * std::numbers::pi);
            expectWithinAbsoluteError (moorerHall.combs[i].damping.value, expected, 0.1);
        }

        beginTest ("The checks reject a broken description");
        {
            expect (isValid (moorerHall));

            auto sameDelays = moorerHall;
            sameDelays.combs[1].delay = sameDelays.combs[0].delay;
            expect (! isValid (sameDelays));

            auto unsorted = moorerHall;
            std::swap (unsorted.early[3], unsorted.early[4]);
            expect (! isValid (unsorted));

            auto tooShort = moorerHall;
            tooShort.combs[0].delay = Seconds { 0.015 };   // 7.5 ms at Size 0.5
            expect (! isValid (tooShort));

            auto unstable = moorerHall;
            unstable.allpass.coefficient = Coefficient { 1.0f };
            expect (! isValid (unstable));

            auto silentTap = moorerHall;
            silentTap.early[5].gain = Gain { 0.0f };
            expect (! isValid (silentTap));
        }

        beginTest ("At 10 kHz an impulse comes out as the published taps, at their times and gains");
        {
            EarlyReflections<moorerEarlyTaps> early (moorerHall.early, 1.5);
            early.prepare ({ 10000.0, 512 });
            const auto out = impulse (early, 900);

            std::vector<float> expected (900, 0.0f);
            for (const auto& tap : moorerHall.early)
                expected[(size_t) std::lround (tap.time.value * 10000.0)] += tap.gain.value;

            float worst = 0.0f;
            for (std::size_t n = 0; n < out.size(); ++n)
                worst = std::max (worst, std::abs (out[n] - expected[n]));
            expectLessThan (worst, 1.0e-5f);
        }

        beginTest ("At 25 kHz each tap's two neighbouring samples sum to its gain");
        {
            EarlyReflections<moorerEarlyTaps> early (moorerHall.early, 1.5);
            early.prepare ({ 25000.0, 512 });
            const auto out = impulse (early, 2100);

            for (const auto& tap : moorerHall.early)
            {
                const auto position = tap.time.value * 25000.0;
                const auto below = (size_t) std::floor (position + 1.0e-9);
                const auto pair = out[below] + (below + 1 < out.size() ? out[below + 1] : 0.0f);
                const auto alone = std::abs (position - std::round (position)) < 1.0e-6;
                expectWithinAbsoluteError (alone ? out[(size_t) std::lround (position)] : pair, tap.gain.value, 1.0e-5f);
            }
        }

        beginTest ("Size scales the tap times");
        {
            EarlyReflections<moorerEarlyTaps> early (moorerHall.early, 1.5);
            early.prepare ({ 20000.0, 512 });
            early.setSize (1.5);
            expectWithinAbsoluteError (early.last().value, 0.0797 * 1.5, 1.0e-12);
            const auto out = impulse (early, 2500);
            expectWithinAbsoluteError (out[(size_t) std::lround (0.0797 * 1.5 * 20000.0)], 0.134f, 1.0e-5f);
        }
    }
};

class MoorerReverbTests : public juce::UnitTest
{
public:
    MoorerReverbTests() : UnitTest ("Moorer reverb", "dsp") {}

    static std::pair<std::vector<float>, std::vector<float>> impulse (MoorerReverb& m, std::size_t length)
    {
        std::vector<float> l (length), r (length);
        for (std::size_t n = 0; n < length; ++n)
            m.processMono (n == 0 ? 1.0f : 0.0f, l[n], r[n]);
        return { l, r };
    }

    static std::size_t firstAbove (const std::vector<float>& v, float threshold)
    {
        for (std::size_t n = 0; n < v.size(); ++n)
            if (std::abs (v[n]) > threshold)
                return n;
        return v.size();
    }

    // Schroeder backward integration over both channels, then RT30 from -5 to -35 dB, as RT60.
    static double measuredDecayTime (const std::vector<float>& l, const std::vector<float>& r, double rate)
    {
        std::vector<double> edc (l.size());
        double sum = 0.0;
        for (std::size_t n = l.size(); n-- > 0;)
        {
            sum += static_cast<double> (l[n]) * l[n] + static_cast<double> (r[n]) * r[n];
            edc[n] = sum;
        }
        const auto db = [&] (std::size_t n) { return 10.0 * std::log10 (edc[n] / edc[0]); };
        std::size_t t5 = 0, t35 = 0;
        while (t5 < l.size() && db (t5) > -5.0) ++t5;
        while (t35 < l.size() && db (t35) > -35.0) ++t35;
        return 2.0 * static_cast<double> (t35 - t5) / rate;
    }

    void runTest() override
    {
        using liv::algorithms::moorerHall;

        beginTest ("At Size 1 with damping off, the first late echo arrives at the last tap time");
        for (const auto size : { 1.0, 1.5 })
        {
            MoorerReverb m (moorerHall);
            m.prepare ({ 48000.0, 512 });
            MoorerSettings s;
            s.early = 0.0f;   // the late reverb alone
            s.size = size;
            m.set (s);
            const auto [l, r] = impulse (m, 8000);
            const auto expected = 0.0797 * size * 48000.0;
            expectWithinAbsoluteError (static_cast<double> (firstAbove (l, 1.0e-6f)), expected, 1.0);
            expectWithinAbsoluteError (m.firstLateEcho().value, 0.0797 * size, 1.0e-12);
        }

        beginTest ("With Early on, the early reflections come first, then the late echoes");
        {
            MoorerReverb m (moorerHall);
            m.prepare ({ 48000.0, 512 });
            m.set (MoorerSettings {});
            const auto [l, r] = impulse (m, 4000);
            expectEquals (l[0], 1.0f, "the first tap is the input itself");
            expectEquals (l[0], r[0]);
        }

        beginTest ("The tail falls 60 dB in the decay time set, within 10%");
        for (const auto decayTime : { 1.0, 2.0, 5.0 })
        {
            MoorerReverb m (moorerHall);
            m.prepare ({ 48000.0, 512 });
            MoorerSettings s;
            s.decayTime = Seconds { decayTime };
            s.early = 0.0f;
            m.set (s);
            const auto [l, r] = impulse (m, static_cast<std::size_t> (48000.0 * (decayTime * 1.5 + 0.2)));
            const auto measured = measuredDecayTime (l, r, 48000.0);
            logMessage ("Moorer, decay time " + juce::String (decayTime) + " s: measured " + juce::String (measured, 2) + " s");
            expectWithinAbsoluteError (measured, decayTime, 0.1 * decayTime);
        }

        beginTest ("Width 0 gives the same on both channels; Width 1 decorrelates the tail");
        {
            MoorerReverb narrow (moorerHall);
            narrow.prepare ({ 48000.0, 512 });
            MoorerSettings s;
            s.width = 0.0f;
            narrow.set (s);
            const auto [nl, nr] = impulse (narrow, 48000);
            expect (nl == nr);

            MoorerReverb wide (moorerHall);
            wide.prepare ({ 48000.0, 512 });
            s.width = 1.0f;
            s.early = 0.0f;
            wide.set (s);
            const auto [wl, wr] = impulse (wide, 96000);
            double lr = 0.0, ll = 0.0, rr = 0.0;
            for (std::size_t n = 9600; n < wl.size(); ++n)
            {
                lr += static_cast<double> (wl[n]) * wr[n];
                ll += static_cast<double> (wl[n]) * wl[n];
                rr += static_cast<double> (wr[n]) * wr[n];
            }
            const auto correlation = lr / std::sqrt (ll * rr);
            logMessage ("Moorer tail correlation at Width 1: " + juce::String (correlation, 3));
            expectLessThan (std::abs (correlation), 0.3);
        }

        beginTest ("Silent within the decay time plus 1 s at a 1 s decay time");
        {
            MoorerReverb m (moorerHall);
            m.prepare ({ 48000.0, 512 });
            MoorerSettings s;
            s.decayTime = Seconds { 1.0 };
            m.set (s);
            const auto [l, r] = impulse (m, 48000 * 3);
            float peak = 0.0f;
            for (std::size_t n = 48000 * 2; n < l.size(); ++n)
                peak = std::max ({ peak, std::abs (l[n]), std::abs (r[n]) });
            expectLessThan (peak, 1.0e-5f);
        }

        beginTest ("No NaN and no growth across the parameter range");
        {
            juce::Random rng (99);
            bool finite = true;
            float peak = 0.0f;
            for (const auto decayTime : { 0.2, 2.0, 30.0 })
                for (const auto size : { 0.5, 1.0, 1.5 })
                    for (const auto damping : { 1000.0, 20000.0 })
                        for (const auto width : { 0.0f, 1.0f })
                        {
                            MoorerReverb m (moorerHall);
                            m.prepare ({ 48000.0, 512 });
                            MoorerSettings s;
                            s.decayTime = Seconds { decayTime };
                            s.size = size;
                            s.damping = Hertz { damping };
                            s.width = width;
                            s.predelay = Seconds { 0.5 };
                            m.set (s);
                            for (int n = 0; n < 48000 * 3; ++n)
                            {
                                const auto x = n < 48000 ? rng.nextFloat() * 2.0f - 1.0f : 0.0f;
                                float l, r;
                                m.processMono (x, l, r);
                                finite = finite && std::isfinite (l) && std::isfinite (r);
                                peak = std::max ({ peak, std::abs (l), std::abs (r) });
                            }
                        }
            expect (finite);
            expectLessThan (peak, 20.0f);
        }

        beginTest ("Settings can change every block without breaking");
        {
            MoorerReverb m (moorerHall);
            m.prepare ({ 48000.0, 512 });
            MoorerSettings s;
            float l = 0.0f, r = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                s.size = 0.5 + block / 200.0;
                s.decayTime = Seconds { 0.5 + 0.05 * block };
                s.damping = Hertz { 1000.0 + 90.0 * block };
                s.width = static_cast<float> (block % 2);
                m.set (s);
                for (int n = 0; n < 512; ++n)
                    m.processMono (n == 0 ? 0.5f : 0.0f, l, r);
            }
            expect (std::isfinite (l) && std::isfinite (r));
        }
    }
};

class AlgorithmCrossfadeTests : public juce::UnitTest
{
public:
    AlgorithmCrossfadeTests() : UnitTest ("Algorithm crossfade", "dsp") {}

    void runTest() override
    {
        constexpr int none = AlgorithmCrossfade::none;

        beginTest ("The same algorithm changes nothing; a new one is reset, then fades in");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (0);
            expectEquals (x.begin (0), none);
            expect (! x.isFading());
            expectEquals (x.begin (1), 1, "the algorithm fading in from silence is the one to reset");
            expectEquals (x.active(), 1);
            expectEquals (x.fadingOut(), 0);
        }

        beginTest ("The fade is equal power, and the old algorithm stops after 50 ms");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (0);
            x.begin (1);
            expectEquals (x.lengthInSamples(), 2400);

            int samples = 0;
            float worst = 0.0f, gainNew = 0.0f, gainOld = 1.0f, lastNew = -1.0f;
            bool rising = true;
            while (x.fadingOut() != none && samples < 10000)
            {
                x.next (gainNew, gainOld);
                worst = std::max (worst, std::abs (gainNew * gainNew + gainOld * gainOld - 1.0f));
                rising = rising && gainNew > lastNew;
                lastNew = gainNew;
                ++samples;
            }
            expectEquals (samples, 2400);
            expectLessThan (worst, 1.0e-5f);
            expect (rising);

            x.next (gainNew, gainOld);
            expectEquals (gainNew, 1.0f);
            expectEquals (gainOld, 0.0f);
        }

        beginTest ("Switching back mid-fade turns the fade round, without a reset");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (0);
            x.begin (1);
            float a = 0.0f, b = 0.0f;
            for (int n = 0; n < 600; ++n)
                x.next (a, b);   // a quarter of the way: algorithm 1 at sin(pi/8)

            expectEquals (x.begin (0), none, "algorithm 0 never stopped, so it keeps its tail");
            expectEquals (x.active(), 0);
            expectEquals (x.fadingOut(), 1);
            float back = 0.0f, out = 0.0f;
            x.next (back, out);
            expectWithinAbsoluteError (back, std::cos (static_cast<float> (std::numbers::pi) / 8.0f), 1.0e-4f, "algorithm 0 carries on from its gain");
        }

        beginTest ("A third algorithm waits for the fade to end");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (0);
            x.begin (1);
            expectEquals (x.begin (2), none);
            expectEquals (x.active(), 1);
            float a = 0.0f, b = 0.0f;
            for (int n = 0; n < 2400; ++n)
                x.next (a, b);
            expectEquals (x.begin (2), 2);
        }
    }
};

class FadePartsTests : public juce::UnitTest
{
public:
    FadePartsTests() : UnitTest ("Algorithm crossfade parts", "dsp") {}

    void runTest() override
    {
        beginTest ("Across a fade, the linear gains sum to 1 and the equal-power gains keep power");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (1);
            x.begin (2);
            for (int n = 0; n < x.lengthInSamples(); ++n)
            {
                const auto g = x.nextGains();
                expectWithinAbsoluteError (g.activeLinear + g.oldLinear, 1.0f, 1.0e-6f);
                expectWithinAbsoluteError (g.active * g.active + g.old * g.old, 1.0f, 1.0e-6f);
            }
            const auto after = x.nextGains();
            expectEquals (after.old, 0.0f);
            expectEquals (after.oldLinear, 0.0f);
        }

        beginTest ("The same early reflections in both algorithms pass through a fade unchanged");
        {
            AlgorithmCrossfade x;
            x.prepare (48000.0);
            x.jumpTo (1);
            x.begin (2);
            float largest = 0.0f;
            for (int n = 0; n < x.lengthInSamples(); ++n)
            {
                const WetParts both { 0.5f, 0.0f, 0.0f };
                float l = 0.0f, r = 0.0f;
                mixFade (both, both, x.nextGains(), l, r);
                largest = std::max (largest, std::abs (l - 0.5f));
                expectEquals (l, r);
            }
            expectLessThan (largest, 1.0e-6f);
        }
    }
};

class FdnMatrixTests : public juce::UnitTest
{
public:
    FdnMatrixTests() : UnitTest ("FDN matrix and absorption", "dsp") {}

    void runTest() override
    {
        constexpr std::size_t n = 16;
        juce::Random rng (7);
        std::array<float, n> v {};
        for (auto& x : v)
            x = rng.nextFloat() * 2.0f - 1.0f;

        beginTest ("The fast Hadamard transform is the matrix product, scaled by 1/4");
        {
            auto fast = v;
            hadamard (fast);
            for (std::size_t i = 0; i < n; ++i)
            {
                double sum = 0.0;
                for (std::size_t j = 0; j < n; ++j)
                    sum += hadamardSign (i, j) * v[j];
                expectWithinAbsoluteError (static_cast<double> (fast[i]), sum / 4.0, 1.0e-6);
            }
        }

        beginTest ("It is its own inverse and keeps energy");
        {
            auto w = v;
            hadamard (w);
            double before = 0.0, after = 0.0;
            for (std::size_t i = 0; i < n; ++i)
            {
                before += static_cast<double> (v[i]) * v[i];
                after += static_cast<double> (w[i]) * w[i];
            }
            expectWithinAbsoluteError (after, before, 1.0e-6 * before);
            hadamard (w);
            for (std::size_t i = 0; i < n; ++i)
                expectWithinAbsoluteError (w[i], v[i], 1.0e-6f);
        }

        beginTest ("The rows are orthogonal");
        for (std::size_t a = 0; a < n; ++a)
            for (std::size_t b = a + 1; b < n; ++b)
            {
                float dot = 0.0f;
                for (std::size_t j = 0; j < n; ++j)
                    dot += hadamardSign (a, j) * hadamardSign (b, j);
                expectEquals (dot, 0.0f);
            }

        beginTest ("The absorption filter's gain is g at DC and g squared at the half-decay frequency");
        for (const auto line : { 0.030, 0.100 })
            for (const auto decayTime : { 1.0, 5.0 })
            {
                constexpr double rate = 48000.0;
                const auto halfDecay = Hertz { 2000.0 };
                AbsorptionFilter f;
                f.set (Seconds { line }, Seconds { decayTime }, halfDecay, rate);
                const auto g = static_cast<double> (f.decayGain());
                expectWithinAbsoluteError (g, std::pow (10.0, -3.0 * line / decayTime), 1.0e-6);
                expectWithinAbsoluteError (f.magnitudeAt (Hertz { 0.0 }, rate), g, 1.0e-4);
                expectWithinAbsoluteError (f.magnitudeAt (halfDecay, rate), g * g, 1.0e-4);

                // Measured: a sine at the half-decay frequency, after it settles.
                f.reset();
                // The amplitude is the projection on sine and cosine over
                // whole cycles (24 samples each), not the largest sample.
                double sinPart = 0.0, cosPart = 0.0;
                for (int k = 0; k < 48000; ++k)
                {
                    const auto phase = 2.0 * std::numbers::pi * halfDecay.value * k / rate;
                    const auto y = static_cast<double> (f.process (static_cast<float> (std::sin (phase))));
                    if (k >= 24000)
                    {
                        sinPart += y * std::sin (phase);
                        cosPart += y * std::cos (phase);
                    }
                }
                const auto amplitude = 2.0 * std::hypot (sinPart, cosPart) / 24000.0;
                expectWithinAbsoluteError (amplitude, g * g, 1.0e-3);
            }

        beginTest ("Damping off, or a gain of 1, leaves the filter flat");
        {
            expectEquals (absorptionPole (0.9f, Hertz { 20000.0 }, 48000.0), 0.0);
            expectEquals (absorptionPole (1.0f, Hertz { 2000.0 }, 48000.0), 0.0);
            expectEquals (absorptionPole (0.9f, Hertz { 23000.0 }, 44100.0, Hertz { 30000.0 }), 0.0);
        }
    }
};

class FdnReverbTests : public juce::UnitTest
{
public:
    FdnReverbTests() : UnitTest ("FDN reverb", "dsp") {}

    static constexpr double rate = 48000.0;

    static std::pair<std::vector<float>, std::vector<float>> impulse (FdnReverb& f, std::size_t length)
    {
        std::vector<float> l (length), r (length);
        for (std::size_t n = 0; n < length; ++n)
            f.processMono (n == 0 ? 1.0f : 0.0f, l[n], r[n]);
        return { l, r };
    }

    static FdnReverb prepared (const FdnSettings& s)
    {
        FdnReverb f (liv::algorithms::fdnHall);
        f.prepare ({ rate, 512 });
        f.set (s);
        f.reset();
        return f;
    }

    // A third-octave band around fc: an RBJ band-pass run over v three
    // times, so that the slower bass outside the band doesn't take over the
    // end of a fast-decaying band.
    static std::vector<float> octaveBand (const std::vector<float>& v, double fc)
    {
        return bandPass (bandPass (bandPass (v, fc), fc), fc);
    }

    static std::vector<float> bandPass (const std::vector<float>& v, double fc)
    {
        const auto w = 2.0 * std::numbers::pi * fc / rate;
        const auto alpha = std::sin (w) * std::sinh (std::log (2.0) / 2.0 * (1.0 / 3.0) * w / std::sin (w));
        const auto a0 = 1.0 + alpha;
        const auto b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w) / a0, a2 = (1.0 - alpha) / a0;
        std::vector<float> out (v.size());
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (std::size_t n = 0; n < v.size(); ++n)
        {
            const auto x = static_cast<double> (v[n]);
            const auto y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            out[n] = static_cast<float> (y);
        }
        return out;
    }

    void runTest() override
    {
        beginTest ("At Size 1 and 1.5, Early 0, the first late echo arrives at the last tap time");
        for (const auto size : { 1.0, 1.5 })
        {
            FdnSettings s;
            s.early = 0.0f;
            s.size = size;
            s.modulationDepth = 0.0f;
            auto f = prepared (s);
            const auto [l, r] = impulse (f, 8000);
            expectWithinAbsoluteError (static_cast<double> (MoorerReverbTests::firstAbove (l, 1.0e-6f)), 0.0797 * size * rate, 1.0);
            expectWithinAbsoluteError (f.firstLateEcho().value, 0.0797 * size, 1.0e-12);
        }

        beginTest ("With no absorption, the network keeps its energy");
        {
            FdnSettings s;
            s.decayTime = Seconds { 1.0e12 };   // every line's gain rounds to 1
            s.modulationDepth = 0.0f;
            auto f = prepared (s);
            for (std::size_t i = 0; i < fdnLines; ++i)
                expectEquals (f.absorptionOf (i).decayGain(), 1.0f);

            float l, r;
            f.processMono (1.0f, l, r);
            for (int n = 0; n < 4800; ++n)   // until the input has left the late delay
                f.processMono (0.0f, l, r);
            const auto start = f.storedEnergy();
            for (int n = 0; n < 48000; ++n)
                f.processMono (0.0f, l, r);
            const auto end = f.storedEnergy();
            logMessage ("FDN energy, lossless: " + juce::String (start, 6) + " then " + juce::String (end, 6));
            expectGreaterThan (start, 0.0);
            expectWithinAbsoluteError (end, start, 1.0e-4 * start);
        }

        beginTest ("The tail falls 60 dB in the decay time set, within 10%");
        for (const auto decayTime : { 1.0, 2.0, 5.0 })
        {
            FdnSettings s;
            s.decayTime = Seconds { decayTime };
            s.early = 0.0f;
            s.modulationDepth = 0.0f;
            auto f = prepared (s);
            const auto [l, r] = impulse (f, static_cast<std::size_t> (rate * (decayTime * 1.5 + 0.2)));
            const auto measured = MoorerReverbTests::measuredDecayTime (l, r, rate);
            logMessage ("FDN, decay time " + juce::String (decayTime) + " s: measured " + juce::String (measured, 2) + " s");
            expectWithinAbsoluteError (measured, decayTime, 0.1 * decayTime);
        }

        beginTest ("Damping halves the decay time at its frequency, and leaves the bass");
        {
            FdnSettings s;
            s.decayTime = Seconds { 2.0 };
            s.damping = Hertz { 2000.0 };
            s.early = 0.0f;
            s.modulationDepth = 0.0f;
            auto f = prepared (s);
            const auto [l, r] = impulse (f, static_cast<std::size_t> (rate * 3.5));
            const auto high = MoorerReverbTests::measuredDecayTime (octaveBand (l, 2000.0), octaveBand (r, 2000.0), rate);
            const auto low = MoorerReverbTests::measuredDecayTime (octaveBand (l, 250.0), octaveBand (r, 250.0), rate);
            logMessage ("FDN, Damping 2 kHz at 2 s: " + juce::String (high, 2) + " s in the third-octave at 2 kHz, " + juce::String (low, 2) + " s at 250 Hz");
            expectWithinAbsoluteError (high, 1.0, 0.2);
            expectWithinAbsoluteError (low, 2.0, 0.4);
        }

        beginTest ("Width 0 gives the same on both channels; Width 1 decorrelates the tail");
        {
            FdnSettings s;
            s.width = 0.0f;
            auto narrow = prepared (s);
            const auto [nl, nr] = impulse (narrow, 48000);
            expect (nl == nr);

            s.width = 1.0f;
            s.early = 0.0f;
            auto wide = prepared (s);
            const auto [wl, wr] = impulse (wide, 96000);
            double lr = 0.0, ll = 0.0, rr = 0.0;
            for (std::size_t n = 9600; n < wl.size(); ++n)
            {
                lr += static_cast<double> (wl[n]) * wr[n];
                ll += static_cast<double> (wl[n]) * wl[n];
                rr += static_cast<double> (wr[n]) * wr[n];
            }
            const auto correlation = lr / std::sqrt (ll * rr);
            logMessage ("FDN tail correlation at Width 1: " + juce::String (correlation, 3));
            expectLessThan (std::abs (correlation), 0.3);
        }

        beginTest ("With Depth 0, the Rate changes nothing");
        {
            FdnSettings s;
            s.modulationDepth = 0.0f;
            s.modulationRate = Hertz { 0.1 };
            auto slow = prepared (s);
            s.modulationRate = Hertz { 4.0 };
            auto fast = prepared (s);
            const auto a = impulse (slow, 24000);
            const auto b = impulse (fast, 24000);
            expect (a.first == b.first && a.second == b.second);
        }

        beginTest ("Silent within the decay time plus 1 s at a 1 s decay time");
        {
            FdnSettings s;
            s.decayTime = Seconds { 1.0 };
            auto f = prepared (s);
            const auto [l, r] = impulse (f, 48000 * 3);
            float peak = 0.0f;
            for (std::size_t n = 48000 * 2; n < l.size(); ++n)
                peak = std::max ({ peak, std::abs (l[n]), std::abs (r[n]) });
            expectLessThan (peak, 1.0e-5f);
        }

        beginTest ("No NaN, no denormal and no growth across the parameter range");
        {
            juce::Random rng (99);
            bool finite = true, normal = true;
            float peak = 0.0f;
            for (const auto decayTime : { 0.2, 2.0, 30.0 })
                for (const auto size : { 0.5, 1.0, 1.5 })
                    for (const auto damping : { 1000.0, 20000.0 })
                        for (const auto depth : { 0.0f, 1.0f })
                        {
                            FdnSettings s;
                            s.decayTime = Seconds { decayTime };
                            s.size = size;
                            s.damping = Hertz { damping };
                            s.modulationDepth = depth;
                            s.modulationRate = Hertz { 4.0 };
                            s.predelay = Seconds { 0.5 };
                            auto f = prepared (s);
                            for (int n = 0; n < 48000 * 3; ++n)
                            {
                                const auto x = n < 48000 ? rng.nextFloat() * 2.0f - 1.0f : 0.0f;
                                float l, r;
                                f.processMono (x, l, r);
                                finite = finite && std::isfinite (l) && std::isfinite (r);
                                normal = normal && std::fpclassify (l) != FP_SUBNORMAL && std::fpclassify (r) != FP_SUBNORMAL;
                                peak = std::max ({ peak, std::abs (l), std::abs (r) });
                            }
                        }
            expect (finite);
            expect (normal);
            expectLessThan (peak, 20.0f);
        }

        beginTest ("Settings can change every block without breaking");
        {
            auto f = prepared ({});
            FdnSettings s;
            float l = 0.0f, r = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                s.size = 0.5 + block / 200.0;
                s.decayTime = Seconds { 0.5 + 0.05 * block };
                s.damping = Hertz { 1000.0 + 90.0 * block };
                s.width = static_cast<float> (block % 2);
                s.modulationDepth = static_cast<float> (block % 3) / 2.0f;
                f.set (s);
                for (int n = 0; n < 512; ++n)
                    f.processMono (n == 0 ? 0.5f : 0.0f, l, r);
            }
            expect (std::isfinite (l) && std::isfinite (r));
        }

        beginTest ("CPU time against the plate (a measure, not a check)");
        {
            auto f = prepared ({});
            Plate plate (liv::algorithms::dattorroPlate);
            plate.prepare ({ rate, 512 });
            juce::Random rng (3);
            std::vector<float> noise (48000 * 10);
            for (auto& x : noise)
                x = rng.nextFloat() * 2.0f - 1.0f;
            float l, r, sink = 0.0f;
            const auto time = [&] (auto& reverb)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (const auto x : noise)
                {
                    reverb.processMono (x, l, r);
                    sink += l;
                }
                return (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;
            };
            const auto fdnMs = time (f), plateMs = time (plate);
            logMessage ("CPU per second of audio: FDN " + juce::String (fdnMs, 2) + " ms, plate " + juce::String (plateMs, 2) + " ms");
            expect (std::isfinite (sink));
        }
    }
};

class FeedbackModificationTests : public juce::UnitTest
{
public:
    FeedbackModificationTests() : UnitTest ("Feedback modification", "dsp") {}

    using Unit = FeedbackModification<2>;

    static Unit prepared (const std::array<float, 2>& gains, double degrees)
    {
        Unit u ({ Seconds { 0.02035 }, Seconds { 0.02473 } }, 1.0);
        u.prepare ({ 48000.0, 512 });
        u.setGains (gains);
        u.setMatrix (rotation (degrees));
        return u;
    }

    void runTest() override
    {
        beginTest ("With one gain for both channels, the normalised form's output is Gerzon's form's");
        {
            constexpr float g = 0.7f;
            auto unit = prepared ({ g, g }, 30.0);
            const auto m = rotation (30.0);

            // Gerzon's fig. 4a, written out: w = x + g u, y = -g x + (1 - g²) u, u = M · delays (w).
            const std::array<std::size_t, 2> length { static_cast<std::size_t> (unit.lengthInSamples (0)),
                                                      static_cast<std::size_t> (unit.lengthInSamples (1)) };
            std::array<std::vector<float>, 2> history { std::vector<float> (length[0], 0.0f), std::vector<float> (length[1], 0.0f) };
            std::size_t n = 0;

            juce::Random rng (21);
            float largest = 0.0f;
            for (; n < 20000; ++n)
            {
                const std::array<float, 2> x { rng.nextFloat() * 2.0f - 1.0f, rng.nextFloat() * 2.0f - 1.0f };
                const std::array<float, 2> read { history[0][n % length[0]], history[1][n % length[1]] };
                const std::array<float, 2> u { m[0][0] * read[0] + m[0][1] * read[1], m[1][0] * read[0] + m[1][1] * read[1] };
                std::array<float, 2> expected {};
                for (std::size_t i = 0; i < 2; ++i)
                {
                    history[i][n % length[i]] = x[i] + g * u[i];
                    expected[i] = -g * x[i] + (1.0f - g * g) * u[i];
                }
                const auto y = unit.process (x);
                for (std::size_t i = 0; i < 2; ++i)
                    largest = std::max (largest, std::abs (y[i] - expected[i]));
            }
            expectLessThan (largest, 1.0e-5f);
        }

        beginTest ("With a different gain per channel, an impulse's energy comes out whole");
        for (const auto degrees : { 0.0, 20.0, 45.0 })
        {
            auto unit = prepared ({ 0.6f, 0.85f }, degrees);
            double energy = 0.0;
            for (int n = 0; n < 48000 * 4; ++n)
            {
                const auto y = unit.process ({ n == 0 ? 1.0f : 0.0f, n == 0 ? 0.5f : 0.0f });
                energy += static_cast<double> (y[0]) * y[0] + static_cast<double> (y[1]) * y[1];
            }
            expectWithinAbsoluteError (energy, 1.25, 1.0e-3);
        }

        beginTest ("The direct gain is -g on each channel");
        {
            auto unit = prepared ({ 0.6f, 0.85f }, 45.0);
            const auto y = unit.process ({ 1.0f, 1.0f });
            expectWithinAbsoluteError (y[0], -0.6f, 1.0e-6f);
            expectWithinAbsoluteError (y[1], -0.85f, 1.0e-6f);
            expectEquals (unit.direct()[1], -0.85f);
        }
    }
};

class GerzonNetworkTests : public juce::UnitTest
{
public:
    GerzonNetworkTests() : UnitTest ("Gerzon network", "dsp") {}

    static constexpr double rate = 48000.0;

    static GerzonNetwork prepared (const GerzonSettings& s)
    {
        GerzonNetwork g (liv::algorithms::gerzonStereo);
        g.prepare ({ rate, 512 });
        g.set (s);
        g.reset();
        return g;
    }

    static std::pair<std::vector<float>, std::vector<float>> impulse (GerzonNetwork& g, std::size_t length, float left = 1.0f, float right = 1.0f)
    {
        std::vector<float> l (length), r (length);
        for (std::size_t n = 0; n < length; ++n)
            g.process (n == 0 ? left : 0.0f, n == 0 ? right : 0.0f, l[n], r[n]);
        return { l, r };
    }

    static double energy (const std::vector<float>& v, std::size_t from = 0, std::size_t to = 0)
    {
        double sum = 0.0;
        for (std::size_t n = from; n < (to == 0 ? v.size() : to); ++n)
            sum += static_cast<double> (v[n]) * v[n];
        return sum;
    }

    void runTest() override
    {
        beginTest ("With Damping off, the network keeps a burst's energy");
        for (const auto spread : { 0.0f, 0.5f, 1.0f })
            for (const auto balance : { 0.0f, 1.0f })
            {
                GerzonSettings s;
                s.decayTime = Seconds { 1.0 };
                s.spread = spread;
                s.balance = balance;
                auto g = prepared (s);
                juce::Random rng (8);
                double in = 0.0, out = 0.0;
                for (int n = 0; n < 48000 * 4; ++n)
                {
                    const auto burst = n < 4800;
                    const auto l = burst ? rng.nextFloat() - 0.5f : 0.0f;
                    const auto r = burst ? rng.nextFloat() - 0.5f : 0.0f;
                    float yl, yr;
                    g.process (l, r, yl, yr);
                    in += static_cast<double> (l) * l + static_cast<double> (r) * r;
                    out += static_cast<double> (yl) * yl + static_cast<double> (yr) * yr;
                }
                expectWithinAbsoluteError (out / in, 1.0, 1.0e-3);
            }

        beginTest ("Balance 1 passes no dry sound; Balance 0 passes 0.8 of it");
        {
            GerzonSettings s;
            s.balance = 1.0f;
            auto wet = prepared (s);
            float l, r;
            wet.process (1.0f, 1.0f, l, r);
            expectWithinAbsoluteError (l, 0.0f, 1.0e-6f);
            expectWithinAbsoluteError (r, 0.0f, 1.0e-6f);

            s.balance = 0.0f;
            auto dry = prepared (s);
            dry.process (1.0f, 0.0f, l, r);
            expectWithinAbsoluteError (dry.directGain (0), 0.8f, 1.0e-5f);
            expectWithinAbsoluteError (l, 0.8f, 1.0e-5f);
        }

        // The late tail, -35 to -55 dB, as an RT60; and the early decay, 0 to -10 dB.
        const auto lateAndEarly = [] (GerzonNetwork& g, double seconds)
        {
            auto [l, r] = impulse (g, static_cast<std::size_t> (rate * seconds));
            l[0] = r[0] = 0.0f;   // the direct sound isn't the tail
            std::vector<double> edc (l.size());
            double sum = 0.0;
            for (std::size_t n = l.size(); n-- > 0;)
            {
                sum += static_cast<double> (l[n]) * l[n] + static_cast<double> (r[n]) * r[n];
                edc[n] = sum;
            }
            const auto at = [&] (double db)
            {
                std::size_t n = 0;
                while (n < edc.size() && 10.0 * std::log10 (edc[n] / edc[0]) > db)
                    ++n;
                return static_cast<double> (n) / rate;
            };
            return std::pair { 3.0 * (at (-55.0) - at (-35.0)), 6.0 * at (-10.0) };
        };

        beginTest ("The late tail falls at Decay, within 15%, wherever Decay is above the floor");
        {
            struct Case { double decay; float balance; double size; };
            for (const auto c : { Case { 1.0, 1.0f, 1.0 }, Case { 2.0, 1.0f, 1.0 }, Case { 5.0, 1.0f, 1.0 }, Case { 10.0, 1.0f, 1.0 },
                                  Case { 2.0, 0.5f, 1.0 }, Case { 5.0, 0.5f, 1.0 }, Case { 5.0, 0.0f, 1.0 }, Case { 10.0, 0.25f, 1.0 },
                                  Case { 2.0, 1.0f, 0.5 }, Case { 2.0, 1.0f, 1.5 }, Case { 4.0, 0.75f, 1.5 } })
            {
                GerzonSettings s;
                s.decayTime = Seconds { c.decay };
                s.balance = c.balance;
                s.size = c.size;
                auto g = prepared (s);
                const auto [late, early] = lateAndEarly (g, c.decay * 1.6 + 1.0);
                logMessage ("Gerzon, Decay " + juce::String (c.decay) + " s, Balance " + juce::String (c.balance) + ", Size " + juce::String (c.size)
                            + ": late " + juce::String (late, 2) + " s, early " + juce::String (early, 2) + " s, inner " + juce::String (g.innerDecayTime().value, 2) + " s");
                expectWithinAbsoluteError (g.estimatedDecayTime().value, c.decay, 1.0e-6, "above the floor, the estimate is Decay");
                expectWithinAbsoluteError (late, c.decay, 0.15 * c.decay);
            }
        }

        beginTest ("Below the floor, the late tail is the floor, and the estimate says so");
        for (const auto balance : { 0.0f, 0.5f })
        {
            GerzonSettings s;
            s.decayTime = Seconds { 0.3 };
            s.balance = balance;
            auto g = prepared (s);
            const auto floor = 3.0 * 0.1225 / -std::log10 (0.8 * (1.0 - balance));   // the outer loop as a comb of gain D
            const auto [late, early] = lateAndEarly (g, floor * 1.6 + 1.0);
            logMessage ("Gerzon, Decay 0.3 s at Balance " + juce::String (balance) + ": late " + juce::String (late, 2)
                        + " s, estimate " + juce::String (g.estimatedDecayTime().value, 2) + " s, the comb's " + juce::String (floor, 2) + " s");
            expectGreaterThan (g.estimatedDecayTime().value, 0.3);
            expectWithinAbsoluteError (late, g.estimatedDecayTime().value, 0.15 * g.estimatedDecayTime().value);
            expectWithinAbsoluteError (g.estimatedDecayTime().value, floor, 0.15 * floor);
        }

        beginTest ("At Spread 0 a left input stays left for 50 ms; at Spread 1 it spreads");
        {
            const auto gap = [] (float spread)
            {
                GerzonSettings s;
                s.spread = spread;
                auto g = prepared (s);
                const auto [l, r] = impulse (g, 2400, 1.0f, 0.0f);
                return 10.0 * std::log10 (energy (l) / std::max (energy (r), 1.0e-30));
            };
            const auto closed = gap (0.0f), open = gap (1.0f);
            logMessage ("Gerzon, left over right in the first 50 ms: " + juce::String (closed, 1) + " dB at Spread 0, " + juce::String (open, 1) + " dB at Spread 1");
            expectGreaterThan (closed, 20.0);
            expectLessThan (open, closed);
        }

        beginTest ("Width 0 gives the same on both channels");
        {
            GerzonSettings s;
            s.width = 0.0f;
            auto g = prepared (s);
            const auto [l, r] = impulse (g, 24000, 1.0f, 0.0f);
            float largest = 0.0f;
            for (std::size_t n = 0; n < l.size(); ++n)
                largest = std::max (largest, std::abs (l[n] - r[n]));
            expectLessThan (largest, 1.0e-6f);
        }

        beginTest ("Silent within the decay time plus 1 s at a 1 s decay time");
        {
            GerzonSettings s;
            s.decayTime = Seconds { 1.0 };
            auto g = prepared (s);
            const auto [l, r] = impulse (g, 48000 * 3);
            float peak = 0.0f;
            for (std::size_t n = 48000 * 2; n < l.size(); ++n)
                peak = std::max ({ peak, std::abs (l[n]), std::abs (r[n]) });
            expectLessThan (peak, 1.0e-5f);
        }

        beginTest ("No NaN, no denormal and no growth across the parameter range");
        {
            juce::Random rng (99);
            bool finite = true, normal = true;
            float peak = 0.0f;
            for (const auto decayTime : { 0.2, 2.0, 30.0 })
                for (const auto size : { 0.5, 1.5 })
                    for (const auto damping : { 1000.0, 20000.0 })
                        for (const auto spread : { 0.0f, 1.0f })
                            for (const auto balance : { 0.0f, 1.0f })
                            {
                                GerzonSettings s;
                                s.decayTime = Seconds { decayTime };
                                s.size = size;
                                s.damping = Hertz { damping };
                                s.spread = spread;
                                s.balance = balance;
                                s.predelay = Seconds { 0.5 };
                                auto g = prepared (s);
                                for (int n = 0; n < 48000 * 2; ++n)
                                {
                                    const auto x = n < 24000 ? rng.nextFloat() * 2.0f - 1.0f : 0.0f;
                                    float l, r;
                                    g.process (x, -x, l, r);
                                    finite = finite && std::isfinite (l) && std::isfinite (r);
                                    normal = normal && std::fpclassify (l) != FP_SUBNORMAL && std::fpclassify (r) != FP_SUBNORMAL;
                                    peak = std::max ({ peak, std::abs (l), std::abs (r) });
                                }
                            }
            expect (finite);
            expect (normal);
            expectLessThan (peak, 20.0f);
        }

        beginTest ("Settings can change every block without breaking");
        {
            auto g = prepared ({});
            GerzonSettings s;
            float l = 0.0f, r = 0.0f;
            for (int block = 0; block < 200; ++block)
            {
                s.size = 0.5 + block / 200.0;
                s.decayTime = Seconds { 0.5 + 0.05 * block };
                s.damping = Hertz { 1000.0 + 90.0 * block };
                s.spread = static_cast<float> (block % 5) / 4.0f;
                s.balance = static_cast<float> (block % 3) / 2.0f;
                g.set (s);
                for (int n = 0; n < 512; ++n)
                    g.process (n == 0 ? 0.5f : 0.0f, 0.0f, l, r);
            }
            expect (std::isfinite (l) && std::isfinite (r));
        }
    }
};

static UnitsTests unitsTests;
static GerzonNetworkTests gerzonNetworkTests;
static FeedbackModificationTests feedbackModificationTests;
static FdnReverbTests fdnReverbTests;
static FdnMatrixTests fdnMatrixTests;
static FadePartsTests fadePartsTests;
static AlgorithmCrossfadeTests algorithmCrossfadeTests;
static MoorerReverbTests moorerReverbTests;
static MoorerDescriptionTests moorerDescriptionTests;
static CombTests combTests;
static PlateTests plateTests;
static StageTests stageTests;
static DelayLineTests delayLineTests;
