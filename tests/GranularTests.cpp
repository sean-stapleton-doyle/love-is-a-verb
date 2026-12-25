#include "../Source/dsp/DelayLine.h"
#include "../Source/dsp/Envelopes.h"
#include "../Source/dsp/Grains.h"
#include "../Source/dsp/Plate.h"
#include "../Source/dsp/Granulator.h"
#include "../Source/dsp/Random.h"
#include "../Source/dsp/Units.h"
#include "../Source/algorithms/Plates.h"
#include "../Source/algorithms/Granulators.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

// Tests for grains, envelopes, the emitter and the cloud
// (docs/domain-model.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::units::literals;
using namespace liv::dsp;

namespace
{
    constexpr double rate = 48000.0;

    template <Envelope E>
    float worstAsymmetry (const E& e)
    {
        float worst = 0.0f;
        for (int i = 0; i <= 100; ++i)
        {
            const auto p = static_cast<float> (i) / 100.0f;
            worst = std::max (worst, std::abs (e.at (p) - e.at (1.0f - p)));
        }
        return worst;
    }

    template <Envelope E>
    float peak (const E& e)
    {
        float best = 0.0f;
        for (int i = 0; i <= 1000; ++i)
            best = std::max (best, e.at (static_cast<float> (i) / 1000.0f));
        return best;
    }

    // A history long enough for every setting the spec allows: the
    // granulator's own.
    History makeHistory (double seconds = liv::algorithms::granulator.history.value)
    {
        History history;
        history.prepare (toSamples (Seconds { seconds }, Hertz { rate }));
        return history;
    }
}

class HistoryTests : public juce::UnitTest
{
public:
    HistoryTests() : UnitTest ("History", "dsp") {}

    void runTest() override
    {
        beginTest ("it reads as a cleared delay line does, before, across and after a clear, with every interpolator");
        {
            // A clear in the middle: the line starts again from zeros, the
            // history only forgets.
            History history;
            DelayLine line;
            history.prepare (Samples { 250.0 });
            line.prepare (Samples { 250.0 });
            expectEquals (history.capacity().value, line.capacity().value);

            Random random { 4 };
            auto same = true;
            const auto compare = [&]<Interpolator I> (I)
            {
                for (int i = 0; i < 40; ++i)
                {
                    const auto d = I::minimumDelay + random.uniform() * (history.capacity().value - I::minimumDelay);
                    for (const auto delay : { d, std::floor (d) })
                    {
                        const auto a = history.read<I> (delay), b = line.read<I> (delay);
                        same = same && std::memcmp (&a, &b, sizeof (float)) == 0;
                    }
                }
            };
            for (int n = 0; n < 3000; ++n)
            {
                if (n == 700 || n == 1000 || n == 1003)
                {
                    history.reset();
                    line.reset();
                }
                compare (interpolation::None {});
                compare (interpolation::Linear {});
                compare (interpolation::Cubic {});
                compare (interpolation::Lagrange6 {});
                const auto x = static_cast<float> (random.bipolar()) + 2.0f;   // never 0, so old sound would show
                history.write (x);
                line.write (x);
            }
            expect (same);
        }

        beginTest ("clearing takes no longer at 192 kHz than at 48");
        {
            History history;
            history.prepare (toSamples (liv::algorithms::granulator.history, Hertz { 192000.0 }));
            const auto start = juce::Time::getHighResolutionTicks();
            for (int i = 0; i < 1000; ++i)
            {
                history.write (1.0f);
                history.reset();
            }
            // Writing 64 MB a thousand times would take seconds.
            expectLessThan (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start), 0.05);
        }
    }
};

static HistoryTests historyTests;

class EnvelopeTests : public juce::UnitTest
{
public:
    EnvelopeTests() : UnitTest ("Envelopes", "dsp") {}

    void runTest() override
    {
        // Beads' curve, with the bell moved to the middle
        // (docs/clouds-rings-beads.md, "Shape").
        const auto envelope = [] (float shape, double seconds) { return GrainEnvelope { shape, static_cast<int> (seconds * rate), rate }; };

        beginTest ("every shape starts and ends at 0 and stays between 0 and 1, for grains of 5 ms and 2 s");
        for (const auto seconds : { 0.005, 0.3, 2.0 })
            for (int i = 0; i <= 50; ++i)
            {
                const auto e = envelope (static_cast<float> (i) / 50.0f, seconds);
                expectEquals (e.at (0.0f), 0.0f);
                expectEquals (e.at (1.0f), 0.0f);
                auto lowest = 1.0f, highest = 0.0f, step = 0.0f, last = 0.0f;
                const auto count = static_cast<int> (seconds * rate) - 1;
                for (int n = 0; n <= count; ++n)
                {
                    const auto v = e.at (static_cast<float> (n) / static_cast<float> (count));
                    lowest = std::min (lowest, v);
                    highest = std::max (highest, v);
                    step = std::max (step, std::abs (v - last));
                    last = v;
                }
                expect (lowest >= 0.0f && highest <= 1.0f && highest > 0.95f);
                expectLessThan (step, 0.07f);   // the fastest attack is 0.5 ms, 24 samples
            }

        beginTest ("0 is a square, 1/3 a decay, 0.5 a symmetric bell, 1 the decay's reverse");
        {
            const auto square = envelope (0.0f, 1.0);
            for (const auto p : { 0.01f, 0.5f, 0.98f })
                expectEquals (square.at (p), 1.0f);

            const auto decay = envelope (1.0f / 3.0f, 1.0);
            for (int i = 1; i < 100; ++i)
                expect (decay.at (static_cast<float> (i + 1) / 100.0f) < decay.at (static_cast<float> (i) / 100.0f), "it falls");
            expectWithinAbsoluteError (decay.at (0.5f), 0.0625f, 0.001f);

            const auto bell = envelope (0.5f, 0.3);
            expectLessThan (worstAsymmetry (bell), 1.0e-5f);
            expectWithinAbsoluteError (peak (bell), 1.0f, 1.0e-6f);
            expectWithinAbsoluteError (bell.at (0.25f), 0.5f, 1.0e-5f);

            // It rises all the way to its release, 10 ms before the end.
            const auto reverse = envelope (1.0f, 1.0);
            expectWithinAbsoluteError (reverse.at (0.99f), 1.0f, 1.0e-3f);
            expectWithinAbsoluteError (reverse.at (0.495f), 0.5f, 1.0e-3f);
        }

        beginTest ("its RMS is that of its samples");
        for (const auto shape : { 0.0f, 0.2f, 1.0f / 3.0f, 0.5f, 0.8f, 1.0f })
        {
            const auto e = envelope (shape, 0.3);
            auto sum = 0.0;
            for (int i = 0; i < 10000; ++i)
                sum += std::pow (static_cast<double> (e.at ((static_cast<float> (i) + 0.5f) / 10000.0f)), 2.0);
            expectWithinAbsoluteError (e.rms(), std::sqrt (sum / 10000.0), 0.005);
        }
    }
};

