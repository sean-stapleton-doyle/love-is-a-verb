#include "../Source/dsp/Granulator.h"
#include "../Source/dsp/Random.h"
#include "../Source/algorithms/Granulators.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <vector>

// Tests for the grains' note lengths and Width, and for the multitap delay
// (docs/clouds-rings-beads.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::units::literals;
using namespace liv::dsp;

namespace
{
    float sine (double frequency, int n, double rate)
    {
        return static_cast<float> (std::sin (2.0 * std::numbers::pi * frequency * n / rate));
    }

    // The largest step between neighbouring samples from `from` on.
    float largestStep (const std::vector<float>& x, std::size_t from)
    {
        auto largest = 0.0f;
        for (auto i = std::max<std::size_t> (from, 1); i < x.size(); ++i)
            largest = std::max (largest, std::abs (x[i] - x[i - 1]));
        return largest;
    }

    double rms (const std::vector<float>& x, std::size_t from, std::size_t to)
    {
        auto sum = 0.0;
        for (auto i = from; i < to; ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (sum / static_cast<double> (to - from));
    }

    // Upward zero crossings a second, over the last second of x.
    double frequencyOf (const std::vector<float>& x, double rate)
    {
        const auto from = x.size() - static_cast<std::size_t> (rate);
        double first = -1.0, last = 0.0;
        int cycles = -1;
        for (auto i = from; i + 1 < x.size(); ++i)
            if (x[i] < 0.0f && x[i + 1] >= 0.0f)
            {
                last = static_cast<double> (i) + static_cast<double> (-x[i] / (x[i + 1] - x[i]));
                if (first < 0.0)
                    first = last;
                ++cycles;
            }
        return cycles * rate / (last - first);
    }
}

class GrainTimingTests : public juce::UnitTest
{
public:
    GrainTimingTests() : UnitTest ("Grain timing and width", "dsp") {}

    void runTest() override
    {
        constexpr double rate = 48000.0;
        const Samples capacity { 12.0 * rate };

        // Runs an emitter against a host, in blocks; positionAt gives the
        // host's position in quarter notes for a sample, or below -1 for a
        // stopped host. Returns the samples where grains were born.
        const auto births = [&] (Timing timing, double tempo, int block, int samples, const std::function<double (int)>& positionAt)
        {
            Emitter<> emitter;
            emitter.prepare ({ rate, block }, capacity);
            EmitterSettings s;
            s.timing = timing;
            std::vector<int> born;
            for (int n = 0; n < samples; ++n)
            {
                if (n % block == 0)
                {
                    const auto position = positionAt (n);
                    emitter.setTransport (position < -1.0 ? Transport { tempo, 0.0, false } : Transport { tempo, position, true });
                    emitter.set (s);
                }
                GrainSpec spec;
                if (emitter.next (spec))
                    born.push_back (n);
            }
            return born;
        };

        beginTest ("1/8 at 120 is a grain every 0.25 s, on the beat, in blocks of 1, 64 and 480");
        for (const auto block : { 1, 64, 480 })
        {
            const auto born = births (Timing::eighth, 120.0, block, static_cast<int> (10.0 * rate), [] (int n) { return 2.0 * n / rate; });
            expectEquals (static_cast<int> (born.size()), 40);
            for (std::size_t i = 0; i < born.size(); ++i)
                expectWithinAbsoluteError (born[i], static_cast<int> (i) * 12000, 1);
        }

        beginTest ("every note length keeps its own count at an odd tempo");
        for (int t = static_cast<int> (Timing::half); t <= static_cast<int> (Timing::thirtySecond); ++t)
        {
            const auto timing = static_cast<Timing> (t);
            const auto born = births (timing, 97.3, 480, static_cast<int> (20.0 * rate), [] (int n) { return 97.3 / 60.0 * n / rate; });
            const auto expected = static_cast<int> (std::ceil (20.0 * 97.3 / 60.0 / noteOf (timing)));
            expectEquals (static_cast<int> (born.size()), expected);
        }

        beginTest ("after a jump the next grain is on the new grid");
        {
            // Two seconds from beat 0, then to beat 7.9: the next eighth is 8, 0.05 s later.
            const auto jump = static_cast<int> (2.0 * rate);
            const auto born = births (Timing::eighth, 120.0, 480, static_cast<int> (4.0 * rate),
                                      [&] (int n) { return n < jump ? 2.0 * n / rate : 7.9 + 2.0 * (n - jump) / rate; });
            const auto next = *std::find_if (born.begin(), born.end(), [&] (int n) { return n >= jump; });
            expectWithinAbsoluteError (next, jump + 2400, 1);
            // And back again, as a loop does: beat 3 exactly gives a grain at once.
            const auto looped = births (Timing::eighth, 120.0, 480, static_cast<int> (4.0 * rate),
                                        [&] (int n) { return n < jump ? 4.0 + 2.0 * n / rate : 3.0 + 2.0 * (n - jump) / rate; });
            expectEquals (*std::find_if (looped.begin(), looped.end(), [&] (int n) { return n >= jump; }), jump);
        }

        beginTest ("while the host is stopped the grains carry on at the last tempo");
        {
            const auto stop = static_cast<int> (2.0 * rate);
            const auto born = births (Timing::quarter, 90.0, 64, static_cast<int> (12.0 * rate),
                                      [&] (int n) { return n < stop ? 1.5 * n / rate : -2.0; });
            expectEquals (static_cast<int> (born.size()), 18);
            for (std::size_t i = 1; i < born.size(); ++i)
                expectWithinAbsoluteError (born[i] - born[i - 1], 32000, 1);
        }

        beginTest ("Width: a grain at a time stays within a quarter of it, a fill of 4 uses it all");
        for (const auto& [density, limit] : { std::pair { 0.01, 0.26f }, std::pair { 40.0, 1.0f } })
        {
            Emitter<> emitter;
            emitter.prepare ({ rate, 512 }, capacity);
            EmitterSettings s;
            s.density = Hertz { density };
            s.duration = 100_ms;
            s.width = 1.0f;
            emitter.set (s);
            expectWithinAbsoluteError (emitter.panSpray(), limit, 0.011f);

            auto widest = 0.0f;
            GrainSpec spec;
            for (int count = 0; count < 200;)
                if (emitter.next (spec))
                {
                    widest = std::max (widest, std::abs (spec.pan));
                    ++count;
                }
            expectLessOrEqual (widest, limit);
            expectGreaterThan (widest, 0.9f * limit - 0.01f);
        }
    }
};

class NoteLengthTests : public juce::UnitTest
{
public:
    NoteLengthTests() : UnitTest ("Note lengths", "dsp") {}

