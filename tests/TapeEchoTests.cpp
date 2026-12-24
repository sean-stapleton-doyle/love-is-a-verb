#include "../Source/dsp/Filters.h"
#include "../Source/dsp/Saturation.h"
#include "../Source/dsp/Spring.h"
#include "../Source/dsp/Tape.h"
#include "../Source/dsp/TapeEcho.h"
#include "../Source/algorithms/TapeEchoes.h"

#include <juce_core/juce_core.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

// Tests for the tape echo and its springs (docs/tape-echo.md, "Tests").
// Category "dsp": they need no host.

using namespace liv::units;
using namespace liv::units::literals;
using namespace liv::dsp;

namespace
{
    // A description with its heads out of order must fail the check.
    constexpr TapeEchoDescription outOfOrder()
    {
        auto d = liv::algorithms::tapeEcho;
        d.headDelaysAtFastest = {{ 131_ms, 69_ms, 189_ms }};
        return d;
    }

    static_assert (isValid (liv::algorithms::tapeEcho));
    static_assert (! isValid (outOfOrder()));
}

class TapeEchoDescriptionTests : public juce::UnitTest
{
public:
    TapeEchoDescriptionTests() : UnitTest ("Tape echo description", "dsp") {}

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;

        beginTest ("the head delays span the published ranges");
        {
            // Head 1 runs from 69 to 177 ms (docs/tape-echo.md, "Speeds and heads").
            expectWithinAbsoluteError (headDistance (d, 0) / d.fastestSpeed, 0.069, 1.0e-9);
            expectWithinAbsoluteError (headDistance (d, 0) / d.slowestSpeed, 0.177, 1.0e-9);
            expectWithinAbsoluteError (headDistance (d, 1) / d.slowestSpeed, 0.336, 1.0e-3);
            expectWithinAbsoluteError (headDistance (d, 2) / d.slowestSpeed, 0.485, 1.0e-3);
        }

        beginTest ("the checks catch a bad description");
        {
            expect (isValid (d));
            expect (! isValid (outOfOrder()));

            auto slow = d;
            slow.slowestSpeed = 0.05;   // head 3 would need 1.5 s of tape
            expect (! isValid (slow));

            auto spring = d;
            spring.springs[0].echoPeriod = 2_ms;   // shorter than its chain
            expect (! isValid (spring));

            auto limit = d;
            limit.limitKnee = limit.limitCeiling;   // no room to bend
            expect (! isValid (limit));
        }

        beginTest ("the springs' stretch is a whole number of samples");
        {
            // At 48 kHz: k = 7 and 6, so the transitions realised are
            // 3.43 and 4.00 kHz (docs/tape-echo.md, "The springs").
            expectEquals (spring::stretchAt (d.springs[0], 48000.0), 7L);
            expectEquals (spring::stretchAt (d.springs[1], 48000.0), 6L);
            expectWithinAbsoluteError (spring::realisedTransition (d.springs[0], 48000.0), 3428.6, 0.1);
            expectWithinAbsoluteError (spring::realisedTransition (d.springs[1], 48000.0), 4000.0, 0.1);
        }
    }
};

static TapeEchoDescriptionTests tapeEchoDescriptionTests;

class TapeTransportTests : public juce::UnitTest
{
public:
    TapeTransportTests() : UnitTest ("Tape transport", "dsp") {}

    // Seconds until the mean speed has covered 86% (1 - e^-2) of a step.
    static double settlingTime (double from, double to, double rate)
    {
        TapeTransport t;
        t.prepare (rate, liv::algorithms::tapeEcho);
        t.setWowFlutter (0.0);
        t.reset (from);
        t.setTarget (to);
        const auto goal = from + (1.0 - std::exp (-2.0)) * (to - from);
        for (int n = 1; n < static_cast<int> (10.0 * rate); ++n)
        {
            t.next();
            if ((to > from && t.mean() >= goal) || (to < from && t.mean() <= goal))
                return n / rate;
        }
        return -1.0;
    }

    static double rms (TapeTransport& t, double rate, double seconds)
    {
        auto sum = 0.0;
        const auto n = static_cast<int> (seconds * rate);
        for (int i = 0; i < n; ++i)
        {
            t.next();
            sum += t.flutter() * t.flutter();
        }
        return std::sqrt (sum / n);
    }

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;

        beginTest ("the motor is quicker up than down");
        {
            // 86% of a step takes two time constants: 1.0 s up, 1.8 s down
            // (docs/tape-echo.md, "Motor").
            expectWithinAbsoluteError (settlingTime (d.slowestSpeed, d.fastestSpeed, 48000.0), 2.0 * d.motorUp.value, 0.05);
            expectWithinAbsoluteError (settlingTime (d.fastestSpeed, d.slowestSpeed, 48000.0), 2.0 * d.motorDown.value, 0.09);
            expectWithinAbsoluteError (settlingTime (d.slowestSpeed, d.fastestSpeed, 96000.0), 2.0 * d.motorUp.value, 0.05);
        }

