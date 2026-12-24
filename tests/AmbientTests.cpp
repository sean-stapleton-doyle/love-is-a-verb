#include "../Source/dsp/Ambient.h"
#include "../Source/algorithms/Ambients.h"
#include "Signals.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <vector>

// Tests for the ambient algorithm (docs/ambient.md, "Tests"). Category "dsp".

using namespace liv::units;
using namespace liv::dsp;
using namespace liv::testing;

namespace
{
    constexpr double rate = 48000.0;

    std::unique_ptr<AmbientReverb> make (const AmbientSettings& s, double sampleRate = rate)
    {
        auto r = std::make_unique<AmbientReverb> (liv::algorithms::ambientSpace);
        r->set (s);
        r->prepare ({ sampleRate, 64 });
        return r;
    }

    // Plain: no swell, shimmer, motion or colour, for measuring the tank.
    AmbientSettings plain (double decay = 12.0)
    {
        AmbientSettings s;
        s.decayTime = { decay };
        s.bloom = { 0.0 };
        s.shimmer = 0.0f;
        s.depth = 0.0f;
        s.tone = { 20000.0 };
        s.lowCut = { 20.0 };
        return s;
    }

    // The level of both sides in steps of `step` seconds, in decibels.
    std::vector<double> envelope (const Stereo& x, double step, double sampleRate = rate)
    {
        std::vector<double> e;
        const auto length = static_cast<double> (x.left.size()) / sampleRate;
        for (int i = 0; (i + 1) * step <= length + 1.0e-9; ++i)
            e.push_back (db (std::hypot (level (x.left, i * step, (i + 1) * step, sampleRate), level (x.right, i * step, (i + 1) * step, sampleRate))));
        return e;
    }

    // The time to fall 60 dB, from a line fitted to the envelope.
    double fallTime (const std::vector<double>& e, double step, std::size_t from, std::size_t to)
    {
        double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
        for (auto i = from; i < std::min (to, e.size()); ++i, ++n)
        {
            const auto x = static_cast<double> (i) * step;
            sx += x, sy += e[i], sxx += x * x, sxy += x * e[i];
        }
        return -60.0 / ((n * sxy - sx * sy) / (n * sxx - sx * sx));
    }

    // Pink noise for the first `seconds`, then silence.
    std::function<std::pair<float, float> (double, int)> burst (double seconds, float gain = 0.5f)
    {
        return [seconds, gain, l = Pink {}, r = Pink {}, skipped = false] (double t, int) mutable {
            if (! skipped)
                for (int i = 0; i < 5000; ++i)   // so that the sides differ
                    r.next();
            skipped = true;
            return t < seconds ? std::pair { gain * l.next(), gain * r.next() } : std::pair { 0.0f, 0.0f };
        };
    }

    // The fall time measured on low, mixed sound, over `seconds` of tail.
    double tailOf (const AmbientSettings& s, double seconds)
    {
        auto r = make (s);
        const auto step = seconds / 40.0;
        const auto out = play (*r, 1.0 + seconds, rate, burst (0.5));
        const auto e = envelope (out, step);
        return fallTime (e, step, static_cast<std::size_t> (0.9 / step), e.size());
    }

    float largestStep (const std::vector<float>& x, std::size_t from, std::size_t to)
    {
        auto m = 0.0f;
        for (auto i = std::max<std::size_t> (1, from); i < std::min (to, x.size()); ++i)
            m = std::max (m, std::abs (x[i] - x[i - 1]));
        return m;
    }
}

class PitchShifterTests : public juce::UnitTest
{
public:
    PitchShifterTests() : UnitTest ("Pitch shifter", "dsp") {}

