#include "../Source/dsp/DelayLine.h"
#include "../Source/dsp/Envelopes.h"
#include "../Source/dsp/Grains.h"
#include "../Source/dsp/Plate.h"
#include "../Source/dsp/PreDiffuser.h"
#include "../Source/dsp/Random.h"
#include "../Source/dsp/Units.h"
#include "../Source/modes/Plates.h"
#include "../Source/modes/PreDiffusers.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>
#include <numbers>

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

    // A history long enough for every setting the spec allows.
    DelayLine makeHistory (double seconds = 3.0)
    {
        DelayLine history;
        history.prepare (toSamples (Seconds { seconds }, Hertz { rate }));
        return history;
    }
}

class EnvelopeTests : public juce::UnitTest
{
public:
    EnvelopeTests() : UnitTest ("Envelopes", "dsp") {}

    void runTest() override
    {
        const envelopes::Gaussian gaussian;
        const envelopes::Tukey tukey;
        const envelopes::Expodec expodec;
        const envelopes::Rexpodec rexpodec;

        beginTest ("every shape is zero at both ends");
        for (const auto shape : { EnvelopeShape::gaussian, EnvelopeShape::tukey, EnvelopeShape::expodec, EnvelopeShape::rexpodec })
        {
            const auto table = tableFor (shape);
            expectEquals (table.at (0.0f), 0.0f);
            expectEquals (table.at (1.0f), 0.0f);
        }
        expectWithinAbsoluteError (gaussian.at (0.0f), 0.0f, 1.0e-6f);
        expectWithinAbsoluteError (gaussian.at (1.0f), 0.0f, 1.0e-6f);
        expectEquals (tukey.at (0.0f), 0.0f);
        expectEquals (tukey.at (1.0f), 0.0f);
        expectEquals (expodec.at (0.0f), 0.0f);
        expectEquals (expodec.at (1.0f), 0.0f);
        expectEquals (rexpodec.at (0.0f), 0.0f);
        expectEquals (rexpodec.at (1.0f), 0.0f);

        beginTest ("Gaussian and Tukey are symmetric and peak at 1");
        expectLessThan (worstAsymmetry (gaussian), 1.0e-5f);
        expectLessThan (worstAsymmetry (tukey), 1.0e-5f);
        expectWithinAbsoluteError (peak (gaussian), 1.0f, 1.0e-4f);
        expectWithinAbsoluteError (peak (tukey), 1.0f, 1.0e-6f);

        beginTest ("Tukey is flat in the middle, and a taper of 1 is a Hann window");
        expectEquals (tukey.at (0.5f), 1.0f);
        expectEquals (tukey.at (0.3f), 1.0f);
        const envelopes::Tukey hann { 1.0f };
        for (const auto p : { 0.1f, 0.25f, 0.4f })
            expectWithinAbsoluteError (hann.at (p), std::pow (std::sin (std::numbers::pi_v<float> * p), 2.0f), 1.0e-5f);

        beginTest ("expodec falls after its attack, and rexpodec mirrors it");
        for (int i = 3; i < 100; ++i)
        {
            const auto p = static_cast<float> (i) / 100.0f;
            expect (expodec.at (p) < expodec.at (p - 0.01f), "expodec falls");
            expectWithinAbsoluteError (rexpodec.at (p), expodec.at (1.0f - p), 1.0e-6f);
        }

        beginTest ("a table matches its shape");
        {
            const EnvelopeTable table { gaussian };
            for (int i = 0; i <= 997; ++i)
            {
                const auto p = static_cast<float> (i) / 997.0f;
                expectWithinAbsoluteError (table.at (p), gaussian.at (p), 1.0e-4f);
            }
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

            const auto table = tableFor (EnvelopeShape::tukey);
            Grain grain;
            grain.start ({ 100.0, 1001, 1.0, 0.0f, EnvelopeShape::tukey }, table);

            float worst = 0.0f;
            int samples = 0;
            while (! grain.finished())
            {
                float l = 0.0f, r = 0.0f;
                const auto phase = static_cast<float> (samples) / 1000.0f;
                grain.process<interpolation::Cubic> (history, l, r);
                // Centre pan is equal power: each side gets cos 45 degrees.
                worst = std::max (worst, std::abs (l - table.at (phase) * std::numbers::sqrt2_v<float> / 2.0f));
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
            const auto table = tableFor (EnvelopeShape::tukey);
            Grain grain;
            grain.start ({ 300.0, 1000, 1.0, -1.0f, EnvelopeShape::tukey }, table);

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

            const auto table = tableFor (EnvelopeShape::tukey);
            Grain grain;
            const GrainSpec spec { 20000.0, 9600, 2.0, 0.0f, EnvelopeShape::tukey };
            expect (readsInside<interpolation::Cubic> (spec, history.capacity().value));
            grain.start (spec, table);

            int crossings = 0;
            float last = 0.0f;
            for (int n = 0; n < 9600; ++n)
            {
                float l = 0.0f, r = 0.0f;
                grain.process<interpolation::Cubic> (history, l, r);
                // Count in the flat middle of the Tukey window only.
                if (n >= 2400 && n < 7200 && ((last < 0.0f) != (l < 0.0f)))
                    ++crossings;
                last = l;
                history.write (static_cast<float> (std::sin (phase)));
                phase += 2.0 * std::numbers::pi * 500.0 / rate;
            }
            // 4800 samples is 0.1 s: 100 cycles of 1 kHz, 200 crossings.
            expectWithinAbsoluteError (crossings, 200, 2);
        }

        // Asynchronous births are a Poisson process: n grains are counted
        // to within about 1/sqrt(n). Running for at least 10 s and 10,000
        // grains puts 5% at five standard deviations or more.
        beginTest ("over 10 s and 10,000 grains the mean density is within 5% of the setting");
        for (const auto timing : { Timing::synchronous, Timing::asynchronous })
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

                // Spread over the spec's ranges, ends included.
                EmitterSettings s;
                s.duration = Seconds { 0.005 + 0.195 * pick.uniform() };
                s.density = Hertz { 200.0 };
                s.position = Seconds { pick.uniform() };
                s.positionSpray = Seconds { pick.uniform() };
                s.pitch = static_cast<float> (12.0 * pick.bipolar());
                s.pitchSpray = static_cast<float> (12.0 * pick.uniform());
                if (trial < 4)
                {
                    s.position = Seconds { trial % 2 == 0 ? 0.0 : 1.0 };
                    s.positionSpray = Seconds { 1.0 };
                    s.pitch = trial < 2 ? 12.0f : -12.0f;
                    s.pitchSpray = 12.0f;
                    s.duration = Seconds { 0.2 };
                }
                emitter.set (s);

                GrainSpec spec;
                for (int n = 0; n < 4800; ++n)
                {
                    if (emitter.next (spec))
                    {
                        allInside = allInside && readsInside<interpolation::Cubic> (spec, capacity);
                        ++checked;
                    }
                }
                expectEquals (static_cast<int> (emitter.refused()), 0);
            }
            expect (allInside, "every grain reads inside the history");
            expectGreaterThan (checked, 1000);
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
                expect (cloud.spawn ({ 10.0, 100 + 10 * i, 1.0, 0.0f, EnvelopeShape::gaussian }));
            expect (! cloud.spawn ({ 10.0, 100, 1.0, 0.0f, EnvelopeShape::gaussian }));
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
            cloud.spawn ({ 50.0, 401, 1.0, -1.0f, EnvelopeShape::tukey });
            cloud.spawn ({ 50.0, 401, 1.0, 1.0f, EnvelopeShape::tukey });

            // Half way through, each Tukey grain is at 1; one is hard left, one hard right.
            float l = 0.0f, r = 0.0f;
            for (int n = 0; n <= 200; ++n)
            {
                cloud.process (history, l, r);
                history.write (1.0f);
            }
            expectWithinAbsoluteError (l, 1.0f, 1.0e-5f);
            expectWithinAbsoluteError (r, 1.0f, 1.0e-5f);
        }
    }
};