class RandomTests : public juce::UnitTest
{
public:
    RandomTests() : UnitTest ("Random", "dsp") {}

    void runTest() override
    {
        beginTest ("a seed repeats exactly");
        {
            Random a { 42 }, b { 42 }, c { 43 };
            bool same = true, differs = false;
            for (int i = 0; i < 1000; ++i)
            {
                const auto x = a.nextBits();
                same = same && x == b.nextBits();
                differs = differs || x != c.nextBits();
            }
            expect (same, "same seed, same numbers");
            expect (differs, "another seed, other numbers");
        }

        beginTest ("uniform, bipolar and exponential have the right ranges and means");
        {
            Random r { 7 };
            constexpr int n = 200000;
            double uniformSum = 0.0, bipolarSum = 0.0, expSum = 0.0;
            bool inRange = true;
            for (int i = 0; i < n; ++i)
            {
                const auto u = r.uniform();
                const auto b = r.bipolar();
                const auto e = r.exponential (3.0);
                inRange = inRange && u >= 0.0 && u < 1.0 && b >= -1.0 && b < 1.0 && e >= 0.0;
                uniformSum += u;
                bipolarSum += b;
                expSum += e;
            }
            expect (inRange);
            expectWithinAbsoluteError (uniformSum / n, 0.5, 0.01);
            expectWithinAbsoluteError (bipolarSum / n, 0.0, 0.01);
            expectWithinAbsoluteError (expSum / n, 3.0, 0.05);
        }
    }
};

class GrainTests : public juce::UnitTest
{
public:
    GrainTests() : UnitTest ("Grains, emitter and cloud", "dsp") {}