        beginTest ("the sinusoids have the depth set");
        {
            // Two parts, each a fundamental of 0.15% with harmonics at half
            // and a quarter: RMS = 0.15% x sqrt (2 x (1 + 1/4 + 1/16) / 2).
            TapeTransport t;
            t.prepare (48000.0, d);
            t.enableParts (true, false);
            t.setWowFlutter (1.0);
            t.reset (0.25);
            const auto expected = d.largestFlutter * std::sqrt (1.0 + 0.25 + 0.0625);
            expectWithinAbsoluteError (rms (t, 48000.0, 10.0), expected, 0.05 * expected);

            // Wow and flutter scales it.
            t.setWowFlutter (0.3);
            t.reset (0.25);
            expectWithinAbsoluteError (rms (t, 48000.0, 10.0), 0.3 * expected, 0.05 * 0.3 * expected);

            // The capstan's frequency follows the speed: v / 2πr.
            expectWithinAbsoluteError (t.partFrequency (0), 0.25 / (2.0 * std::numbers::pi * d.capstanRadius), 1.0e-6);
        }

        beginTest ("the drift has the standard deviation set");
        {
            TapeTransport t;
            t.prepare (8000.0, d);
            t.enableParts (false, true);
            t.setWowFlutter (1.0);
            t.reset (0.25);
            expectWithinAbsoluteError (rms (t, 8000.0, 240.0), d.largestDrift, 0.15 * d.largestDrift);
        }

        beginTest ("each instance wobbles in its own way, and the same after reset");
        {
            TapeTransport a (1), b (2);
            for (auto* t : { &a, &b })
            {
                t->prepare (48000.0, d);
                t->setWowFlutter (1.0);
                t->reset (0.25);
            }

            std::vector<double> first;
            auto apart = 0.0;
            for (int i = 0; i < 48000; ++i)
            {
                first.push_back (a.next());
                apart = std::max (apart, std::abs (first.back() - b.next()));
            }
            expect (apart > 1.0e-4, "two seeds give different flutter");

            a.reset (0.25);
            auto same = true;
            for (int i = 0; i < 48000; ++i)
                same = same && std::abs (a.next() - first[static_cast<std::size_t> (i)]) < 1.0e-15;
            expect (same, "reset replays the same flutter");
        }
    }
};

static TapeTransportTests tapeTransportTests;

class TapeDelayTests : public juce::UnitTest
{
public:
    TapeDelayTests() : UnitTest ("Tape delay and heads", "dsp") {}

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;
        constexpr double rate = 48000.0;

        beginTest ("at a steady speed each head's delay is its distance over the speed");
        {
            for (const auto speed : { d.slowestSpeed, 0.25, d.fastestSpeed })
            {
                TapeDelay tape;
                tape.prepare (rate, d);
                tape.reset (speed);

                // A ramp reads back exactly under cubic interpolation, so
                // what a head plays is the sample index it reads.
                for (int n = 0; n < static_cast<int> (rate); ++n)
                    tape.record (static_cast<float> (n % 32768), speed);

                for (std::size_t k = 0; k < tapeHeadCount; ++k)
                {
                    const auto wanted = headDistance (d, k) / speed * rate;
                    expectWithinAbsoluteError (tape.delay (k) * rate, wanted, 0.01);

                    const auto newest = static_cast<double> ((static_cast<int> (rate) - 1) % 32768);
                    const auto behind = std::fmod (newest - static_cast<double> (tape.play (k)) + 32768.0, 32768.0);
                    expectWithinAbsoluteError (behind, wanted, 0.01);
                }
            }
        }

        beginTest ("the latency is taken off every head");
        {
            TapeDelay tape;
            tape.prepare (rate, d, 7.5);
            tape.reset (0.25);
            for (int n = 0; n < 24000; ++n)
                tape.record (static_cast<float> (n), 0.25);

            // The ramp written at n arrived 7.5 samples late, so the head
            // reads 7.5 samples nearer the record head.
            const auto wanted = headDistance (d, 0) / 0.25 * rate - 7.5;
            expectWithinAbsoluteError (23999.0 - static_cast<double> (tape.play (0)), wanted, 0.01);
        }

        beginTest ("after a speed step the pitch is the speed now over the speed then");
        {
            TapeTransport motor;
            motor.prepare (rate, d);
            motor.setWowFlutter (0.0);
            motor.reset (d.slowestSpeed);

            TapeDelay tape;
            tape.prepare (rate, d);
            tape.reset (d.slowestSpeed);

            std::vector<double> speeds;
            motor.setTarget (d.fastestSpeed);
            auto worst = 0.0;
            auto previous = 0.0;
            const auto total = static_cast<int> (8.0 * rate);
            for (int n = 0; n < total; ++n)
            {
                const auto v = motor.next();
                speeds.push_back (v);
                tape.record (static_cast<float> (n % 4096), v);

                // The rate the head moves through recorded samples is the
                // pitch ratio; compare it with v (now) / v (when recorded).
                const auto read = static_cast<double> (n) - tape.delay (0) * rate;
                if (n > static_cast<int> (rate) && n < static_cast<int> (4.0 * rate))
                {
                    const auto ratio = read - previous;
                    const auto then = speeds[static_cast<std::size_t> (std::lround (read))];
                    worst = std::max (worst, std::abs (ratio / (v / then) - 1.0));
                }
                previous = read;
            }
            expectLessThan (worst, 0.005);

            // Once the motor has settled and one delay has passed, the
            // pitch is back to 1.
            const auto read = static_cast<double> (total - 1) - tape.delay (0) * rate;
            tape.record (0.0f, motor.next());
            const auto next = static_cast<double> (total) - tape.delay (0) * rate;
            expectWithinAbsoluteError (next - read, 1.0, 1.0e-4);
        }