    void runTest() override
    {
        beginTest ("each note's length in quarters, in 4/4, 3/4 and 7/8");
        {
            constexpr std::array<double, 14> quarters { 0.0, 0.125, 1.0 / 6.0, 0.25, 0.375, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 4.0 / 3.0, 2.0, 3.0 };
            for (std::size_t i = 0; i < syncCount; ++i)
                for (const auto bar : { 4.0, 3.0, 3.5 })
                    expectWithinAbsoluteError (noteOf (static_cast<Sync> (i), bar), i < quarters.size() ? quarters[i] : bar * std::exp2 (static_cast<double> (i - quarters.size())), 1.0e-12);
        }

        beginTest ("every note fits every control from 20 to 999 BPM, a power of two from the one chosen");
        {
            for (const TimeLimits limits : { TimeLimits { 1_s, 60_s }, { 0_s, 1_s }, { 0_s, 60_s }, { 0.005_s, 2_s }, { 0_s, 0.5_s }, { 0.05_s, 2_s }, { 0_s, 4_s },
                                             { 0.069_s, 0.1769_s }, { 0.131_s, 0.3358_s }, { 0.189_s, 0.4846_s }, { 0.5_s, 100_s } })
                for (std::size_t i = 1; i < syncCount; ++i)
                    for (auto tempo = 20.0; tempo < 1000.0; tempo += 3.7)
                    {
                        const auto wanted = noteOf (static_cast<Sync> (i), 3.5) * 60.0 / tempo;
                        const auto got = fitted ({ wanted }, limits).value;
                        const auto octaves = std::log2 (got / wanted);
                        if (got < limits.shortest.value * (1.0 - 1.0e-8) || got > limits.longest.value * (1.0 + 1.0e-8) || std::abs (octaves - std::round (octaves)) > 1.0e-9)
                            expect (false, "note " + juce::String (static_cast<int> (i)) + " at " + juce::String (tempo) + " gave " + juce::String (got));
                    }
            expectEquals (fitted ({ 0.5 }, { 0_s, 0.5_s }).value, 0.5);
            expectEquals (fitted ({ 0.75 }, { 0_s, 0.5_s }).value, 0.375);
        }

        beginTest ("a snap goes to the nearest multiple, and never past the end");
        {
            expectWithinAbsoluteError (snapped (0.8_s, 0.25_s, 6_s).value, 0.75, 1.0e-12);
            expectEquals (snapped (0.1_s, 0.25_s, 6_s).value, 0.0);
            expectWithinAbsoluteError (snapped (6_s, 0.7_s, 6_s).value, 5.6, 1.0e-12);
            expectWithinAbsoluteError (snapped (6_s, 0.25_s, 6_s).value, 6.0, 1.0e-12);
        }
    }
};

static NoteLengthTests noteLengthTests;

class TapTests : public juce::UnitTest
{
public:
    TapTests() : UnitTest ("Taps", "dsp") {}