    void runTest() override
    {
        beginTest ("+12, +7 and -12 move a tone as near as the window allows, and it comes out no louder");
        for (const auto semitones : { 12.0, 7.0, -12.0 })
        {
            PitchShifter s { Seconds { 0.12 } };
            s.prepare ({ rate, 64 });
            s.setPitch (semitones);
            std::vector<float> y;
            for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
                y.push_back (s.process (static_cast<float> (std::sin (tau * 220.0 * n / rate))));

            const auto wanted = 220.0 * std::exp2 (semitones / 12.0);
            // Heads that jump back once a window can only make tones a whole
            // number of 1 / 0.12 s away from the input's: the nearest one is
            // up to half of that, 4.2 Hz, off.
            auto weighted = 0.0, total = 0.0;
            for (auto f = wanted - 40.0; f <= wanted + 40.0; f += 0.25)
            {
                const auto a = toneAt (y, f, 0.5, 3.0, rate);
                weighted += f * a * a, total += a * a;
            }
            expectWithinAbsoluteError (weighted / total, wanted, 0.5 / 0.12 + 0.3, juce::String (semitones) + " st");
            expectLessThan (*std::max_element (y.begin(), y.end()), 1.001f);
        }

        beginTest ("noise comes out no louder than its loudest sample");
        {
            PitchShifter s { Seconds { 0.12 } };
            s.prepare ({ rate, 64 });
            s.setPitch (12.0);
            Pink noise;
            auto in = 0.0f, out = 0.0f;
            for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
            {
                const auto x = noise.next();
                in = std::max (in, std::abs (x));
                out = std::max (out, std::abs (s.process (x)));
            }
            expectLessThan (out, in);
        }
    }
};

class BloomTests : public juce::UnitTest
{
public:
    BloomTests() : UnitTest ("Bloom", "dsp") {}

    void runTest() override
    {
        beginTest ("the reverb is loudest within 25% of Bloom");
        for (const auto seconds : { 0.5, 1.0, 2.0, 4.0 })
        {
            auto s = plain (30.0);
            s.bloom = { seconds };
            auto r = make (s);
            const auto step = 0.05;
            // The power of 12 different bursts, averaged and smoothed over a
            // quarter of the swell, so that chance ripples don't decide it.
            std::vector<double> e;
            Random noise { 41 };
            for (int run = 0; run < 12; ++run)
            {
                r->reset();
                const auto out = play (*r, 2.0 * seconds + 0.5, rate, [&noise] (double t, int) {
                    const auto next = [&] { return t < 0.02 ? static_cast<float> (0.5 * noise.bipolar()) : 0.0f; };
                    const auto left = next();
                    return std::pair { left, next() };
                });
                const auto one = envelope (out, step);
                e.resize (one.size(), 0.0);
                for (std::size_t i = 0; i < one.size(); ++i)
                    e[i] += std::pow (10.0, 0.1 * one[i]) / 12.0;
            }
            for (auto& x : e)
                x = 0.5 * db (x);   // power to decibels
            const auto half = std::max (1, static_cast<int> (seconds / 8.0 / step));
            auto best = -200.0, when = 0.0;
            for (int i = 0; i < static_cast<int> (e.size()); ++i)
            {
                auto power = 0.0;
                int n = 0;
                for (int k = std::max (0, i - half); k <= std::min (static_cast<int> (e.size()) - 1, i + half); ++k, ++n)
                    power += std::pow (10.0, 0.1 * e[static_cast<std::size_t> (k)]);
                if (power / n > best)
                    best = power / n, when = (i + 0.5) * step;
            }
            logMessage ("Bloom " + juce::String (seconds) + " s: loudest at " + juce::String (when, 2) + " s");
            expectWithinAbsoluteError (when, seconds, 0.25 * seconds);

            // Rising all the way, with no hole more than 10 dB deep.
            auto highest = -200.0;
            for (std::size_t i = 0; i < static_cast<std::size_t> (seconds / step); ++i)
            {
                if (highest > -90.0)
                    expectGreaterThan (e[i], highest - 10.0, "hole at " + juce::String (static_cast<double> (i) * step, 2) + " s of " + juce::String (seconds));
                highest = std::max (highest, e[i]);
            }
        }

        beginTest ("the level is within 1 dB at every Bloom");
        {
            // The taps alone: the tank's decay would hide it.
            auto reference = 0.0;
            for (const auto seconds : { 0.0, 0.1, 0.5, 1.0, 2.0, 4.0 })
            {
                Bloom b { liv::algorithms::ambientSpace.bloom[0] };
                b.setLength ({ seconds });
                b.prepare ({ rate, 64 });
                Random noise { 5 };
                std::vector<float> y;
                for (int n = 0; n < static_cast<int> (14.0 * rate); ++n)
                    y.push_back (b.process (static_cast<float> (noise.bipolar())));
                const auto l = db (level (y, 5.0, 14.0, rate));
                if (seconds <= 0.0)
                    reference = l;
                expectWithinAbsoluteError (l, reference, 1.0, juce::String (seconds) + " s");
            }
        }

        beginTest ("a new Bloom makes no step above the signal's own");
        {
            Bloom b { liv::algorithms::ambientSpace.bloom[0] };
            b.setLength ({ 1.0 });
            b.prepare ({ rate, 64 });
            std::vector<float> y;
            for (int n = 0; n < static_cast<int> (8.0 * rate); ++n)
            {
                if (n == static_cast<int> (4.0 * rate))
                    b.setLength ({ 3.0 });
                if (n == static_cast<int> (4.05 * rate))   // during the fade: waits
                    b.setLength ({ 0.5 });
                y.push_back (b.process (static_cast<float> (std::sin (tau * 220.0 * n / rate))));
            }
            const auto at = [] (double t) { return static_cast<std::size_t> (t * rate); };
            auto own = 0.0f;   // the steepest the steady tone gets at any of the three
            for (const auto seconds : { 1.0, 3.0, 0.5 })
            {
                Bloom steady { liv::algorithms::ambientSpace.bloom[0] };
                steady.setLength ({ seconds });
                steady.prepare ({ rate, 64 });
                std::vector<float> x;
                for (int n = 0; n < static_cast<int> (5.0 * rate); ++n)
                    x.push_back (steady.process (static_cast<float> (std::sin (tau * 220.0 * n / rate))));
                own = std::max (own, largestStep (x, at (4.0), at (5.0)));
            }
            expectLessThan (largestStep (y, at (3.9), at (5.0)), 1.1f * own);
        }
    }
};