    void runTest() override
    {
        const ProcessContext context { rate, 512 };

        beginTest ("a grain at rate 1 reads its source position, shaped by its envelope");
        {
            // A constant history of 1: the grain's output is its envelope.
            auto history = makeHistory (0.1);
            for (int i = 0; i < 4000; ++i)
                history.write (1.0f);

            Grain grain;
            const GrainEnvelope envelope { 0.2f, 1001, rate };
            grain.start ({ 100.0, 1001, 1.0, 0.0f, envelope });

            float worst = 0.0f;
            int samples = 0;
            while (! grain.finished())
            {
                float l = 0.0f, r = 0.0f;
                const auto phase = static_cast<float> (samples) / 1000.0f;
                grain.process<interpolation::Cubic> (history, l, r);
                // Centred, each side reads its own channel in full.
                worst = std::max (worst, std::abs (l - envelope.at (phase)));
                expectWithinAbsoluteError (l, r, 1.0e-6f);
                history.write (1.0f);
                ++samples;
            }
            expectEquals (samples, 1001);
            expectLessThan (worst, 1.0e-5f);
        }

        beginTest ("a grain at rate 1 delays an impulse by its source position");
        {
            auto history = makeHistory (0.1);
            Grain grain;
            grain.start ({ 300.0, 1000, 1.0, -1.0f, { 0.0f, 1000, rate } });

            int heardAt = -1;
            for (int n = 0; n < 1000; ++n)
            {
                float l = 0.0f, r = 0.0f;
                grain.process<interpolation::Cubic> (history, l, r);
                if (std::abs (l) > 1.0e-3f && heardAt < 0)
                    heardAt = n;
                expectEquals (r, 0.0f);   // panned hard left
                history.write (n == 200 ? 1.0f : 0.0f);
            }
            // Written at n = 200, read 300 samples later.
            expectEquals (heardAt, 500);
        }

        beginTest ("a grain at rate 2 plays its source an octave up");
        {
            // 500 Hz in the history: the grain should hear 1 kHz.
            auto history = makeHistory (1.0);
            auto phase = 0.0;
            for (int i = 0; i < 40000; ++i)
            {
                history.write (static_cast<float> (std::sin (phase)));
                phase += 2.0 * std::numbers::pi * 500.0 / rate;
            }

            Grain grain;
            const GrainSpec spec { 20000.0, 9600, 2.0, 0.0f, { 0.0f, 9600, rate } };
            expect (readsInside<interpolation::Cubic> (spec, history.capacity().value));
            grain.start (spec);

            int crossings = 0;
            float last = 0.0f;
            for (int n = 0; n < 9600; ++n)
            {
                float l = 0.0f, r = 0.0f;
                grain.process<interpolation::Cubic> (history, l, r);
                // Count in the flat middle of the square only.
                if (n >= 2400 && n < 7200 && ((last < 0.0f) != (l < 0.0f)))
                    ++crossings;
                last = l;
                history.write (static_cast<float> (std::sin (phase)));
                phase += 2.0 * std::numbers::pi * 500.0 / rate;
            }
            // 4800 samples is 0.1 s: 100 cycles of 1 kHz, 200 crossings.
            expectWithinAbsoluteError (crossings, 200, 2);
        }

        beginTest ("a reversed grain reads its source backwards");
        {
            // A rising ramp goes into the history, one step a sample. A grain
            // at rate 1 hears it rise; reversed, at -1, it hears it fall.
            constexpr float step = 1.0e-4f;
            const auto slopeAt = [] (double playbackRate)
            {
                auto history = makeHistory (1.0);
                auto value = 0.0f;
                for (int i = 0; i < 40000; ++i)
                    history.write (value += step);

                Grain grain;
                // Reversed, the read falls 2 x 9600 samples further behind.
                const GrainSpec spec { 1000.0, 9600, playbackRate, 0.0f, { 0.0f, 9600, rate } };
                grain.start (spec);

                auto first = 0.0f, last = 0.0f;
                for (int n = 0; n < 9600; ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    grain.process<interpolation::Cubic> (history, l, r);
                    // Well inside the flat middle of the square.
                    if (n == 3000)
                        first = l;
                    if (n == 6600)
                        last = l;
                    history.write (value += step);
                }
                return (last - first) / 3600.0f;
            };

            expectWithinAbsoluteError (slopeAt (1.0), step, 1.0e-6f);
            expectWithinAbsoluteError (slopeAt (-1.0), -step, 1.0e-6f);
            expect (readsInside<interpolation::Cubic> (GrainSpec { 1000.0, 9600, -1.0, 0.0f, { 0.0f, 9600, rate } }, makeHistory (1.0).capacity().value));
        }

        // Asynchronous births are a Poisson process: n grains are counted
        // to within about 1/sqrt(n). Running for at least 10 s and 10,000
        // grains puts 5% at five standard deviations or more.
        beginTest ("over 10 s and 10,000 grains the mean density is within 5% of the setting");
        for (const auto timing : { Timing::even, Timing::random })
        {
            for (const auto density : { 5.0, 50.0, 200.0 })
            {
                Emitter<> emitter;
                emitter.prepare (context, makeHistory().capacity());
                EmitterSettings s;
                s.density = Hertz { density };
                s.timing = timing;
                emitter.set (s);

                const auto seconds = std::max (10.0, 10000.0 / density);
                int born = 0;
                GrainSpec spec;
                for (int n = 0; n < static_cast<int> (seconds * rate); ++n)
                    born += emitter.next (spec) ? 1 : 0;

                expectWithinAbsoluteError (static_cast<double> (born) / seconds, density, 0.05 * density);
            }
        }

        beginTest ("no grain breaks the read invariants, whatever the settings");
        {
            const auto history = makeHistory();
            const auto capacity = history.capacity().value;
            Random pick { 99 };
            int checked = 0;
            bool allInside = true;

            for (int trial = 0; trial < 200; ++trial)
            {
                Emitter<> emitter;
                emitter.prepare (context, history.capacity());
                emitter.reset (static_cast<std::uint64_t> (trial + 1));
                // Every other trial draws for a frozen history, whose head
                // doesn't move (docs/grains.md, "Freeze").
                const auto headStep = trial % 2 == 0 ? 1.0 : 0.0;
                emitter.setHeadStep (headStep);

                // Spread over the spec's ranges, ends included.
                EmitterSettings s;
                s.duration = Seconds { 0.005 + 1.995 * pick.uniform() };
                s.density = Hertz { 200.0 };
                s.position = Seconds { 6.0 * pick.uniform() };
                s.positionSpray = Seconds { 2.0 * pick.uniform() };
                s.pitch = static_cast<float> (12.0 * pick.bipolar());
                s.pitchSpray = static_cast<float> (12.0 * pick.uniform());
                s.reverse = static_cast<float> (pick.uniform());
                // The ends of the ranges: Duration 2 s, Position 0 and 6 s,
                // spray 2 s, two octaves up and down, forwards and reversed.
                if (trial < 8)
                {
                    s.reverse = trial < 4 ? 0.0f : 1.0f;
                    s.position = Seconds { trial % 2 == 0 ? 0.0 : 6.0 };
                    s.positionSpray = Seconds { 2.0 };
                    s.pitch = trial % 4 < 2 ? 12.0f : -12.0f;
                    s.pitchSpray = 12.0f;
                    s.duration = Seconds { 2.0 };
                }
                emitter.set (s);

                GrainSpec spec;
                for (int n = 0; n < 4800; ++n)
                {
                    if (emitter.next (spec))
                    {
                        allInside = allInside && readsInside<interpolation::Cubic> (spec, capacity, headStep);
                        ++checked;
                    }
                }
                expectEquals (static_cast<int> (emitter.refused()), 0);
            }
            expect (allInside, "every grain reads inside the history");
            expectGreaterThan (checked, 1000);
        }

        beginTest ("Reverse sets the share of grains read backwards");
        {
            const auto shareAt = [&context] (float reverse)
            {
                Emitter<> emitter;
                emitter.prepare (context, makeHistory().capacity());
                EmitterSettings s;
                s.density = 200_Hz;
                s.reverse = reverse;
                emitter.set (s);

                int born = 0, reversed = 0;
                GrainSpec spec;
                while (born < 10000)
                    if (emitter.next (spec))
                    {
                        ++born;
                        if (spec.rate < 0.0)
                            ++reversed;
                    }
                return static_cast<double> (reversed) / born;
            };

            expectEquals (shareAt (0.0f), 0.0);
            expectEquals (shareAt (1.0f), 1.0);
            expectWithinAbsoluteError (shareAt (0.25f), 0.25, 0.02);
        }

        beginTest ("position spray spreads around the set position");
        {
            Emitter<> emitter;
            emitter.prepare (context, makeHistory().capacity());
            EmitterSettings s;
            s.position = 200_ms;
            s.positionSpray = 50_ms;
            emitter.set (s);

            double lowest = 1.0e9, highest = 0.0, sum = 0.0;
            int count = 0;
            GrainSpec spec;
            for (int n = 0; n < static_cast<int> (10.0 * rate); ++n)
            {
                if (emitter.next (spec))
                {
                    lowest = std::min (lowest, spec.position);
                    highest = std::max (highest, spec.position);
                    sum += spec.position;
                    ++count;
                }
            }
            expectGreaterOrEqual (lowest, 0.15 * rate);
            expectLessOrEqual (highest, 0.25 * rate);
            expectWithinAbsoluteError (sum / count / rate, 0.2, 0.005);
        }

        beginTest ("the same seed births the same grains");
        {
            const auto run = [&] (std::uint64_t seed)
            {
                Emitter<> emitter;
                emitter.prepare (context, makeHistory().capacity());
                emitter.reset (seed);
                EmitterSettings s;
                s.pitchSpray = 3.0f;
                emitter.set (s);
                double fingerprint = 0.0;
                GrainSpec spec;
                for (int n = 0; n < 48000; ++n)
                    if (emitter.next (spec))
                        fingerprint = fingerprint * 1.000001 + spec.position + spec.rate + static_cast<double> (spec.pan) + static_cast<double> (n);
                return fingerprint;
            };
            expectEquals (run (5), run (5));
            expectNotEquals (run (5), run (6));
        }

        beginTest ("the cloud never holds more than its capacity, and counts what it drops");
        {
            auto history = makeHistory();
            Cloud<16> cloud;
            Emitter<> emitter;
            emitter.prepare (context, history.capacity());
            EmitterSettings s;
            s.density = 200_Hz;
            s.duration = 200_ms;   // fill factor 40, far over 16
            emitter.set (s);

            std::size_t most = 0;
            GrainSpec spec;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                if (emitter.next (spec))
                    cloud.spawn (spec);
                float l = 0.0f, r = 0.0f;
                cloud.process (history, l, r);
                history.write (0.0f);
                most = std::max (most, cloud.liveCount());
            }
            expectEquals (most, std::size_t { 16 });
            expectGreaterThan (static_cast<int> (cloud.dropped()), 0);
        }