        beginTest ("flutter moves each head's delay as the integral formula says");
        {
            // ε = Σ a sin (2πFt): each component moves a head's delay by
            // a sin (πFτ) / (πF), so heads at different delays carry
            // different flutter (docs/Space_Echo_Design_Research.md,
            // "What the echo hears").
            constexpr double speed = 0.25;
            TapeTransport motor;
            motor.prepare (rate, d);
            motor.enableParts (true, false);
            motor.setWowFlutter (1.0);
            motor.reset (speed);

            TapeDelay tape;
            tape.prepare (rate, d);
            tape.reset (speed);

            for (std::size_t k = 0; k < tapeHeadCount; ++k)
            {
                // Run in for a second, then measure for four.
                std::vector<double> delays;
                for (int n = 0; n < static_cast<int> (5.0 * rate); ++n)
                {
                    tape.record (0.0f, motor.next());
                    if (n >= static_cast<int> (rate))
                        delays.push_back (tape.delay (k));
                }

                auto mean = 0.0;
                for (auto t : delays)
                    mean += t;
                mean /= static_cast<double> (delays.size());
                auto variance = 0.0;
                for (auto t : delays)
                    variance += (t - mean) * (t - mean);
                const auto measured = std::sqrt (variance / static_cast<double> (delays.size()));

                const auto tau = headDistance (d, k) / speed;
                auto predicted = 0.0;
                for (const auto radius : { d.capstanRadius, d.pinchRollerRadius })
                    for (const auto [h, a] : { std::pair { 1.0, 1.0 }, std::pair { 2.0, 0.5 }, std::pair { 3.0, 0.25 } })
                    {
                        const auto f = h * speed / (2.0 * std::numbers::pi * radius);
                        const auto amplitude = d.largestFlutter * a * std::abs (std::sin (std::numbers::pi * f * tau)) / (std::numbers::pi * f);
                        predicted += amplitude * amplitude / 2.0;
                    }
                predicted = std::sqrt (predicted);
                expectWithinAbsoluteError (measured, predicted, 0.1 * predicted);
            }
        }
    }
};

static TapeDelayTests tapeDelayTests;

namespace
{
    // The amplitude of the component at f in x (one DFT bin; x holds a
    // whole number of its periods).
    double amplitudeAt (const std::vector<float>& x, double f, double rate)
    {
        auto re = 0.0, im = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n)
        {
            const auto w = 2.0 * std::numbers::pi * f * static_cast<double> (n) / rate;
            re += x[n] * std::cos (w);
            im -= x[n] * std::sin (w);
        }
        return 2.0 * std::sqrt (re * re + im * im) / static_cast<double> (x.size());
    }

    // A sine through the tape curve: run in, then `length` samples kept.
    std::vector<float> throughCurve (double f, double amplitude, double driveDb, std::size_t length, double rate = 48000.0)
    {
        TapeCurve curve;
        curve.setCurve (liv::algorithms::tapeEcho.curveGain, std::pow (10.0, driveDb / 20.0));
        std::vector<float> out;
        for (std::size_t n = 0; n < length + 4800; ++n)
        {
            const auto y = curve.process (static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * f * static_cast<double> (n) / rate)));
            if (n >= 4800)
                out.push_back (y);
        }
        return out;
    }

    double db (double x) { return 20.0 * std::log10 (x); }
}

class TapePathTests : public juce::UnitTest
{
public:
    TapePathTests() : UnitTest ("Tape curve, preamp and filters", "dsp") {}

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;
        constexpr double rate = 48000.0;

        beginTest ("the tape curve's latency");
        {
            // A small ramp stays in the curve's straight part and comes out
            // late by exactly the latency: the filters have linear phase.
            TapeCurve curve;
            curve.setCurve (d.curveGain, 1.0);
            std::vector<double> y;
            for (int n = 0; n < 400; ++n)
                y.push_back (curve.process (1.0e-5f * static_cast<float> (n)));
            const auto slope = y[300] - y[299];
            expectWithinAbsoluteError (300.0 - y[300] / slope, TapeCurve::latency, 0.01);
        }