class AmbientTests : public juce::UnitTest
{
public:
    AmbientTests() : UnitTest ("Ambient", "dsp") {}

    void runTest() override
    {
        beginTest ("the tail falls 60 dB in Decay, within 10%");
        for (const auto decay : { 1.0, 3.0, 12.0, 60.0 })
            for (const auto& [speed, depth] : { std::pair { 0.2, 0.0f }, { 0.02, 1.0f }, { 5.0, 1.0f } })
            {
                auto s = plain (decay);
                s.rate = { speed };
                s.depth = depth;
                const auto got = tailOf (s, std::min (decay * 0.8, 15.0));
                logMessage ("Decay " + juce::String (decay) + " s, Rate " + juce::String (speed) + ", Depth " + juce::String (depth) + ": " + juce::String (got, 2) + " s");
                expectWithinAbsoluteError (got, decay, 0.1 * decay);
            }

        beginTest ("Tone is where the tail falls twice as fast");
        {
            auto s = plain (6.0);
            s.tone = { 2000.0 };
            auto r = make (s);
            // Many tones close together: one alone would beat.
            const auto out = play (*r, 5.0, rate, [] (double t, int) {
                auto x = 0.0;
                if (t < 0.5)
                    for (int i = -5; i <= 5; ++i)
                        x += 0.05 * std::sin (tau * (2000.0 + 13.0 * i) * t + i * i);
                return std::pair { static_cast<float> (x), static_cast<float> (x) };
            });
            const auto e = envelope (out, 0.1);
            expectWithinAbsoluteError (fallTime (e, 0.1, 10, 40), 3.0, 0.4);
        }
    }
};

class AmbientShimmerTests : public juce::UnitTest
{
public:
    AmbientShimmerTests() : UnitTest ("Ambient shimmer", "dsp") {}