class PreDiffuserTests : public juce::UnitTest
{
public:
    PreDiffuserTests() : UnitTest ("Pre-diffuser", "dsp") {}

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

        beginTest ("descriptions are checked: a history too short to reach a full second is refused");
        {
            auto shortHistory = liv::modes::granularPreDiffuser;
            shortHistory.history = 1_s;
            expect (! isValid (shortHistory));
            auto badTaper = liv::modes::granularPreDiffuser;
            badTaper.envelopes.tukey.taper = 0.0f;
            expect (! isValid (badTaper));
        }

        beginTest ("Grain amount 0 is bit-identical to the plate alone");
        {
            PreDiffuser pre { liv::modes::granularPreDiffuser };
            pre.prepare (context);
            pre.set (EmitterSettings {});

            Plate alone { liv::modes::dattorroPlate }, fed { liv::modes::dattorroPlate };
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

        beginTest ("the stereo call's average is the mono call's output, with grains on");
        {
            PreDiffuser mono { liv::modes::granularPreDiffuser }, stereo { liv::modes::granularPreDiffuser };
            mono.prepare (context);
            stereo.prepare (context);
            EmitterSettings s;
            s.panSpray = 1.0f;
            mono.set (s);
            stereo.set (s);

            Random noise { 5 };
            double largest = 0.0, sideDifference = 0.0;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                const auto l = static_cast<float> (noise.bipolar());
                const auto r = static_cast<float> (noise.bipolar());
                const auto m = mono.process (0.5f * (l + r), 0.7f);
                float sl = 0.0f, sr = 0.0f;
                stereo.processStereo (l, r, 0.7f, sl, sr);
                largest = std::max (largest, static_cast<double> (std::abs (0.5f * (sl + sr) - m)));
                sideDifference += std::abs ((sl - 0.3f * l) - (sr - 0.3f * r));
            }
            expectLessThan (largest, 1.0e-5);
            expectGreaterThan (sideDifference, 1.0, "with pan spray, the two sides' grains differ");
        }