        beginTest ("a full-scale sine at Tape drive 0 dB gives 3% third harmonic");
        {
            const auto out = throughCurve (1000.0, 1.0, 0.0, 4800);
            const auto third = amplitudeAt (out, 3000.0, rate) / amplitudeAt (out, 1000.0, rate);
            expectWithinAbsoluteError (third, 0.03, 0.005);
        }

        beginTest ("the small-signal gain is 1 at every drive");
        {
            for (const auto driveDb : { -12.0, 0.0, 12.0 })
            {
                const auto out = throughCurve (1000.0, 1.0e-3, driveDb, 4800);
                expectWithinAbsoluteError (db (amplitudeAt (out, 1000.0, rate) / 1.0e-3), 0.0, 0.1);
            }
        }

        beginTest ("hard drive aliases at least 60 dB below the fundamental, up to 20 kHz");
        {
            // 5 kHz at +12 dB: the harmonics sit on multiples of 500 bins of
            // 10 Hz; every other bin is alias (or nothing). Above 20 kHz the
            // half-band's transition band (-6 dB at 24 kHz, by design) lets
            // the 25 kHz harmonic fold to 23 kHz; in the loop the record
            // low-pass at 8 kHz takes it out (docs/tape-echo.md, "Tape curve").
            const auto out = throughCurve (5000.0, 1.0, 12.0, 4800);
            const auto fundamental = amplitudeAt (out, 5000.0, rate);
            auto worst = 0.0;
            for (int bin = 10; bin <= 2000; bin += 10)
                if (bin % 500 != 0)
                    worst = std::max (worst, amplitudeAt (out, bin * 10.0, rate));
            expectLessThan (db (worst / fundamental), -60.0);
            logMessage ("worst alias up to 20 kHz: " + juce::String (db (worst / fundamental), 1) + " dB");
        }

        beginTest ("the playback loss's corner follows the speed");
        {
            for (const auto speed : { d.slowestSpeed, d.fastestSpeed })
            {
                const auto k = biquad::lowpass (Hertz { d.lossPerSpeed * speed }, rate);
                // Find the -3 dB point by bisection.
                auto lo = 100.0, hi = 23000.0;
                for (int i = 0; i < 60; ++i)
                {
                    const auto mid = 0.5 * (lo + hi);
                    (db (magnitudeAt (k, mid, rate)) > -3.0103 ? lo : hi) = mid;
                }
                expectWithinAbsoluteError (lo, d.lossPerSpeed * speed, 0.02 * d.lossPerSpeed * speed);
            }
        }

        beginTest ("the tone shelves are flat at 0 dB and reach ±10 dB");
        {
            const auto g = std::pow (10.0, 10.0 / 20.0);
            for (const auto f : { 20.0, 1000.0, 20000.0 })
            {
                expectWithinAbsoluteError (db (magnitudeAt (biquad::lowShelf (d.bassCorner, 1.0, rate), f, rate)), 0.0, 1.0e-9);
                expectWithinAbsoluteError (db (magnitudeAt (biquad::highShelf (d.trebleCorner, 1.0, rate), f, rate)), 0.0, 1.0e-9);
            }
            expectWithinAbsoluteError (db (magnitudeAt (biquad::lowShelf (d.bassCorner, g, rate), 20.0, rate)), 10.0, 0.5);
            expectWithinAbsoluteError (db (magnitudeAt (biquad::lowShelf (d.bassCorner, 1.0 / g, rate), 20.0, rate)), -10.0, 0.5);
            expectWithinAbsoluteError (db (magnitudeAt (biquad::highShelf (d.trebleCorner, g, rate), 20000.0, rate)), 10.0, 0.5);
            expectWithinAbsoluteError (db (magnitudeAt (biquad::highShelf (d.trebleCorner, 1.0 / g, rate), 20000.0, rate)), -10.0, 0.5);
            // ...and leave the other end alone.
            expectWithinAbsoluteError (db (magnitudeAt (biquad::lowShelf (d.bassCorner, g, rate), 20000.0, rate)), 0.0, 0.1);
            expectWithinAbsoluteError (db (magnitudeAt (biquad::highShelf (d.trebleCorner, g, rate), 20.0, rate)), 0.0, 0.1);
        }

        beginTest ("the record band-pass blocks DC");
        {
            const auto k = biquad::highpass (d.recordLow, rate);
            expectLessThan (magnitudeAt (k, 0.0, rate), 1.0e-9);
            expectWithinAbsoluteError (db (magnitudeAt (k, 1000.0, rate) * magnitudeAt (biquad::lowpass (d.recordHigh, rate), 1000.0, rate)), 0.0, 0.1);
        }