    void runTest() override
    {
        // Static, because MSVC refuses a local variable as a default argument.
        static constexpr double rate = 48000.0;
        const auto at = [] (double seconds) { return static_cast<std::size_t> (seconds * rate); };

        struct Rig
        {
            std::unique_ptr<Granulator> g;
            TapSettings taps;
            std::vector<float> left, right;

            explicit Rig (const TapSettings& t = {}, double sampleRate = rate, const GranulatorDescription& d = liv::algorithms::granulator)
                : g (std::make_unique<Granulator> (d)), taps (t)
            {
                g->setEngine (Engine::taps);
                g->prepare ({ sampleRate, 512 });
                g->set (EmitterSettings {});
                g->setTaps (taps);
            }

            void play (float l, float r)
            {
                float cl = 0.0f, cr = 0.0f;
                g->processCloud (l, r, true, cl, cr);
                left.push_back (cl);
                right.push_back (cr);
            }
        };

        beginTest ("an impulse comes out at each multiple of the time, 2 dB less each time");
        {
            TapSettings t;
            t.time = 100_ms;
            t.count = 5;
            t.width = 0.0f;
            Rig rig { t };
            for (std::size_t n = 0; n < at (1.0); ++n)
                rig.play (n == at (0.1) ? 1.0f : 0.0f, 0.0f);

            auto power = 0.0;
            for (int i = 0; i < 5; ++i)
                power += tapFall (i) * tapFall (i);
            for (int i = 0; i < 5; ++i)
            {
                const auto y = rig.left[at (0.1 * (i + 2))];
                expectWithinAbsoluteError (static_cast<double> (y), tapFall (i) / std::sqrt (power), 0.01);
            }
            expectLessThan (std::abs (rig.left[at (0.7)]), 0.01f);
            expectEquals (rms (rig.right, 0, rig.right.size()), 0.0);
        }

        beginTest ("the taps go left and right in turn, the first one left");
        {
            TapSettings t;
            t.time = 100_ms;
            t.count = 2;
            t.width = 1.0f;
            Rig rig { t };
            for (std::size_t n = 0; n < at (0.5); ++n)
                rig.play (n == at (0.1) ? 1.0f : 0.0f, n == at (0.1) ? 1.0f : 0.0f);
            expectGreaterThan (rig.left[at (0.2)], 0.5f);
            expectLessThan (std::abs (rig.right[at (0.2)]), 1.0e-3f);
            expectGreaterThan (rig.right[at (0.3)], 0.5f);
            expectLessThan (std::abs (rig.left[at (0.3)]), 0.05f);   // the DC blocker's tail
        }

        beginTest ("Filter 0 is bit-identical to no filter; -1 takes the highs and 1 the lows");
        {
            const auto run = [&] (float filter, double frequency)
            {
                TapSettings t;
                t.filter = filter;
                t.width = 0.0f;
                t.count = 1;
                t.time = 50_ms;
                Rig rig { t };
                for (std::size_t n = 0; n < at (1.0); ++n)
                    rig.play (sine (frequency, static_cast<int> (n), rate), 0.0f);
                return rig;
            };
            // One tap, whole samples: the DC blocker's output of the input 50 ms ago.
            const auto plain = run (0.0f, 3000.0);
            DcBlocker blocker { liv::algorithms::granulator.dcCutoff };
            blocker.prepare ({ rate, 512 });
            auto worst = 0.0f;
            for (std::size_t n = 0; n < at (1.0); ++n)
            {
                const auto x = n >= at (0.05) ? sine (3000.0, static_cast<int> (n - at (0.05)), rate) : 0.0f;
                const auto y = blocker.process (x);
                if (n > at (0.1))
                    worst = std::max (worst, std::abs (y - plain.left[n]));
            }
            expectLessThan (worst, 1.0e-5f);

            const auto level = [&] (const Rig& r) { return 20.0 * std::log10 (rms (r.left, at (0.5), at (1.0)) * std::numbers::sqrt2); };
            expectLessThan (level (run (-1.0f, 3000.0)), -40.0);
            expectWithinAbsoluteError (level (run (-1.0f, 50.0)), -0.6, 0.5);   // the DC blocker's own loss at 50 Hz
            expectLessThan (level (run (1.0f, 300.0)), -40.0);
            expectWithinAbsoluteError (level (run (1.0f, 15000.0)), 0.0, 0.5);
        }

        beginTest ("a new time makes no step above the signal's own");
        {
            const auto run = [&] (bool changes)
            {
                TapSettings t;
                t.time = 300_ms;
                Rig rig { t };
                rig.g->setFeedback (0.4f);
                for (std::size_t n = 0; n < at (3.0); ++n)
                {
                    if (changes && n % 512 == 0 && n > at (1.0))
                    {
                        t.time = Seconds { 0.3 + 0.2 * std::sin (static_cast<double> (n) / rate * 5.0) };
                        rig.g->setTaps (t);
                    }
                    const auto x = 0.5f * sine (200.0, static_cast<int> (n), rate);
                    rig.play (x, x);
                }
                return largestStep (rig.left, at (0.5));
            };
            expectLessOrEqual (run (true), 1.5f * run (false));
        }

        beginTest ("Pitch 12 doubles a tone's frequency, -12 halves it, and 0 leaves it");
        for (const auto& [pitch, factor] : { std::pair { 12.0f, 2.0 }, std::pair { -12.0f, 0.5 }, std::pair { 0.0f, 1.0 } })
        {
            // 60 ms windows hold whole cycles of 500 Hz, so the two heads add in step.
            TapSettings t;
            t.pitch = pitch;
            t.count = 1;
            Rig rig { t };
            for (std::size_t n = 0; n < at (3.0); ++n)
                rig.play (sine (500.0, static_cast<int> (n), rate), sine (500.0, static_cast<int> (n), rate));
            expectWithinAbsoluteError (frequencyOf (rig.left, rate), 500.0 * factor, 1.0);
        }

        beginTest ("Freeze repeats the loop of the last taps x time, and neither it nor its joins click");
        {
            TapSettings t;
            t.time = 250_ms;
            t.count = 2;
            t.width = 0.0f;
            const auto run = [&] (bool freezes)
            {
                Rig rig { t };
                for (std::size_t n = 0; n < at (6.0); ++n)
                {
                    if (freezes && n == at (2.0))
                        rig.g->setFreeze (true);
                    if (freezes && n == at (5.0))
                        rig.g->setFreeze (false);
                    // A slide, so that a wrong position shows.
                    const auto s = static_cast<double> (n) / rate;
                    const auto x = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * (200.0 * s + 40.0 * std::sin (s * 3.0))));
                    rig.play (x, x);
                }
                return rig;
            };
            const auto held = run (true);
            auto worst = 0.0f;
            for (auto n = at (2.3); n < at (4.3); ++n)
                worst = std::max (worst, std::abs (held.left[n] - held.left[n + at (0.5)]));
            expectLessThan (worst, 1.0e-3f);
            expectGreaterThan (rms (held.left, at (2.5), at (4.5)), 0.2);
            expectLessOrEqual (largestStep (held.left, at (0.6)), 1.5f * largestStep (run (false).left, at (0.6)));
        }