        beginTest ("finished grains leave the cloud");
        {
            auto history = makeHistory (0.1);
            Cloud<8> cloud;
            for (int i = 0; i < 8; ++i)
                expect (cloud.spawn ({ 10.0, 100 + 10 * i, 1.0, 0.0f, { 0.5f, 100 + 10 * i, rate } }));
            expect (! cloud.spawn ({ 10.0, 100, 1.0, 0.0f, { 0.0f, 100, rate } }));
            expectEquals (static_cast<int> (cloud.dropped()), 1);

            for (int n = 0; n < 100; ++n)
            {
                float l = 0.0f, r = 0.0f;
                cloud.process (history, l, r);
                history.write (0.0f);
            }
            expectEquals (cloud.liveCount(), std::size_t { 7 });

            for (int n = 0; n < 100; ++n)
            {
                float l = 0.0f, r = 0.0f;
                cloud.process (history, l, r);
                history.write (0.0f);
            }
            expectEquals (cloud.liveCount(), std::size_t { 0 });
        }

        beginTest ("a cloud's output is the sum of its grains");
        {
            auto history = makeHistory (0.1);
            for (int i = 0; i < 4000; ++i)
                history.write (1.0f);

            Cloud<4> cloud;
            cloud.spawn ({ 50.0, 401, 1.0, -1.0f, { 0.0f, 401, rate } });
            cloud.spawn ({ 50.0, 401, 1.0, 1.0f, { 0.0f, 401, rate } });

            // Half way through, each grain is at 1; one is hard left,
            // one hard right, and each brings both channels to its side.
            float l = 0.0f, r = 0.0f;
            for (int n = 0; n <= 200; ++n)
            {
                cloud.process (history, l, r);
                history.write (1.0f);
            }
            expectWithinAbsoluteError (l, 2.0f, 1.0e-5f);
            expectWithinAbsoluteError (r, 2.0f, 1.0e-5f);
        }

        beginTest ("a grain pans a stereo history by crossfeed, keeping the power of the two sides");
        {
            // The left history holds 1 and the right 0, then the other way
            // round: the four gains of the pan.
            for (const auto pan : { -1.0f, -0.4f, 0.0f, 0.7f, 1.0f })
            {
                auto ones = makeHistory (0.1), zeros = makeHistory (0.1);
                for (int i = 0; i < 4000; ++i)
                {
                    ones.write (1.0f);
                    zeros.write (0.0f);
                }
                const auto middle = [&] (const History& a, const History& b)
                {
                    Grain grain;
                    grain.start ({ 1000.0, 401, 0.0, pan, { 0.0f, 401, rate } });
                    float l = 0.0f, r = 0.0f;
                    for (int n = 0; n <= 200; ++n)
                    {
                        l = r = 0.0f;
                        grain.process<interpolation::Cubic> (a, b, l, r, 0.0);
                    }
                    return std::pair { l, r };
                };
                const auto [ll, rl] = middle (ones, zeros);
                const auto [lr, rr] = middle (zeros, ones);
                expectWithinAbsoluteError (ll * ll + rl * rl + lr * lr + rr * rr, 2.0f, 1.0e-4f);
                expectWithinAbsoluteError (pan <= 0.0f ? ll : rr, 1.0f, 1.0e-5f);
                expectWithinAbsoluteError (pan <= 0.0f ? rl : lr, 0.0f, 1.0e-6f);
                if (pan == 0.0f)
                    expectWithinAbsoluteError (lr, 0.0f, 1.0e-6f);
            }
        }
    }
};

class GranulatorTests : public juce::UnitTest
{
public:
    GranulatorTests() : UnitTest ("Granulator", "dsp") {}