        beginTest ("the preamp's gain and limit");
        {
            for (const auto inputDb : { -12.0, 0.0, 24.0 })
            {
                Preamp p;
                const auto gain = std::pow (10.0, inputDb / 20.0);
                p.setGain (gain);
                std::vector<float> out;
                for (int n = 0; n < 9600; ++n)
                {
                    const auto y = p.process (static_cast<float> (1.0e-4 * std::sin (2.0 * std::numbers::pi * 1000.0 * n / rate)));
                    if (n >= 4800)
                        out.push_back (y);
                }
                // tanh's slope at the offset, and the antialiasing's
                // average of two samples, cos (pi f / fs).
                const auto slope = 1.0 - std::tanh (Preamp::offset) * std::tanh (Preamp::offset);
                const auto average = std::cos (std::numbers::pi * 1000.0 / rate);
                expectWithinAbsoluteError (db (amplitudeAt (out, 1000.0, rate) / 1.0e-4), db (gain * slope * average), 0.01);
            }

            // At +24 dB a full-scale input is held within tanh's limits.
            Preamp p;
            p.setGain (std::pow (10.0, 24.0 / 20.0));
            auto peak = 0.0f;
            for (int n = 0; n < 4800; ++n)
                peak = std::max (peak, std::abs (p.process (static_cast<float> (std::sin (2.0 * std::numbers::pi * 100.0 * n / rate)))));
            expectLessOrEqual (static_cast<double> (peak), 1.0 + std::tanh (Preamp::offset) + 1.0e-6);
        }
    }
};

static TapePathTests tapePathTests;

class SoftLimiterTests : public juce::UnitTest
{
public:
    SoftLimiterTests() : UnitTest ("Soft limiter", "dsp") {}

    static SoftLimiter made (double rate)
    {
        const auto& d = liv::algorithms::tapeEcho;
        SoftLimiter l;
        l.prepare (rate, d.limitRelease.value);
        l.setShape (d.limitKnee, d.limitCeiling);
        l.reset();
        return l;
    }

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;
        constexpr double rate = 48000.0;

        beginTest ("below the knee it changes nothing");
        {
            auto l = made (rate);
            auto largest = 0.0f;
            for (int n = 0; n < static_cast<int> (rate); ++n)
            {
                const auto x = static_cast<float> (0.69 * std::sin (2.0 * std::numbers::pi * 440.0 * n / rate));
                largest = std::max (largest, std::abs (l.process (x) - x));
            }
            expectEquals (largest, 0.0f);
        }

        beginTest ("the curve bends smoothly at the knee and only rises");
        {
            auto l = made (rate);
            const auto k = d.limitKnee;
            expectEquals (l.gainAt (k), 1.0f);
            // Same slope on both sides of the knee: just above it the level
            // out is the level in, to first order.
            const auto e = k + 1.0e-3f;
            expectWithinAbsoluteError (e * l.gainAt (e), e, 1.0e-6f);

            // Far above the knee tanh rounds to 1 in float, so the level
            // lands on the ceiling, and level × gain can fall an ulp short.
            auto last = 0.0f, falls = 0.0f, highest = 0.0f;
            for (auto level = 0.01f; level < 100.0f; level *= 1.05f)
            {
                const auto out = level * l.gainAt (level);
                falls = std::max (falls, last - out);
                highest = std::max (highest, out);
                last = out;
            }
            expectLessOrEqual (falls, 1.0e-6f);
            expectLessOrEqual (highest, d.limitCeiling);
        }

        beginTest ("no sample passes the ceiling, however loud");
        {
            auto l = made (rate);
            Random r (11);
            auto peak = 0.0f;
            for (int n = 0; n < static_cast<int> (2.0 * rate); ++n)
            {
                // Bursts of noise up to +26 dBFS, with sudden steps.
                const auto loud = (n / 4800) % 2 == 0 ? 20.0 : 0.3;
                peak = std::max (peak, std::abs (l.process (static_cast<float> (loud * r.bipolar()))));
            }
            expectLessOrEqual (peak, d.limitCeiling);
            expectGreaterThan (peak, 0.95f * d.limitCeiling);
        }

        beginTest ("after a loud passage the gain comes back with the release");
        {
            auto l = made (rate);
            for (int n = 0; n < static_cast<int> (0.1 * rate); ++n)
                l.process (static_cast<float> (20.0 * std::sin (2.0 * std::numbers::pi * 220.0 * n / rate)));

            // From 20 down to the knee takes the release time × ln (20 / 0.7),
            // 0.67 s; after 1 s a quiet tone passes untouched.
            auto changed = 0.0f;
            for (int n = 0; n < static_cast<int> (1.5 * rate); ++n)
            {
                const auto x = static_cast<float> (0.3 * std::sin (2.0 * std::numbers::pi * 220.0 * n / rate));
                const auto y = l.process (x);
                if (n >= static_cast<int> (rate))
                    changed = std::max (changed, std::abs (y - x));
            }
            expectEquals (changed, 0.0f);
        }
    }
};

static SoftLimiterTests softLimiterTests;

class TapeEchoLoopTests : public juce::UnitTest
{
public:
    TapeEchoLoopTests() : UnitTest ("Tape echo loop", "dsp") {}

    static TapeEchoSettings plain (int heads, float intensity)
    {
        TapeEchoSettings s;
        s.heads = heads;
        s.intensity = intensity;
        s.repeatRate = 1.0;     // the fastest tape: the most passes per second
        s.echoLevel = 1.0f;
        s.springLevel = 0.0f;
        s.wowFlutter = 0.0;
        return s;
    }