        beginTest ("Feedback 1 stays under the ceiling and doesn't die for 10 s, for every count and Width");
        for (const auto count : { 1, 3, 8 })
            for (const auto width : { 0.0f, 0.7f, 1.0f })
            {
                TapSettings t;
                t.count = count;
                t.width = width;
                t.time = 200_ms;
                Rig rig { t };
                rig.g->setFeedback (1.0f);
                Random noise { 5 };
                auto historyPeak = 0.0f;
                for (std::size_t n = 0; n < at (10.0); ++n)
                {
                    const auto x = n < at (0.5) ? static_cast<float> (0.3 * noise.bipolar()) : 0.0f;
                    rig.play (x, x);
                    if (n > at (0.5))
                        historyPeak = std::max (historyPeak, std::abs (rig.g->historyLine().read<interpolation::Linear> (1.0)));
                }
                expectLessOrEqual (historyPeak, liv::algorithms::granulator.feedbackCeiling);
                expectGreaterThan (rms (rig.left, at (9.0), at (10.0)), 0.01);
            }

        beginTest ("at Feedback 0.5 the taps die away, for every count and Width");
        for (const auto count : { 1, 3, 8 })
            for (const auto width : { 0.0f, 1.0f })
            {
                TapSettings t;
                t.count = count;
                t.width = width;
                t.time = 50_ms;
                Rig rig { t };
                rig.g->setFeedback (0.5f);
                for (std::size_t n = 0; n < at (14.0); ++n)
                {
                    const auto x = n < at (0.5) ? 0.5f * sine (400.0, static_cast<int> (n), rate) : 0.0f;
                    rig.play (x, x);
                }
                expectLessThan (rms (rig.left, at (13.0), at (14.0)), 1.0e-3);
            }