    void runTest() override
    {
        const ProcessContext context { rate, 512 };

        beginTest ("the DC blocker removes a constant and passes a tone");
        {
            DcBlocker blocker { 20_Hz };
            blocker.prepare (context);
            float last = 1.0f;
            for (int n = 0; n < static_cast<int> (rate); ++n)
                last = blocker.process (1.0f);
            expectLessThan (std::abs (last), 1.0e-3f);

            blocker.reset();
            float peakOut = 0.0f;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                const auto y = blocker.process (static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * n / rate)));
                if (n > static_cast<int> (rate) / 2)
                    peakOut = std::max (peakOut, std::abs (y));
            }
            expectWithinAbsoluteError (peakOut, 1.0f, 1.0e-3f);
        }

        beginTest ("descriptions are checked: a history too short for 60 s + 2 s and a reversed 2 s grain is refused");
        {
            expect (isValid (liv::algorithms::granulator));
            auto shortHistory = liv::algorithms::granulator;
            shortHistory.history = 65.9_s;
            expect (! isValid (shortHistory));
            auto badLimit = liv::algorithms::granulator;
            badLimit.feedbackKnee = badLimit.feedbackCeiling;
            expect (! isValid (badLimit));
        }

        beginTest ("Grain amount 0 is bit-identical to the plate alone");
        {
            Granulator pre { liv::algorithms::granulator };
            pre.prepare (context);
            pre.set (EmitterSettings {});

            Plate alone { liv::algorithms::dattorroPlate }, fed { liv::algorithms::dattorroPlate };
            alone.prepare (context);
            fed.prepare (context);

            Random noise { 3 };
            bool identical = true;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                const auto l = static_cast<float> (noise.bipolar());
                const auto r = static_cast<float> (noise.bipolar());
                float al = 0.0f, ar = 0.0f, fl = 0.0f, fr = 0.0f;
                alone.process (l, r, al, ar);
                fed.processMono (pre.process (0.5f * (l + r), 0.0f), fl, fr);
                identical = identical && std::memcmp (&al, &fl, sizeof (float)) == 0
                                      && std::memcmp (&ar, &fr, sizeof (float)) == 0;
            }
            expect (identical, "every sample has the same bits");
            expectEquals (static_cast<int> (pre.liveGrains()), 0);
        }

        beginTest ("centred grains: the stereo call's average is the mono call's output");
        {
            Granulator mono { liv::algorithms::granulator }, stereo { liv::algorithms::granulator };
            mono.prepare (context);
            stereo.prepare (context);
            EmitterSettings s;
            s.width = 0.0f;
            mono.set (s);
            stereo.set (s);

            Random noise { 5 };
            double largest = 0.0;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                const auto l = static_cast<float> (noise.bipolar());
                const auto r = static_cast<float> (noise.bipolar());
                const auto m = mono.process (0.5f * (l + r), 0.7f);
                float sl = 0.0f, sr = 0.0f;
                stereo.processStereo (l, r, 0.7f, sl, sr);
                largest = std::max (largest, static_cast<double> (std::abs (0.5f * (sl + sr) - m)));
            }
            expectLessThan (largest, 1.0e-5);
        }

        beginTest ("at Grain amount 0 the stereo call passes both channels unchanged");
        {
            Granulator pre { liv::algorithms::granulator };
            pre.prepare (context);
            pre.set (EmitterSettings {});
            float l = 0.0f, r = 0.0f;
            pre.processStereo (0.25f, -0.5f, 0.0f, l, r);
            expectEquals (l, 0.25f);
            expectEquals (r, -0.5f);
        }

        beginTest ("at Grain amount 1 the grains repeat the input from their source position");
        {
            Granulator pre { liv::algorithms::granulator };
            pre.prepare (context);
            EmitterSettings s;
            s.position = 300_ms;
            s.positionSpray = 0_ms;
            s.width = 0.0f;
            pre.set (s);

            // A 100 ms burst of 1 kHz, then silence: the grains bring it back 300 ms later.
            double early = 0.0, onTime = 0.0;
            for (int n = 0; n < static_cast<int> (0.6 * rate); ++n)
            {
                const auto x = n < static_cast<int> (0.1 * rate) ? static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * n / rate)) : 0.0f;
                const auto y = static_cast<double> (pre.process (x, 1.0f));
                if (n >= static_cast<int> (0.15 * rate) && n < static_cast<int> (0.25 * rate))
                    early += y * y;
                if (n >= static_cast<int> (0.32 * rate) && n < static_cast<int> (0.38 * rate))
                    onTime += y * y;
            }
            expectLessThan (early, 1.0e-6);
            expectGreaterThan (onTime, 100.0 * (early + 1.0e-9));
            expectGreaterThan (onTime / (0.06 * rate), 0.05);   // mean power of a sine is 0.5; grains keep a good part
        }

        // The new defaults' cloud (docs/grains.md, "Ranges and defaults").
        const auto washSettings = []
        {
            EmitterSettings s;
            s.duration = 300_ms;
            s.density = 12_Hz;
            s.position = 400_ms;
            s.positionSpray = 300_ms;
            s.shape = 0.5f;
            s.width = 0.7f;
            return s;
        };

        beginTest ("at Feedback 0, or with the grains off, the history holds only the source");
        {
            for (const auto on : { true, false })
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                g.set (washSettings());
                g.setFeedback (on ? 0.0f : 1.0f);

                Random noise { 8 };
                std::vector<float> source, sourceRight;
                for (int n = 0; n < static_cast<int> (2.0 * rate); ++n)
                {
                    const auto l = static_cast<float> (noise.bipolar()), r = static_cast<float> (noise.bipolar());
                    float cl = 0.0f, cr = 0.0f;
                    g.processCloud (l, r, on, cl, cr);
                    source.push_back (l);
                    sourceRight.push_back (r);
                }

                auto largest = 0.0f;
                for (int k = 1; k <= static_cast<int> (rate); ++k)
                {
                    const auto at = source.size() - static_cast<std::size_t> (k);
                    largest = std::max (largest, std::abs (g.historyLine (0).read<interpolation::Linear> (k) - source[at]));
                    largest = std::max (largest, std::abs (g.historyLine (1).read<interpolation::Linear> (k) - sourceRight[at]));
                }
                expectEquals (largest, 0.0f);
            }
        }

        // The cloud's RMS over [from, from + 1) s after a 0.5 s burst, and
        // the history's peak once the burst has passed.
        const auto washAfterBurst = [&context, &washSettings] (float feedback, double from)
        {
            Granulator g { liv::algorithms::granulator };
            g.prepare (context);
            g.set (washSettings());
            g.setFeedback (feedback);

            Random noise { 4 };
            auto sum = 0.0;
            auto historyPeak = 0.0f;
            for (int n = 0; n < static_cast<int> ((from + 1.0) * rate); ++n)
            {
                const auto x = n < static_cast<int> (0.5 * rate) ? static_cast<float> (0.3 * noise.bipolar()) : 0.0f;
                float cl = 0.0f, cr = 0.0f;
                g.processCloud (x, x, true, cl, cr);
                if (n >= static_cast<int> (0.5 * rate))
                    historyPeak = std::max (historyPeak, std::abs (g.historyLine().read<interpolation::Linear> (1.0)));
                if (n >= static_cast<int> (from * rate))
                    sum += 0.25 * static_cast<double> (cl + cr) * static_cast<double> (cl + cr);
            }
            return std::pair { std::sqrt (sum / rate), historyPeak };
        };

        beginTest ("at Feedback 1 a burst sustains for 10 s, and the soft limit holds the history");
        {
            const auto [early, peakEarly] = washAfterBurst (1.0f, 1.0);
            const auto [late, peakLate] = washAfterBurst (1.0f, 9.0);
            expectGreaterThan (late, 0.3 * early);
            expectLessOrEqual (std::max (peakEarly, peakLate), liv::algorithms::granulator.feedbackCeiling);
            logMessage ("Feedback 1: RMS " + juce::String (early, 4) + " at 1 s, " + juce::String (late, 4) + " at 9 s; history peak " + juce::String (peakLate, 3));
        }

        beginTest ("at Feedback 0.5 a burst dies away");
        {
            const auto [early, peakEarly] = washAfterBurst (0.5f, 1.0);
            const auto [late, peakLate] = washAfterBurst (0.5f, 9.0);
            expectLessThan (late, 0.01 * early);
        }

        beginTest ("the pan's gain a pass is counted: the wash holds the same level whatever the source's width or the spray");
        {
            // Below the soft limit, at a gain a pass of about 1: the level a
            // few passes on, against the burst's, for a mono and a wide burst
            // and for centred and fully sprayed grains. Dense short grains,
            // so that the mean is what shows.
            const auto fallDb = [&context] (float spray, bool wide)
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.duration = 100_ms;
                s.density = 200_Hz;
                s.position = 300_ms;
                s.positionSpray = 200_ms;
                s.shape = 0.5f;
                s.width = spray;
                g.set (s);
                g.setFeedback (1.0f / liv::algorithms::granulator.largestFeedbackGain);

                Random noise { 9 };
                auto early = 0.0, late = 0.0;
                for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
                {
                    const auto t = n / rate;
                    const auto x = t < 1.0 ? static_cast<float> (0.05 * noise.bipolar()) : 0.0f;
                    const auto y = t < 1.0 && wide ? static_cast<float> (0.05 * noise.bipolar()) : x;
                    float l = 0.0f, r = 0.0f;
                    g.processCloud (x, y, true, l, r);
                    const auto power = static_cast<double> (l * l + r * r);
                    if (t >= 1.5 && t < 2.0)
                        early += power;
                    if (t >= 3.5)
                        late += power;
                }
                return 10.0 * std::log10 (late / early);
            };

            for (const auto spray : { 0.0f, 0.7f, 1.0f })
                for (const auto wide : { false, true })
                {
                    const auto db = fallDb (spray, wide);
                    logMessage ("gain 1 a pass, spray " + juce::String (spray, 1) + (wide ? ", wide: " : ", mono: ") + juce::String (db, 2) + " dB over 2 s");
                    expectWithinAbsoluteError (db, 0.0, 6.0);
                }
        }

        beginTest ("a left-only source stays left, through the feedback too");
        {
            Granulator g { liv::algorithms::granulator };
            g.prepare (context);
            auto s = washSettings();
            s.width = 0.0f;
            g.set (s);
            g.setFeedback (0.8f);
            Random noise { 4 };
            auto left = 0.0, right = 0.0, historyRight = 0.0;
            for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
            {
                float l = 0.0f, r = 0.0f;
                g.processCloud (n < static_cast<int> (0.5 * rate) ? static_cast<float> (0.3 * noise.bipolar()) : 0.0f, 0.0f, true, l, r);
                left += static_cast<double> (std::abs (l));
                right += static_cast<double> (std::abs (r));
                historyRight += static_cast<double> (std::abs (g.historyLine (1).read<interpolation::Linear> (1.0)));
            }
            expectGreaterThan (left, 1.0);
            expectEquals (right, 0.0);
            expectEquals (historyRight, 0.0);
        }

        beginTest ("the limit on the feedback is linked: it doesn't move the image");
        {
            SoftLimiter limiter;
            limiter.prepare (rate, 0.2);
            limiter.setShape (0.5f, 1.0f);
            auto l = 3.0f, r = 1.0f;
            limiter.processStereo (l, r);
            expectLessOrEqual (l, 1.0f);
            expectWithinAbsoluteError (l / r, 3.0f, 1.0e-5f);
        }

        beginTest ("Tone darkens the repeats more each pass, and at 20 kHz changes nothing");
        {
            // One cloud a repeat: position 500 ms, no spray, so the passes
            // follow each other every 500 ms.
            const auto run = [&context] (bool setsTone, double cutoff)
            {
                auto g = std::make_unique<Granulator> (liv::algorithms::granulator);
                g->prepare (context);
                EmitterSettings s;
                s.duration = 50_ms;
                s.density = 100_Hz;
                s.position = 500_ms;
                s.positionSpray = 0_ms;
                s.width = 0.0f;
                g->set (s);
                g->setFeedback (0.6f);
                if (setsTone)
                    g->setTone (Hertz { cutoff });
                Random noise { 12 };
                std::vector<float> out;
                for (int n = 0; n < static_cast<int> (2.5 * rate); ++n)
                {
                    const auto x = n < static_cast<int> (0.2 * rate) ? static_cast<float> (0.3 * noise.bipolar()) : 0.0f;
                    float l = 0.0f, r = 0.0f;
                    g->processCloud (x, x, true, l, r);
                    out.push_back (l);
                }
                return out;
            };

            expect (run (false, 0.0) == run (true, 20000.0), "20 kHz is bit-identical to no filter");

            // The energy above 4 kHz against that below 1 kHz, in a pass.
            const auto dark = run (true, 2000.0);
            const auto brightness = [&context, &dark] (int pass)
            {
                OnePoleLowpass low { 1000_Hz }, below { 4000_Hz };
                low.prepare (context);
                below.prepare (context);
                auto lows = 0.0, highs = 0.0;
                for (int n = static_cast<int> (0.5 * pass * rate); n < static_cast<int> ((0.5 * pass + 0.4) * rate); ++n)
                {
                    const auto x = dark[static_cast<std::size_t> (n)];
                    const auto a = low.process (x), b = x - below.process (x);
                    lows += static_cast<double> (a * a);
                    highs += static_cast<double> (b * b);
                }
                return 10.0 * std::log10 (highs / lows);
            };
            const auto first = brightness (1), second = brightness (2), third = brightness (3);
            logMessage ("Tone 2 kHz, highs against lows: " + juce::String (first, 1) + ", " + juce::String (second, 1) + ", " + juce::String (third, 1) + " dB, pass by pass");
            expectLessThan (second, first - 3.0);
            expectLessThan (third, second - 3.0);
        }

        beginTest ("Diffusion: 0 is untouched, 1 keeps the level and spreads an impulse");
        {
            const auto run = [&context] (float amount, bool impulse, double seconds)
            {
                auto g = std::make_unique<Granulator> (liv::algorithms::granulator);
                if (amount >= 0.0f)
                    g->setDiffusion (amount);
                g->prepare (context);
                EmitterSettings s;
                s.duration = 100_ms;
                s.density = 100_Hz;
                s.position = 200_ms;
                s.positionSpray = 0_ms;
                s.width = 0.0f;
                g->set (s);
                Random noise { 14 };
                std::vector<float> out;
                for (int n = 0; n < static_cast<int> (seconds * rate); ++n)
                {
                    const auto x = impulse ? (n == static_cast<int> (0.5 * rate) ? 1.0f : 0.0f) : static_cast<float> (noise.bipolar());
                    float l = 0.0f, r = 0.0f;
                    g->processCloud (x, x, true, l, r);
                    out.push_back (l);
                }
                return out;
            };
            const auto rms = [] (const std::vector<float>& x)
            {
                auto sum = 0.0;
                for (const auto v : x)
                    sum += static_cast<double> (v * v);
                return std::sqrt (sum / static_cast<double> (x.size()));
            };

            const auto plain = run (-1.0f, false, 5.0);
            expect (plain == run (0.0f, false, 5.0), "Diffusion 0 is bit-identical to no diffuser");
            const auto full = 20.0 * std::log10 (rms (run (1.0f, false, 5.0)) / rms (plain));
            const auto half = 20.0 * std::log10 (rms (run (0.5f, false, 5.0)) / rms (plain));
            logMessage ("Diffusion against none: " + juce::String (full, 2) + " dB at 1, " + juce::String (half, 2) + " dB at 0.5");
            expectWithinAbsoluteError (full, 0.0, 1.0);

            // The span of samples within 40 dB of the loudest.
            const auto spanMs = [] (const std::vector<float>& x)
            {
                auto top = 0.0f;
                for (const auto v : x)
                    top = std::max (top, std::abs (v));
                const auto loud = [top] (float v) { return std::abs (v) > 0.01f * top; };
                const auto from = std::find_if (x.begin(), x.end(), loud);
                const auto to = std::find_if (x.rbegin(), x.rend(), loud).base();
                return 1000.0 * static_cast<double> (to - from) / rate;
            };
            expectLessThan (spanMs (run (0.0f, true, 1.0)), 5.0);
            expectGreaterThan (spanMs (run (1.0f, true, 1.0)), 10.0);
        }

        beginTest ("the Freeze send is Feedback, faded in and out over 10 ms, and ignores the mute");
        {
            Granulator g { liv::algorithms::granulator };
            g.setFeedback (0.6f);
            g.prepare (context);
            g.set (washSettings());
            auto largestStep = 0.0f, last = 0.0f;
            const auto run = [&] (double seconds)
            {
                for (int n = 0; n < static_cast<int> (seconds * rate); ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    g.processCloud (0.0f, 0.0f, true, l, r);
                    largestStep = std::max (largestStep, std::abs (g.freezeSend() - last));
                    last = g.freezeSend();
                }
                return last;
            };
            expectEquals (run (0.1), 0.0f);
            g.setMuted (true);
            expectEquals (run (0.1), 0.0f);
            g.setMuted (false);
            g.setFreeze (true);
            expectWithinAbsoluteError (run (0.005), 0.3f, 0.01f);
            expectEquals (run (0.02), 0.6f);
            g.setMuted (true);
            expectEquals (run (0.1), 0.6f);
            g.setFreeze (false);
            expectEquals (run (0.02), 0.0f);
            expectLessThan (largestStep, 0.002f);
        }

        beginTest ("after Freeze the history doesn't change, and the grains still play");
        {
            Granulator g { liv::algorithms::granulator };
            g.prepare (context);
            g.set (washSettings());

            Random noise { 6 };
            const auto run = [&g, &noise] (double seconds, bool withInput)
            {
                auto sum = 0.0;
                const auto count = static_cast<int> (seconds * rate);
                for (int n = 0; n < count; ++n)
                {
                    const auto x = withInput ? static_cast<float> (0.3 * noise.bipolar()) : 0.0f;
                    float cl = 0.0f, cr = 0.0f;
                    g.processCloud (x, x, true, cl, cr);
                    sum += 0.25 * static_cast<double> (cl + cr) * static_cast<double> (cl + cr);
                }
                return std::sqrt (sum / count);
            };

            const auto playing = run (2.0, true);
            g.setFreeze (true);
            run (0.02, true);   // past the 10 ms fade

            std::vector<float> held;
            for (int k = 1; k <= static_cast<int> (rate); ++k)
                held.push_back (g.historyLine().read<interpolation::Linear> (k));

            const auto frozen = run (3.0, true);
            auto changed = 0.0f;
            for (int k = 1; k <= static_cast<int> (rate); ++k)
                changed = std::max (changed, std::abs (g.historyLine().read<interpolation::Linear> (k) - held[static_cast<std::size_t> (k - 1)]));
            expectEquals (changed, 0.0f);
            expectGreaterThan (frozen, 0.3 * playing);

            // Off again: the history records once more.
            g.setFreeze (false);
            run (0.5, true);
            expectGreaterThan (std::abs (g.historyLine().read<interpolation::Linear> (1.0)), 0.0f);
        }

        beginTest ("freezing and thawing don't click");
        {
            // A smooth 200 Hz tone, read close behind the write head, so
            // grains cross the seam where the head stopped and started.
            const auto largestStep = [&context] (bool freezes)
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.duration = 80_ms;
                s.density = 50_Hz;
                s.position = 40_ms;
                s.positionSpray = 30_ms;
                s.shape = 0.2f;
                s.width = 0.0f;
                g.set (s);

                auto last = 0.0f, largest = 0.0f;
                for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
                {
                    if (freezes && n == static_cast<int> (1.0 * rate))
                        g.setFreeze (true);
                    if (freezes && n == static_cast<int> (1.7 * rate))
                        g.setFreeze (false);
                    const auto x = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 200.0 * n / rate + 0.3 * n / rate));
                    float cl = 0.0f, cr = 0.0f;
                    g.processCloud (x, x, true, cl, cr);
                    if (n > static_cast<int> (0.2 * rate))
                        largest = std::max (largest, std::abs (cl - last));
                    last = cl;
                }
                return largest;
            };

            const auto plain = largestStep (false);
            const auto frozen = largestStep (true);
            expectLessOrEqual (frozen, 1.5f * plain);
            logMessage ("largest step: " + juce::String (plain, 4) + " playing, " + juce::String (frozen, 4) + " with Freeze on and off");
        }

        beginTest ("at the longest Buffer a click comes back 60 s later, forwards and reversed");
        {
            for (const auto reverse : { 0.0f, 1.0f })
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.duration = 0.1_s;
                s.density = Hertz { 20.0 };
                s.timing = Timing::even;
                s.position = 60_s;
                s.positionSpray = 0_s;
                s.width = 0.0f;
                s.shape = 0.0f;
                s.reverse = reverse;
                g.set (s);

                const auto end = static_cast<int> (62.0 * rate);
                auto early = 0.0, loudest = 0.0;
                auto at = 0;
                for (int n = 0; n < end; ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    const auto x = n == static_cast<int> (rate) ? 1.0f : 0.0f;
                    g.processCloud (x, x, true, l, r);
                    const auto level = static_cast<double> (std::abs (l));
                    if (n < static_cast<int> (60.8 * rate))
                        early = std::max (early, level);
                    if (level > loudest)
                        loudest = level, at = n;
                }
                expectGreaterThan (loudest, 0.1);
                expectLessThan (early, 1.0e-6);
                expectWithinAbsoluteError (at / rate, 61.0, reverse > 0.0f ? 0.11 : 0.001);
            }
        }

        beginTest ("moving Buffer while a tone plays makes no step above the signal's own");
        {
            const auto largestStep = [&context] (bool moves)
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.position = 1_s;
                float last = 0.0f, largest = 0.0f;
                for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
                {
                    if (n % 512 == 0)   // a block: Position follows Buffer, up and down
                        s.position = Seconds { moves ? 1.0 + 0.9 * std::sin (n / rate * 7.0) : 1.0 }, g.set (s);
                    const auto x = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * 200.0 * n / rate));
                    float l = 0.0f, r = 0.0f;
                    g.processCloud (x, x, true, l, r);
                    if (n > static_cast<int> (2.0 * rate))
                        largest = std::max (largest, std::abs (l - last));
                    last = l;
                }
                return largest;
            };
            expectLessOrEqual (largestStep (true), 1.5f * largestStep (false));
        }

        beginTest ("after a reset nothing old is heard, whether it is frozen or not");
        {
            for (const auto freeze : { false, true })
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.position = 1_s;
                s.positionSpray = 1_s;
                g.set (s);
                Random noise { 11 };
                float l = 0.0f, r = 0.0f;
                for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
                {
                    const auto x = static_cast<float> (noise.bipolar());
                    g.processCloud (x, x, true, l, r);
                }
                g.setFreeze (freeze);
                g.reset();
                auto loudest = 0.0f;
                for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
                {
                    g.processCloud (0.0f, 0.0f, true, l, r);
                    loudest = std::max ({ loudest, std::abs (l), std::abs (r) });
                }
                expectEquals (loudest, 0.0f);
            }
        }

        beginTest ("a full cloud keeps its level: the gain counts no more grains than it holds");
        {
            // Noise in, grains of 2 s: 32/s fills 64 grains; 200/s would
            // overlap 400, but the cloud holds 128.
            const auto levelAt = [this, &context] (double density)
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                EmitterSettings s;
                s.duration = 2_s;
                s.density = Hertz { density };
                s.position = 2_s;
                s.positionSpray = 1_s;
                s.width = 0.0f;
                g.set (s);

                Random noise { 21 };
                auto sum = 0.0;
                const auto from = static_cast<int> (6.0 * rate), to = static_cast<int> (8.0 * rate);
                for (int n = 0; n < to; ++n)
                {
                    const auto y = static_cast<double> (g.process (static_cast<float> (noise.bipolar()), 1.0f));
                    if (n >= from)
                        sum += y * y;
                }
                expectGreaterThan (static_cast<double> (g.droppedGrains()) + 1.0, density > 100.0 ? 100.0 : 0.0);
                return std::sqrt (sum / (to - from));
            };

            const auto half = levelAt (32.0);
            const auto full = levelAt (200.0);
            const auto db = 20.0 * std::log10 (full / half);
            expectWithinAbsoluteError (db, 0.0, 3.0);
            logMessage ("full cloud against 64 grains: " + juce::String (db, 2) + " dB");
        }

        beginTest ("output stays finite and bounded across the settings");
        {
            Random pick { 11 };
            bool finite = true;
            float loudest = 0.0f;
            std::uint64_t drops = 0, refusals = 0;

            for (int trial = 0; trial < 24; ++trial)
            {
                Granulator pre { liv::algorithms::granulator };
                pre.prepare (context);
                EmitterSettings s;
                s.duration = Seconds { 0.005 + 1.995 * pick.uniform() };
                s.density = Hertz { 1.0 + 199.0 * pick.uniform() };
                s.timing = trial % 2 == 0 ? Timing::random : Timing::even;
                s.position = Seconds { 6.0 * pick.uniform() };
                s.positionSpray = Seconds { 2.0 * pick.uniform() };
                s.pitch = static_cast<float> (12.0 * pick.bipolar());
                s.pitchSpray = static_cast<float> (12.0 * pick.uniform());
                s.shape = static_cast<float> (trial % 7) / 6.0f;
                s.width = static_cast<float> (pick.uniform());
                s.reverse = static_cast<float> (pick.uniform());
                pre.set (s);
                pre.setFeedback (trial % 3 == 0 ? 1.0f : static_cast<float> (pick.uniform()));
                pre.setTone (Hertz { trial % 4 < 2 ? 1000.0 : 20000.0 });
                pre.setDiffusion (trial % 8 < 4 ? 0.0f : 1.0f);

                for (int n = 0; n < static_cast<int> (0.5 * rate); ++n)
                {
                    const auto y = pre.process (static_cast<float> (pick.bipolar()), 1.0f);
                    finite = finite && std::isfinite (y);
                    loudest = std::max (loudest, std::abs (y));
                }
                drops += pre.droppedGrains();
                refusals += pre.refusedGrains();
            }
            expect (finite);
            expectLessThan (loudest, 8.0f);
            expectEquals (static_cast<int> (refusals), 0);
            logMessage ("grains dropped over all settings: " + juce::String (static_cast<juce::int64> (drops)));
        }

        beginTest ("CPU time per second of audio (a measure, not a check)");
        {
            // A full cloud, 128 live grains of 2 s, with feedback and reverse:
            // the most the granulator does. And the new defaults, for
            // comparison. docs/grains.md, "Measurements", records the Release
            // figures.
            const auto measure = [this, &context] (const EmitterSettings& settings, float feedback, const juce::String& name, double fill = 3.0)
            {
                Granulator g { liv::algorithms::granulator };
                g.prepare (context);
                g.set (settings);
                g.setFeedback (feedback);
                g.setTone (6000_Hz);
                g.setDiffusion (1.0f);
                Random noise { 21 };
                auto sink = 0.0f;
                const auto run = [&] (int samples)
                {
                    for (int n = 0; n < samples; ++n)
                    {
                        float l = 0.0f, r = 0.0f;
                        const auto x = static_cast<float> (0.3 * noise.bipolar());
                        g.processStereo (x, x, 1.0f, l, r);
                        sink += l + r;
                    }
                };
                run (static_cast<int> (fill * rate));   // fill the cloud
                const auto live = g.liveGrains();
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                run (static_cast<int> (10.0 * rate));
                const auto ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;
                logMessage ("CPU per second of audio: granulator, " + name + ", " + juce::String (static_cast<int> (live)) + " live grains: "
                            + juce::String (ms, 2) + " ms (" + juce::String (ms / 10.0, 2) + " % of a core)");
                expect (std::isfinite (sink));
                return live;
            };

            auto full = EmitterSettings {};
            full.duration = 2000_ms;
            full.density = 200_Hz;
            full.position = 1000_ms;
            full.positionSpray = 500_ms;
            full.pitchSpray = 3.0f;
            full.reverse = 0.25f;
            full.shape = 0.5f;
            full.width = 0.7f;
            expectEquals (static_cast<int> (measure (full, 0.6f, "full cloud")), 128);
            measure (washSettings(), 0.3f, "defaults");

            // Spread over the longest Buffer, where each grain reads a part of
            // the history that the processor's cache doesn't hold.
            full.position = 30000_ms;
            full.positionSpray = 29000_ms;
            expectEquals (static_cast<int> (measure (full, 0.6f, "full cloud over 60 s", 62.0)), 128);
        }
    }
};

static EnvelopeTests envelopeTests;
static GranulatorTests granulatorTests;
static RandomTests randomTests;
static GrainTests grainTests;