    // The echo's RMS over [from, to) seconds after a 0.1 s noise burst.
    static std::pair<double, double> burst (TapeEchoSettings s, double early, double late, double seconds)
    {
        constexpr double rate = 48000.0;
        TapeEcho echo (liv::algorithms::tapeEcho);
        echo.prepare ({ rate, 512 });
        echo.set (s);
        echo.reset();

        Random r (7);
        auto sumEarly = 0.0, sumLate = 0.0;
        const auto total = static_cast<int> (seconds * rate);
        for (int n = 0; n < total; ++n)
        {
            const auto in = n < static_cast<int> (0.1 * rate) ? static_cast<float> (0.1 * r.bipolar()) : 0.0f;
            const auto y = static_cast<double> (echo.processParts (in).left);
            const auto t = n / rate;
            if (t >= early && t < early + 1.0)
                sumEarly += y * y;
            if (t >= late && t < late + 1.0)
                sumLate += y * y;
        }
        return { std::sqrt (sumEarly / rate), std::sqrt (sumLate / rate) };
    }

    static bool dies (int heads, float intensity)
    {
        const auto [early, late] = burst (plain (heads, intensity), 1.0, 5.0, 6.0);
        return late < 0.1 * early;
    }

    static bool sustains (int heads, float intensity)
    {
        const auto [early, late] = burst (plain (heads, intensity), 1.0, 5.0, 6.0);
        return late > 0.5 * early;
    }

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;
        constexpr double rate = 48000.0;

        beginTest ("with one head and the tone flat, the threshold is near two thirds");
        {
            expect (dies (0, 0.62f), "Intensity 0.62 dies away");
            expect (sustains (0, 0.72f), "Intensity 0.72 sustains");
        }

        beginTest ("for every choice of heads the threshold lies between 0.55 and 0.75");
        {
            for (int heads = 0; heads < 7; ++heads)
            {
                expect (dies (heads, 0.55f), "heads choice " + juce::String (heads) + " dies at 0.55");
                expect (sustains (heads, 0.75f), "heads choice " + juce::String (heads) + " sustains at 0.75");
            }
        }

        beginTest ("above the threshold it starts from silence and settles under the soft limit");
        {
            TapeEcho echo (d);
            echo.prepare ({ rate, 512 });
            auto s = plain (6, 1.0f);
            s.wowFlutter = 0.3;
            echo.set (s);
            echo.reset();

            auto peak = 0.0f;
            auto lastSecond = 0.0;
            const auto total = static_cast<int> (10.0 * rate);
            for (int n = 0; n < total; ++n)
            {
                const auto y = echo.processParts (0.0f).left;
                peak = std::max (peak, std::abs (y));
                if (n >= total - static_cast<int> (rate))
                    lastSecond += static_cast<double> (y) * y;
            }
            lastSecond = std::sqrt (lastSecond / rate);

            // Without the limit, three heads in phase reached 4.6 here
            // (docs/tape-echo.md, "Soft limit").
            expectLessOrEqual (static_cast<double> (peak), static_cast<double> (d.limitCeiling));
            expectGreaterThan (lastSecond, 0.1);
            logMessage ("self-oscillation: peak " + juce::String (peak, 3) + ", RMS " + juce::String (lastSecond, 3));
        }

        beginTest ("the soft limit holds the echo under its ceiling at the loudest settings");
        {
            // The shelves sit after the tape curve, so with Bass and Treble
            // up the echo went far past the curve's ceiling: 17 (+25 dBFS)
            // before the limit.
            auto loudest = 0.0f;
            auto finite = true;
            for (const auto heads : { 0, 6 })
                for (const auto toneDb : { 0.0, 10.0 })
                    for (const auto driveDb : { -12.0, 0.0, 12.0 })
                        for (const auto played : { false, true })
                        {
                            TapeEcho echo (d);
                            echo.prepare ({ rate, 512 });
                            auto s = plain (heads, 1.0f);
                            s.repeatRate = 0.5;
                            s.bassDb = s.trebleDb = toneDb;
                            s.tapeDriveDb = driveDb;
                            s.inputDb = 24.0;
                            echo.set (s);
                            echo.reset();

                            for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
                            {
                                const auto in = played && n < static_cast<int> (rate)
                                                    ? static_cast<float> (std::sin (2.0 * std::numbers::pi * 110.0 * n / rate))
                                                    : 0.0f;
                                const auto p = echo.processParts (in);
                                finite = finite && std::isfinite (p.left);
                                loudest = std::max (loudest, std::abs (p.left));
                            }
                        }
            expect (finite);
            expectLessOrEqual (loudest, d.limitCeiling);
            logMessage ("loudest echo: " + juce::String (loudest, 4));
        }