        beginTest ("a tap further back than the history is silent, and the others keep their level");
        {
            TapSettings t;
            t.time = 5_s;
            t.count = 8;
            auto shorter = liv::algorithms::granulator;   // room for four of them
            shorter.history = 12_s;
            Rig rig { t, rate, shorter };
            Random noise { 5 };
            for (std::size_t n = 0; n < at (14.0); ++n)
                rig.play (static_cast<float> (noise.bipolar()), static_cast<float> (noise.bipolar()));
            expectWithinAbsoluteError (rms (rig.left, at (12.0), at (14.0)), 0.577, 0.1);
        }

        beginTest ("switching between the grains and the taps, with Feedback up, makes no step above the signal's own");
        {
            const auto run = [&] (int start, bool switches)
            {
                Rig rig;
                const auto engineOf = [] (int i) { return i % 2 == 0 ? Engine::cloud : Engine::taps; };
                rig.g->setEngine (engineOf (start));
                rig.g->setFeedback (0.6f);
                EmitterSettings s;
                s.density = 12_Hz;
                s.duration = 300_ms;
                rig.g->set (s);
                for (std::size_t n = 0; n < at (5.0); ++n)
                {
                    if (switches && n % at (0.7) == 0)
                        rig.g->setEngine (engineOf (start + static_cast<int> (n / at (0.7))));
                    const auto x = 0.3f * sine (200.0, static_cast<int> (n), rate);
                    rig.play (x, x);
                }
                return largestStep (rig.left, at (0.5));
            };
            const auto own = std::max (run (0, false), run (1, false));
            expectLessOrEqual (run (0, true), 1.5f * own);
            expectLessOrEqual (run (1, true), 1.5f * own);
        }

        beginTest ("no NaN and no growth over the ranges, at 44.1, 48, 96 and 192 kHz");
        for (const auto sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            Random pick { 17 };
            for (int trial = 0; trial < 6; ++trial)
            {
                Rig rig { {}, sampleRate };
                auto finite = true;
                auto loudest = 0.0f;
                rig.g->setFeedback (static_cast<float> (pick.uniform()));
                for (int n = 0; n < static_cast<int> (0.6 * sampleRate); ++n)
                {
                    if (n % 4096 == 0)
                    {
                        TapSettings t;
                        t.time = Seconds { 0.02 + 1.48 * pick.uniform() * pick.uniform() };
                        t.count = 1 + static_cast<int> (7.99 * pick.uniform());
                        t.pitch = static_cast<float> (12.0 * pick.bipolar());
                        t.filter = static_cast<float> (pick.bipolar());
                        t.width = static_cast<float> (pick.uniform());
                        rig.g->setTaps (t);
                        rig.g->setFreeze (pick.uniform() < 0.3);
                    }
                    rig.play (static_cast<float> (pick.bipolar()), static_cast<float> (pick.bipolar()));
                    finite = finite && std::isfinite (rig.left.back()) && std::isfinite (rig.right.back());
                    loudest = std::max ({ loudest, std::abs (rig.left.back()), std::abs (rig.right.back()) });
                }
                expect (finite);
                expectLessThan (loudest, 10.0f);
            }
        }

        beginTest ("CPU time per second of audio, eight shifted taps (a measure, not a check)");
        {
            TapSettings t;
            t.count = 8;
            t.pitch = 7.0f;
            t.filter = -0.4f;
            t.time = 200_ms;
            Rig rig { t };
            rig.left.reserve (at (12.0));
            rig.right.reserve (at (12.0));
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (std::size_t n = 0; n < at (10.0); ++n)
                rig.play (sine (300.0, static_cast<int> (n % 4800), rate), 0.0f);
            const auto percent = (juce::Time::getMillisecondCounterHiRes() - t0) / 100.0;
            logMessage ("CPU: eight shifted taps, " + juce::String (percent, 2) + " % of a core");
        }
    }
};

static GrainTimingTests grainTimingTests;
static TapTests tapTests;