        beginTest ("at Grain amount 0 the stereo call passes both channels unchanged");
        {
            PreDiffuser pre { liv::modes::granularPreDiffuser };
            pre.prepare (context);
            pre.set (EmitterSettings {});
            float l = 0.0f, r = 0.0f;
            pre.processStereo (0.25f, -0.5f, 0.0f, l, r);
            expectEquals (l, 0.25f);
            expectEquals (r, -0.5f);
        }

        beginTest ("at Grain amount 1 the grains repeat the input from their source position");
        {
            PreDiffuser pre { liv::modes::granularPreDiffuser };
            pre.prepare (context);
            EmitterSettings s;
            s.position = 300_ms;
            s.positionSpray = 0_ms;
            s.panSpray = 0.0f;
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

        beginTest ("output stays finite and bounded across the settings");
        {
            Random pick { 11 };
            bool finite = true;
            float loudest = 0.0f;
            std::uint64_t drops = 0, refusals = 0;

            for (int trial = 0; trial < 24; ++trial)
            {
                PreDiffuser pre { liv::modes::granularPreDiffuser };
                pre.prepare (context);
                EmitterSettings s;
                s.duration = Seconds { 0.005 + 0.195 * pick.uniform() };
                s.density = Hertz { 1.0 + 199.0 * pick.uniform() };
                s.timing = trial % 2 == 0 ? Timing::asynchronous : Timing::synchronous;
                s.position = Seconds { pick.uniform() };
                s.positionSpray = Seconds { pick.uniform() };
                s.pitch = static_cast<float> (12.0 * pick.bipolar());
                s.pitchSpray = static_cast<float> (12.0 * pick.uniform());
                s.shape = static_cast<EnvelopeShape> (trial % 4);
                s.panSpray = static_cast<float> (pick.uniform());
                pre.set (s);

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
    }
};

static EnvelopeTests envelopeTests;
static PreDiffuserTests preDiffuserTests;
static RandomTests randomTests;
static GrainTests grainTests;