        beginTest ("below the knee the soft limit leaves the echo as it was");
        {
            // The same echo with the limit moved out of reach.
            auto unlimited = d;
            unlimited.limitKnee = 100.0f;
            unlimited.limitCeiling = 101.0f;

            TapeEcho limited (d), open (unlimited);
            for (auto* echo : { &limited, &open })
            {
                echo->prepare ({ rate, 512 });
                echo->set (plain (6, 0.4f));
                echo->reset();
            }

            Random r (5);
            auto largest = 0.0f, difference = 0.0f;
            for (int n = 0; n < static_cast<int> (3.0 * rate); ++n)
            {
                const auto in = n < static_cast<int> (0.1 * rate) ? static_cast<float> (0.1 * r.bipolar()) : 0.0f;
                const auto a = limited.processParts (in).left;
                const auto b = open.processParts (in).left;
                largest = std::max (largest, std::abs (b));
                difference = std::max (difference, std::abs (a - b));
            }
            expectLessThan (largest, d.limitKnee);
            expectEquals (difference, 0.0f);
        }

        beginTest ("changing the heads while a tone plays doesn't click");
        {
            TapeEcho echo (d);
            echo.prepare ({ rate, 512 });
            auto s = plain (0, 0.3f);
            echo.set (s);
            echo.reset();

            std::vector<float> out;
            const auto switchAt = static_cast<int> (2.0 * rate);
            for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
            {
                if (n == switchAt)
                {
                    s.heads = 6;
                    echo.set (s);
                }
                out.push_back (echo.processParts (static_cast<float> (0.3 * std::sin (2.0 * std::numbers::pi * 220.0 * n / rate))).left);
            }

            const auto largestStep = [&out] (int from, int to)
            {
                auto m = 0.0f;
                for (auto n = from + 1; n < to; ++n)
                    m = std::max (m, std::abs (out[static_cast<std::size_t> (n)] - out[static_cast<std::size_t> (n - 1)]));
                return m;
            };
            const auto around = largestStep (switchAt - 480, switchAt + 960);
            const auto settled = std::max (largestStep (static_cast<int> (1.0 * rate), switchAt - 480),
                                           largestStep (switchAt + 960, static_cast<int> (4.0 * rate)));
            expectLessOrEqual (around, settled * 1.05f);
        }

        beginTest ("no NaN, no denormal, no growth across the ranges");
        {
            Random r (11);
            for (int trial = 0; trial < 12; ++trial)
            {
                TapeEchoSettings s;
                s.heads = static_cast<int> (r.uniform() * 7.0);
                s.repeatRate = r.uniform();
                s.intensity = static_cast<float> (0.6 * r.uniform());
                s.echoLevel = 1.0f;
                s.springLevel = static_cast<float> (r.uniform());
                s.bassDb = -10.0 + 20.0 * r.uniform();
                s.trebleDb = -10.0 + 20.0 * r.uniform();
                s.inputDb = -12.0 + 36.0 * r.uniform();
                s.tapeDriveDb = -12.0 + 24.0 * r.uniform();
                s.wowFlutter = r.uniform();
                s.predelay = Seconds { 0.5 * r.uniform() };

                // Keep below the threshold even with the tone boosted.
                if (gainPerPass (d, s) >= 0.95)
                    s.intensity = static_cast<float> (0.9 / gainPerPass (d, s) * s.intensity);

                TapeEcho echo (d);
                echo.prepare ({ rate, 512 });
                echo.set (s);
                echo.reset();

                auto finite = true, denormal = false;
                auto peakEarly = 0.0f, peakLate = 0.0f;
                for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
                {
                    const auto in = n < static_cast<int> (rate) ? static_cast<float> (r.bipolar()) : 0.0f;
                    const auto y = echo.processParts (in).left;
                    finite = finite && std::isfinite (y);
                    denormal = denormal || std::fpclassify (y) == FP_SUBNORMAL;
                    auto& peak = n < static_cast<int> (2.0 * rate) ? peakEarly : peakLate;
                    peak = std::max (peak, std::abs (y));
                }
                expect (finite, "finite at trial " + juce::String (trial));
                expect (! denormal, "no denormal at trial " + juce::String (trial));
                expectLessOrEqual (peakLate, peakEarly + 1.0e-3f);
            }
        }

        beginTest ("the tail length");
        {
            auto s = plain (0, 0.3f);
            s.repeatRate = 0.5;
            // 0.45 per pass: 60 dB takes 3 / -log10 (0.45) = 8.65 passes of
            // head 1 at 0.25 m/s (110 ms), plus the springs' 2 s.
            const auto tau = headDistance (d, 0) / targetSpeed (d, 0.5);
            expectWithinAbsoluteError (tapeEchoTail (d, s).value, tau * 3.0 / -std::log10 (0.45) + 2.0, 1.0e-5);
            s.intensity = 1.0f;
            expect (std::isinf (tapeEchoTail (d, s).value), "infinite above the threshold");
        }