    void runTest() override
    {
        beginTest ("Shimmer takes a 220 Hz tone to 440, then 880 Hz");
        {
            auto s = plain (20.0);
            s.shimmer = 0.5f;
            auto r = make (s);
            const auto out = play (*r, 6.0, rate, [] (double t, int) {
                const auto x = t < 0.5 ? static_cast<float> (0.3 * std::sin (tau * 220.0 * t)) : 0.0f;
                return std::pair { x, x };
            });
            const auto around = [&] (double f, double from, double to) {
                auto power = 0.0;
                for (int i = -20; i <= 20; ++i)
                    power += std::pow (toneAt (out.left, f + i, from, to, rate), 2.0);
                return db (std::sqrt (power));
            };
            logMessage ("220, 440, 880 Hz at 1 s: " + juce::String (around (220, 0.6, 1.6), 1) + ", " + juce::String (around (440, 0.6, 1.6), 1) + ", " + juce::String (around (880, 0.6, 1.6), 1)
                        + " dB; at 5 s: " + juce::String (around (220, 5, 6), 1) + ", " + juce::String (around (440, 5, 6), 1) + ", " + juce::String (around (880, 5, 6), 1) + " dB");
            const auto between = around (330, 5, 6);
            expectGreaterThan (around (440, 5, 6), between + 12.0);
            expectGreaterThan (around (880, 5, 6), between + 12.0);
            // The higher octave gains on the lower ones as the tail goes on.
            expectGreaterThan (around (880, 5, 6) - around (220, 5, 6), around (880, 0.6, 1.6) - around (220, 0.6, 1.6) + 3.0);
        }

        beginTest ("Shimmer never makes the tail longer than Decay, plus 10%");
        for (const auto interval : { Interval::octaveUp, Interval::fifthUp, Interval::octaveAndFifth, Interval::octaveDown })
            for (const auto shimmer : { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                auto s = plain (20.0);
                s.shimmer = shimmer;
                s.interval = interval;
                const auto got = tailOf (s, 10.0);
                logMessage ("Interval " + juce::String (static_cast<int> (interval)) + ", Shimmer " + juce::String (shimmer) + ": " + juce::String (got, 1) + " s of 20");
                expectLessThan (got, 22.0);
                expectGreaterThan (got, 0.0);
            }
    }
};

class AmbientLimitTests : public juce::UnitTest
{
public:
    AmbientLimitTests() : UnitTest ("Ambient limits", "dsp") {}

    void runTest() override
    {
        beginTest ("full noise for 60 s at Decay 60 stays bounded, and dies after");
        for (const auto interval : { Interval::octaveUp, Interval::octaveDown })
        {
            auto s = plain (60.0);
            s.shimmer = 1.0f;
            s.depth = 1.0f;
            s.interval = interval;
            auto r = make (s);
            Random noise { 3 };
            auto peak = 0.0f, tank = 0.0f, during = 0.0f, after = 0.0f;
            for (int n = 0; n < static_cast<int> (90.0 * rate); ++n)
            {
                const auto x = n < static_cast<int> (60.0 * rate) ? static_cast<float> (noise.bipolar()) : 0.0f;
                const auto p = r->processParts (x, -x);
                peak = std::max ({ peak, std::abs (p.left), std::abs (p.right) });
                tank = std::max (tank, r->tankLevel());
                if (n / static_cast<int> (rate) == 59) during = std::max (during, std::abs (p.left));
                if (n / static_cast<int> (rate) == 89) after = std::max (after, std::abs (p.left));
            }
            logMessage ("peak " + juce::String (peak, 2) + ", tank " + juce::String (tank, 2));
            expectLessThan (peak, 4.0f);
            expectLessThan (after, 0.1f * during);
        }

        beginTest ("the soft limit isn't reached at the defaults by loud pink noise");
        {
            auto r = make ({});
            Pink left, right;
            for (int i = 0; i < 9999; ++i)
                right.next();
            auto tank = 0.0f;
            for (int n = 0; n < static_cast<int> (30.0 * rate); ++n)
            {
                // Peaks at full scale or just over.
                r->processParts (0.35f * left.next(), 0.35f * right.next());
                tank = std::max (tank, r->tankLevel());
            }
            logMessage ("tank at most " + juce::String (tank, 2) + " of " + juce::String (liv::algorithms::ambientSpace.limitKnee, 2));
            expectLessThan (tank, liv::algorithms::ambientSpace.limitKnee);
        }
    }
};

class AmbientHoldTests : public juce::UnitTest
{
public:
    AmbientHoldTests() : UnitTest ("Ambient hold", "dsp") {}

    void runTest() override
    {
        beginTest ("Hold keeps the level within 3 dB for 30 s and lets nothing new in");
        for (const auto& [speed, depth] : { std::pair { 0.167, 0.25f }, { 0.02, 1.0f }, { 5.0, 1.0f } })
        {
            AmbientSettings s;
            s.rate = { speed };
            s.depth = depth;
            auto r = make (s);
            auto quiet = make (s);
            Pink noise;
            std::vector<float> held, alone;
            for (int n = 0; n < static_cast<int> (34.0 * rate); ++n)
            {
                if (n == static_cast<int> (3.0 * rate))
                {
                    s.hold = true;
                    r->set (s);
                    quiet->set (s);
                }
                const auto x = 0.3f * noise.next();
                const auto before = n < static_cast<int> (3.0 * rate);
                const auto p = r->processParts (x, x);                       // plays on over the hold
                const auto q = quiet->processParts (before ? x : 0.0f, before ? x : 0.0f);
                held.push_back (p.left);
                alone.push_back (q.left);
            }
            const auto start = db (level (held, 3.2, 4.2, rate)), end = db (level (held, 33.0, 34.0, rate));
            logMessage ("Rate " + juce::String (speed) + ", Depth " + juce::String (depth) + ": " + juce::String (start, 2) + " dB, 30 s later " + juce::String (end, 2) + " dB");
            expectWithinAbsoluteError (end, start, 3.0);

            auto difference = 0.0f;   // once the gate has closed, what is played makes none
            for (std::size_t i = 0; i < held.size(); ++i)
                difference = std::max (difference, std::abs (held[i] - alone[i]));
            const auto loudest = *std::max_element (held.begin(), held.end());
            expectLessThan (difference, 0.02f * loudest);

            s.hold = false;
            r->set (s);
            const auto after = play (*r, 8.0, rate, [] (double, int) { return std::pair { 0.0f, 0.0f }; });
            expectLessThan (db (level (after.left, 6.0, 7.0, rate)), end - 20.0, "off again, it falls");
        }
    }
};

class AmbientPlayOverTests : public juce::UnitTest
{
public:
    AmbientPlayOverTests() : UnitTest ("Ambient play over", "dsp") {}