        beginTest ("CPU time per second of audio (a measure, not a check)");
        {
            // Every head, the springs and full Wow and flutter: the most the
            // algorithm does. docs/tape-echo.md, "Done means", records the
            // Release figure.
            TapeEcho echo (d);
            auto s = plain (6, 0.5f);
            s.wowFlutter = 1.0;
            s.springLevel = 0.5f;
            echo.set (s);
            echo.prepare ({ 48000.0, 512 });
            juce::Random rng (3);
            std::vector<float> noise (48000 * 10);
            for (auto& x : noise)
                x = rng.nextFloat() * 2.0f - 1.0f;
            auto sink = 0.0f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (const auto x : noise)
            {
                const auto p = echo.processParts (x);
                sink += p.left + p.right;
            }
            const auto ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;
            logMessage ("CPU per second of audio: tape echo " + juce::String (ms, 2) + " ms (" + juce::String (ms / 10.0, 2) + " % of a core)");
            expect (std::isfinite (sink));
        }
    }
};

static TapeEchoLoopTests tapeEchoLoopTests;

class SpringTests : public juce::UnitTest
{
public:
    SpringTests() : UnitTest ("Spring", "dsp") {}

    // The decay time by Schroeder backward integration, fitted from -5 to
    // -35 dB.
    static double decayTime (const std::vector<float>& y, double rate)
    {
        std::vector<double> energy (y.size());
        auto sum = 0.0;
        for (std::size_t n = y.size(); n-- > 0;)
        {
            sum += static_cast<double> (y[n]) * y[n];
            energy[n] = sum;
        }
        const auto at = [&] (double db)
        {
            for (std::size_t n = 0; n < energy.size(); ++n)
                if (10.0 * std::log10 (energy[n] / energy[0]) <= db)
                    return static_cast<double> (n) / rate;
            return -1.0;
        };
        return 2.0 * (at (-35.0) - at (-5.0));
    }

    void runTest() override
    {
        const auto& d = liv::algorithms::tapeEcho;
        constexpr double rate = 48000.0;

        beginTest ("the stretched chain delays the transition frequency most");
        {
            for (const auto& s : d.springs)
            {
                AllpassChain chain;
                const auto k = spring::stretchAt (s, rate);
                chain.prepare (s.lowChain, k, s.lowCoefficient);

                std::vector<float> ir;
                for (int n = 0; n < 16384; ++n)
                    ir.push_back (chain.process (n == 0 ? 1.0f : 0.0f));

                // Group delay from the phase of the measured response.
                const auto phase = [&ir] (double f)
                {
                    auto re = 0.0, im = 0.0;
                    for (std::size_t n = 0; n < ir.size(); ++n)
                    {
                        const auto w = 2.0 * std::numbers::pi * f * static_cast<double> (n) / rate;
                        re += ir[n] * std::cos (w);
                        im -= ir[n] * std::sin (w);
                    }
                    return std::atan2 (im, re);
                };

                auto peakAt = 0.0, peak = 0.0;
                for (auto f = 500.0; f < 8000.0; f += 25.0)
                {
                    auto step = phase (f) - phase (f + 1.0);
                    while (step < 0.0)
                        step += 2.0 * std::numbers::pi;
                    const auto delaySamples = step / (2.0 * std::numbers::pi * 1.0 / rate);
                    if (delaySamples > peak)
                    {
                        peak = delaySamples;
                        peakAt = f;
                    }
                }
                const auto wanted = spring::realisedTransition (s, rate);
                expectWithinAbsoluteError (peakAt, wanted, 0.1 * wanted);
                logMessage ("most delayed at " + juce::String (peakAt, 0) + " Hz (" + juce::String (wanted, 0) + " Hz wanted)");
            }
        }

        beginTest ("each spring decays in 2 s");
        {
            for (const auto& s : d.springs)
            {
                Spring spring;
                spring.prepare (rate, s);
                std::vector<float> y;
                for (int n = 0; n < static_cast<int> (4.0 * rate); ++n)
                    y.push_back (spring.process (n == 0 ? 1.0f : 0.0f));
                const auto t = decayTime (y, rate);
                expectWithinAbsoluteError (t, s.decay.value, 0.1 * s.decay.value);
                logMessage ("spring decay " + juce::String (t, 2) + " s");
            }
        }

        beginTest ("the two springs differ, and each repeats after reset");
        {
            Spring left (1), right (2);
            left.prepare (rate, d.springs[0]);
            right.prepare (rate, d.springs[1]);
            std::vector<float> first;
            auto apart = 0.0f;
            for (int n = 0; n < 24000; ++n)
            {
                const auto x = n == 0 ? 1.0f : 0.0f;
                first.push_back (left.process (x));
                apart = std::max (apart, std::abs (first.back() - right.process (x)));
            }
            expectGreaterThan (apart, 1.0e-3f);

            left.reset();
            auto same = true;
            for (int n = 0; n < 24000; ++n)
                same = same && std::abs (left.process (n == 0 ? 1.0f : 0.0f) - first[static_cast<std::size_t> (n)]) < 1.0e-9f;
            expect (same, "reset replays the same spring");
        }
    }
};

static SpringTests springTests;