    void runTest() override
    {
        beginTest ("the held sound stays, whatever is played over it, and doesn't climb");
        {
            // One is played over from 6 to 31 s and the other isn't. Once
            // that has faded, both must hold the same.
            auto s = plain (4.0);
            s.shimmer = 0.5f;
            s.depth = 0.15f;
            s.playOver = true;
            auto played = make (s), alone = make (s);
            Pink noise;
            std::vector<float> x, y;
            for (int n = 0; n < static_cast<int> (52.0 * rate); ++n)
            {
                if (n == static_cast<int> (2.0 * rate))
                {
                    s.hold = true;
                    played->set (s);
                    alone->set (s);
                }
                const auto t = n / rate;
                auto chord = 0.0;   // close tones, eased in and out: one alone would beat
                if (t < 1.8)
                    for (int i = -5; i <= 5; ++i)
                        chord += 0.05 * std::sin (tau * (220.0 + 1.7 * i) * t + i * i) * std::min ({ 1.0, t / 0.1, (1.8 - t) / 0.1 });
                const auto over = t > 6.0 && t < 31.0 ? 0.5f * noise.next() : 0.0f;
                x.push_back (played->processParts (static_cast<float> (chord) + over, static_cast<float> (chord) - over).left);
                y.push_back (alone->processParts (static_cast<float> (chord), static_cast<float> (chord)).left);
            }
            const auto around = [&] (double f, double from, double to) {
                auto power = 0.0;
                for (int i = -20; i <= 20; ++i)
                    power += std::pow (toneAt (y, f + i, from, to, rate), 2.0);
                return db (std::sqrt (power));
            };
            const auto first = db (level (y, 12.0, 20.0, rate)), last = db (level (y, 44.0, 52.0, rate));
            std::vector<float> difference;
            for (std::size_t n = 0; n < x.size(); ++n)
                difference.push_back (x[n] - y[n]);
            const auto over = db (level (difference, 25.0, 31.0, rate)), left = db (level (difference, 48.0, 52.0, rate));
            logMessage ("held " + juce::String (first, 1) + " dB, 32 s later " + juce::String (last, 1) + "; played over it " + juce::String (over, 1) + ", 17 s after that stopped " + juce::String (left, 1));
            expectWithinAbsoluteError (last, first, 3.0);
            expectGreaterThan (over, first - 20.0, "what is played over it is heard");
            expectLessThan (left, first - 60.0, "and leaves the held half as it was");
            const auto climbed = around (440, 44.0, 52.0) - around (440, 12.0, 20.0);
            logMessage ("440 Hz in the held half: " + juce::String (climbed, 1) + " dB more after 32 s");
            expectLessThan (climbed, 3.0);
        }

        beginTest ("the hold is as loud as the tail it caught, within 1.5 dB");
        {
            auto s = plain (30.0);
            s.playOver = true;
            // The power of eight bursts, so that chance beats average out.
            auto before = 0.0, after = 0.0;
            for (int run = 0; run < 8; ++run)
            {
                s.hold = false;
                auto r = make (s);
                Random noise { static_cast<std::uint64_t> (100 + run) };
                std::vector<float> y;
                for (int n = 0; n < static_cast<int> (20.0 * rate); ++n)
                {
                    if (n == static_cast<int> (3.0 * rate))
                    {
                        s.hold = true;
                        r->set (s);
                    }
                    const auto on = n < static_cast<int> (1.0 * rate);
                    const auto l = on ? static_cast<float> (0.5 * noise.bipolar()) : 0.0f, q = on ? static_cast<float> (0.5 * noise.bipolar()) : 0.0f;
                    y.push_back (r->processParts (l, q).left);
                }
                before += std::pow (level (y, 2.5, 3.0, rate), 2.0);
                after += std::pow (level (y, 18.0, 20.0, rate), 2.0);   // the live half has faded 30 dB
            }
            logMessage ("held " + juce::String (0.5 * db (after / before), 2) + " dB against the tail");
            expectWithinAbsoluteError (0.5 * db (after / before), 0.0, 1.5);
        }

        beginTest ("turned off during a hold, what still rings joins the pad");
        {
            auto s = plain (6.0);
            s.playOver = true;
            s.hold = true;
            auto r = make (s);
            Pink noise;
            std::vector<float> y;
            for (int n = 0; n < static_cast<int> (20.0 * rate); ++n)
            {
                if (n == static_cast<int> (2.0 * rate))
                {
                    s.playOver = false;
                    r->set (s);
                }
                const auto x = n < static_cast<int> (1.9 * rate) ? 0.5f * noise.next() : 0.0f;
                y.push_back (r->processParts (x, x).left);
            }
            expectWithinAbsoluteError (db (level (y, 18.0, 20.0, rate)), db (level (y, 3.0, 5.0, rate)), 1.0);
        }
    }
};

class AmbientControlTests : public juce::UnitTest
{
public:
    AmbientControlTests() : UnitTest ("Ambient controls", "dsp") {}

    void runTest() override
    {
        beginTest ("Width 0 gives both sides the same; a left-only sound starts louder on the left");
        {
            auto s = plain();
            s.width = 0.0f;
            auto narrow = make (s);
            const auto same = play (*narrow, 1.0, rate, burst (0.05));
            auto difference = 0.0f;
            for (std::size_t i = 0; i < same.left.size(); ++i)
                difference = std::max (difference, std::abs (same.left[i] - same.right[i]));
            expectLessThan (difference, 1.0e-6f);

            auto wide = make (plain());
            Pink noise;
            const auto out = play (*wide, 1.0, rate, [&] (double t, int) { return std::pair { t < 0.02 ? noise.next() : 0.0f, 0.0f }; });
            const auto l = db (level (out.left, 0.0, 0.2, rate)), r = db (level (out.right, 0.0, 0.2, rate));
            logMessage ("left " + juce::String (l, 1) + " dB, right " + juce::String (r, 1) + " dB");
            expectGreaterThan (l, r + 3.0);
        }

        beginTest ("moving a control makes no click");
        {
            // A 220 Hz tone has nothing above 3 kHz, and a click has. The
            // slope of the tone itself says little here: a control can move
            // it from a quiet place in the tank to a loud one. Shimmer sends
            // the tone above 3 kHz in time, so only its first 100 ms count.
            using Change = void (*) (AmbientSettings&);
            const std::pair<const char*, Change> changes[] {
                { "Size", [] (AmbientSettings& s) { s.size = 1.3; } },
                { "Rate", [] (AmbientSettings& s) { s.rate = { 5.0 }; } },
                { "Depth", [] (AmbientSettings& s) { s.depth = 1.0f; } },
                { "Width", [] (AmbientSettings& s) { s.width = 0.2f; } },
                { "Bloom", [] (AmbientSettings& s) { s.bloom = { 2.0 }; } },
                { "Tone", [] (AmbientSettings& s) { s.tone = { 1500.0 }; } },
                { "Low cut", [] (AmbientSettings& s) { s.lowCut = { 200.0 }; } },
                { "Decay", [] (AmbientSettings& s) { s.decayTime = { 3.0 }; } },
                { "Hold", [] (AmbientSettings& s) { s.hold = true; } },
                { "Hold, play over", [] (AmbientSettings& s) { s.hold = s.playOver = true; } },
                { "Shimmer", [] (AmbientSettings& s) { s.shimmer = 0.8f; } },
                { "Interval", [] (AmbientSettings& s) { s.interval = Interval::fifthUp; } },
            };
            for (const auto& [name, change] : changes)
            {
                auto s = plain (8.0);
                s.bloom = { 0.5 };
                const juce::String title { name };
                auto r = make (s);
                Biquad first, second;
                first.set (biquad::highpass ({ 3000.0 }, rate));
                second.set (biquad::highpass ({ 3000.0 }, rate));
                auto loudest = 0.0, above = 0.0;
                const auto end = title == "Shimmer" ? 4.1 : 6.0;
                for (int n = 0; n < static_cast<int> (end * rate); ++n)
                {
                    if (n == static_cast<int> (4.0 * rate))
                    {
                        change (s);
                        r->set (s);
                    }
                    const auto x = static_cast<float> (0.3 * std::sin (tau * 220.0 * n / rate));
                    const auto y = static_cast<double> (r->processParts (x, x).left);
                    const auto high = std::abs (second.process (first.process (y)));
                    if (n > static_cast<int> (3.0 * rate))
                    {
                        loudest = std::max (loudest, std::abs (y));
                        above = std::max (above, high);
                    }
                }
                expectLessThan (db (above / loudest), -60.0, title);
            }
        }

        beginTest ("the block size changes nothing");
        {
            auto a = make ({}), b = make ({});
            Pink noise;
            auto same = true;
            for (int n = 0; n < 48000; ++n)
            {
                const auto x = noise.next();
                b->set ({});   // as in blocks of one sample
                const auto p = a->processParts (x, x), q = b->processParts (x, x);
                same = same && juce::exactlyEqual (p.left, q.left);
            }
            expect (same);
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
            const auto block = static_cast<int> (0.1 * sampleRate);
            for (int i = 0; i < 60; ++i)
            {
                AmbientSettings s;
                s.predelay = { between (0.0, 0.5) };
                s.decayTime = { between (1.0, 60.0) };
                s.bloom = { between (0.0, 4.0) };
                s.shimmer = part();
                s.interval = static_cast<Interval> (random.nextBits() % 4);
                s.tone = { between (1000.0, 20000.0) };
                s.lowCut = { between (20.0, 500.0) };
                s.rate = { between (0.02, 5.0) };
                s.depth = part();
                s.size = between (0.5, 1.5);
                s.width = part();
                s.hold = random.uniform() < 0.2;
                s.playOver = random.uniform() < 0.5;
                r->set (s);
                for (int n = 0; n < block; ++n)
                {
                    const auto p = r->processParts (noise.next(), noise.next());
                    finite = finite && std::isfinite (p.left) && std::isfinite (p.right) && std::fpclassify (p.left) != FP_SUBNORMAL;
                    peak = std::max ({ peak, std::abs (p.left), std::abs (p.right) });
                }
            }
            expect (finite);
            expectLessThan (peak, 6.0f);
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

static PitchShifterTests pitchShifterTests;
static BloomTests bloomTests;
static AmbientTests ambientTests;
static AmbientShimmerTests ambientShimmerTests;
static AmbientLimitTests ambientLimitTests;
static AmbientHoldTests ambientHoldTests;
static AmbientPlayOverTests ambientPlayOverTests;
static AmbientControlTests ambientControlTests;
