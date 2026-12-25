#include "Harness.h"
#include "../Source/dsp/Filters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

// The LFOs through the whole plugin (docs/lfos.md, "Tests"). Category "render".

#if ! JucePlugin_IsSynth && ! JucePlugin_IsMidiEffect
using test::Harness;
using params::LfoTarget;
using params::Algorithm;

namespace
{
    constexpr std::array algorithmNames { "Plate", "Moorer", "FDN", "Gerzon", "Tape echo", "Expanse", "Ambient", "Spectral", "Resonator" };
    constexpr std::array targetNames { "Off", "Mix", "Tone", "Low cut", "Width", "Echo density", "Shimmer", "Grain position", "Grain density", "Grain pitch" };

    // Whether an algorithm has the control (docs/lfos.md, "Target").
    bool has (Algorithm algorithm, LfoTarget target)
    {
        switch (target)
        {
            case LfoTarget::mix:
            case LfoTarget::tone: return true;
            case LfoTarget::lowCut: return algorithm == Algorithm::ambient || algorithm == Algorithm::expanse;
            case LfoTarget::width: return algorithm != Algorithm::plate && algorithm != Algorithm::tapeEcho;
            case LfoTarget::echoDensity: return algorithm == Algorithm::expanse;
            case LfoTarget::shimmer: return algorithm == Algorithm::ambient;
            case LfoTarget::off:
            case LfoTarget::grainPosition:
            case LfoTarget::grainDensity:
            case LfoTarget::grainPitch: break;
        }
        return false;
    }

    using Input = std::function<float (int)>;
    using Change = std::function<void (Harness&, double)>;

    // Runs `seconds` through, in blocks of `size`; `change` hears the time
    // before each block.
    std::vector<float> run (Harness& h, double seconds, const Input& input, int size = test::blockSize, const Change& change = {})
    {
        h.processor.setRateAndBufferSizeDetails (test::sampleRate, size);
        h.processor.prepareToPlay (test::sampleRate, size);
        const auto length = static_cast<int> (seconds * test::sampleRate);
        std::vector<float> out;
        juce::MidiBuffer midi;
        for (int start = 0; start < length; start += size)
        {
            if (change)
                change (h, start / test::sampleRate);
            juce::AudioBuffer<float> buffer (2, std::min (size, length - start));
            for (int n = 0; n < buffer.getNumSamples(); ++n)
                for (int c = 0; c < 2; ++c)
                    buffer.setSample (c, n, input (2 * (start + n) + c));
            h.processor.processBlock (buffer, midi);
            for (int n = 0; n < buffer.getNumSamples(); ++n)
                for (int c = 0; c < 2; ++c)
                    out.push_back (buffer.getSample (c, n));
        }
        return out;
    }

    void route (Harness& h, LfoTarget target, float rate = 2.0f, float amount = 1.0f, float shape = 0.0f)
    {
        h.set (params::lfo1Target, static_cast<float> (target));
        h.set (params::lfo1Rate, rate);
        h.set (params::lfo1Amount, amount);
        h.set (params::lfo1Shape, shape);
    }

    // A 220 Hz tone, eased in.
    float tone (int n)
    {
        const auto t = static_cast<double> (n / 2) / test::sampleRate;
        return static_cast<float> (0.3 * std::min (1.0, t / 0.1) * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t));
    }

    // The power of what differs, against the whole, in decibels.
    double difference (const std::vector<float>& a, const std::vector<float>& b)
    {
        auto apart = 0.0, all = 0.0;
        for (std::size_t n = 0; n < a.size(); ++n)
        {
            apart += std::pow (static_cast<double> (a[n] - b[n]), 2.0);
            all += std::pow (static_cast<double> (b[n]), 2.0);
        }
        return 10.0 * std::log10 (std::max (apart, 1.0e-30) / all);
    }

    // What is above 3 kHz from 0.5 s on, against the whole, in decibels.
    double above (const std::vector<float>& x)
    {
        std::array<liv::dsp::Biquad, 6> high;
        for (auto& f : high)
            f.set (liv::dsp::biquad::highpass ({ 3000.0 }, test::sampleRate));
        auto top = 0.0, all = 0.0;
        for (std::size_t n = 0; n < x.size(); n += 2)
        {
            auto y = static_cast<double> (x[n]);
            for (auto& f : high)
                y = f.process (y);
            if (static_cast<double> (n / 2) > 0.5 * test::sampleRate)
            {
                top += y * y;
                all += static_cast<double> (x[n]) * static_cast<double> (x[n]);
            }
        }
        return 10.0 * std::log10 (std::max (top, 1.0e-30) / std::max (all, 1.0e-30));
    }
}

class LfoRenderTests : public juce::UnitTest
{
public:
    LfoRenderTests() : UnitTest ("Render: LFOs", "render") {}

    // The tape and its springs wander differently in each instance, so they
    // are still for the tests that compare two.
    static void prepare (Harness& h, Algorithm algorithm)
    {
        h.set (params::algorithm, static_cast<float> (algorithm));
        h.set (params::mix, 0.5f);
        h.set (params::wowFlutter, 0.0f);
        h.set (params::springLevel, 0.0f);
        h.set (params::width, 0.5f);
    }

    void runTest() override
    {
        const auto noise = [] (int n)
        {
            liv::dsp::Random r { static_cast<std::uint64_t> (n + 1) * 0x9E3779B97F4A7C15ull };
            r.nextBits();
            return static_cast<float> (0.3 * r.bipolar());
        };

        beginTest ("each target moves its control in the algorithms that have it, and nothing in the others");
        for (std::size_t m = 0; m < algorithmNames.size(); ++m)
        {
            const auto algorithm = static_cast<Algorithm> (m);
            Harness plain;
            prepare (plain, algorithm);
            // With both off, the LFOs' other settings make no difference.
            plain.set (params::lfo1Rate, 1.3f);
            plain.set (params::lfo2Amount, -1.0f);
            const auto still = run (plain, 1.0, noise);
            for (const auto target : { LfoTarget::off, LfoTarget::mix, LfoTarget::tone, LfoTarget::lowCut, LfoTarget::width, LfoTarget::echoDensity, LfoTarget::shimmer })
            {
                Harness h;
                prepare (h, algorithm);
                route (h, target);
                const auto out = run (h, 1.0, noise);
                // Each instance of the tape has a hiss of its own.
                const auto same = algorithm == Algorithm::tapeEcho ? difference (out, still) < -40.0 : out == still;
                expect (same != has (algorithm, target), juce::String (algorithmNames[m]) + ", " + targetNames[static_cast<std::size_t> (target)]);
            }
        }

        beginTest ("the grains' targets move the grains, and the taps' only by pitch");
        for (const auto taps : { false, true })
        {
            const auto grains = [&] (LfoTarget target)
            {
                Harness h;
                prepare (h, Algorithm::plate);
                h.set (params::grainOn, 1.0f);
                h.set (params::grainEngine, taps ? 1.0f : 0.0f);
                route (h, target);
                const auto out = run (h, 1.5, noise);
                auto largest = 0.0f;
                for (std::size_t n = 2; n < out.size(); ++n)
                {
                    expect (std::isfinite (out[n]));
                    largest = std::max (largest, std::abs (out[n]));
                }
                expectLessThan (largest, 3.0f);
                return out;
            };
            const auto still = grains (LfoTarget::off);
            for (const auto target : { LfoTarget::grainPosition, LfoTarget::grainDensity, LfoTarget::grainPitch })
                expect ((grains (target) == still) == (taps && target != LfoTarget::grainPitch), juce::String (taps ? "Taps, " : "Cloud, ") + targetNames[static_cast<std::size_t> (target)]);
        }

        beginTest ("Amount says how far, and two LFOs add up");
        {
            // Predelay keeps the reverb out for 0.5 s, a cycle at 2 Hz, so a
            // steady 1 comes out as 1 - Mix.
            const auto swing = [] (float amount, float second)
            {
                Harness h;
                h.set (params::mix, 0.5f);
                h.set (params::predelay, 500.0f);
                route (h, LfoTarget::mix, 2.0f, amount);
                h.set (params::lfo2Target, static_cast<float> (LfoTarget::mix));
                h.set (params::lfo2Rate, 2.0f);
                h.set (params::lfo2Shape, 0.0f);
                h.set (params::lfo2Amount, second);
                const auto out = run (h, 0.49, [] (int) { return 1.0f; });
                const auto quarter = 1.0f - out[static_cast<std::size_t> (2 * 0.135 * test::sampleRate)];
                const auto [low, high] = std::minmax_element (out.begin(), out.end());
                return std::array { 1.0f - *high, 1.0f - *low, quarter };
            };
            for (const auto& [amount, second, low, high] : { std::tuple { 1.0f, 0.0f, 0.0f, 1.0f }, { 0.5f, 0.0f, 0.25f, 0.75f }, { 0.5f, 0.5f, 0.0f, 1.0f },
                                                              { 0.5f, -0.5f, 0.5f, 0.5f }, { 1.0f, 1.0f, 0.0f, 1.0f } })
            {
                const auto got = swing (amount, second);
                logMessage ("Amounts " + juce::String (amount) + " and " + juce::String (second) + ": Mix from " + juce::String (got[0], 3) + " to " + juce::String (got[1], 3));
                expectWithinAbsoluteError (got[0], low, 0.02f);
                expectWithinAbsoluteError (got[1], high, 0.02f);
            }
            expectGreaterThan (swing (0.5f, 0.0f)[2], 0.7f);
            expectLessThan (swing (-0.5f, 0.0f)[2], 0.3f);
        }

        beginTest ("the block size doesn't change where the LFOs are, or what they do to Mix");
        {
            std::vector<float> first;
            for (const auto size : { 32, 64, 441, 2048 })
            {
                Harness h;
                h.set (params::predelay, 500.0f);
                h.set (params::mix, 0.5f);
                route (h, LfoTarget::mix, 1.7f, 0.8f, 2.0f);
                const auto out = run (h, 0.45, [] (int) { return 1.0f; }, size);
                if (first.empty())
                    first = out;
                auto largest = 0.0f;
                for (std::size_t n = 0; n < out.size(); ++n)
                    largest = std::max (largest, std::abs (out[n] - first[n]));
                expectLessThan (largest, 1.0e-4f);
            }
        }

        beginTest ("synced, the same bar gives the same value in blocks of 1, 64 and 480, and after a jump");
        {
            // Half a second of bar 9 at 90 BPM: blocks of 1 are slow.
            constexpr auto barNine = 32.0, quartersPerSample = 90.0 / 60.0 / test::sampleRate;
            const auto swing = [&] (int size, bool jump)
            {
                test::Host host;
                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::mix, 0.5f);
                route (h, LfoTarget::mix, 1.0f, 0.8f, 2.0f);
                h.set (params::lfo1Sync, static_cast<float> (liv::dsp::Sync::quarter));
                h.processor.setRateAndBufferSizeDetails (test::sampleRate, size);
                host.quarters = jump ? 5.7 : barNine;
                h.processor.prepareToPlay (test::sampleRate, size);
                juce::AudioBuffer<float> buffer (2, size);
                juce::MidiBuffer midi;
                const auto play = [&] (double from, int samples, bool keep)
                {
                    std::vector<float> seen;
                    for (int n = 0; n < samples; n += size)
                    {
                        host.quarters = from + n * quartersPerSample;
                        buffer.clear();
                        h.processor.processBlock (buffer, midi);
                        if (keep && (n + size) % 960 == 0)
                            seen.push_back (h.processor.lfoView (0).value);
                    }
                    return seen;
                };
                if (jump)
                    static_cast<void> (play (5.7, 9600, false));
                const auto seen = play (barNine, 24000, true);
                h.processor.setPlayHead (nullptr);
                return seen;
            };
            const auto wanted = swing (480, false);
            expectEquals (static_cast<int> (wanted.size()), 25);
            // The steps of 64 samples start elsewhere after a jump, which is up to 1.3 ms.
            for (const auto& [seen, within] : { std::pair { swing (1, false), 1.0e-4f }, std::pair { swing (64, false), 1.0e-4f }, std::pair { swing (480, true), 0.01f } })
                for (std::size_t n = 4; n < wanted.size(); ++n)
                    expectWithinAbsoluteError (seen[n], wanted[n], within);
            expectGreaterThan (*std::max_element (wanted.begin(), wanted.end()) - *std::min_element (wanted.begin(), wanted.end()), 0.2f);
        }

        beginTest ("no target clicks at full swing, nor does changing the target or the algorithm");
        for (std::size_t m = 0; m < algorithmNames.size(); ++m)
        {
            const auto algorithm = static_cast<Algorithm> (m);
            const auto measure = [&] (LfoTarget target, const Change& change = {})
            {
                Harness h;
                prepare (h, algorithm);
                h.set (params::mix, 1.0f);
                route (h, target);
                return above (run (h, 2.0, tone, test::blockSize, change));
            };
            // Some algorithms make harmonics of their own; the tape's are loudest
            // with Treble at its top.
            const auto alone = measure (LfoTarget::off, [&] (Harness& h, double)
            {
                if (algorithm == Algorithm::tapeEcho)
                    h.set (params::treble, params::ranges::trebleDb.max);
            });
            const auto check = [&] (const juce::String& what, double got)
            {
                logMessage (juce::String (algorithmNames[m]) + ", " + what + ": " + juce::String (got, 1) + " dB above 3 kHz; still, " + juce::String (alone, 1));
                expectLessThan (got, std::max (-60.0, alone + 3.0), juce::String (algorithmNames[m]) + ", " + what);
            };
            for (const auto target : { LfoTarget::mix, LfoTarget::tone, LfoTarget::lowCut, LfoTarget::width, LfoTarget::echoDensity, LfoTarget::shimmer })
                if (has (algorithm, target))
                    check (targetNames[static_cast<std::size_t> (target)], measure (target));
            check ("changing target", measure (LfoTarget::tone, [] (Harness& h, double t)
            {
                h.set (params::lfo1Target, static_cast<float> (static_cast<int> (t * 5.0) % 7));
                h.set (params::lfo1Shape, static_cast<float> (static_cast<int> (t * 3.0) % 3));
            }));
        }

        beginTest ("the LFOs leave every parameter where it was");
        {
            Harness h;
            route (h, LfoTarget::tone);
            h.set (params::lfo2Target, static_cast<float> (LfoTarget::grainPitch));
            std::vector<float> before;
            for (auto* p : h.processor.getParameters())
                before.push_back (p->getValue());
            run (h, 0.5, tone);
            std::size_t i = 0;
            for (auto* p : h.processor.getParameters())
                expectEquals (p->getValue(), before[i++]);
            expectGreaterThan (std::abs (h.processor.lfoView (0).value) + std::abs (h.processor.lfoView (1).value), 0.0f);
        }

        beginTest ("CPU time with both LFOs moving an algorithm (a measure, not a check)");
        for (std::size_t m = 0; m < algorithmNames.size(); ++m)
        {
            const auto cost = [&] (LfoTarget first, LfoTarget second)
            {
                auto best = 1.0e9;
                for (int go = 0; go < 3; ++go)
                {
                    Harness h;
                    prepare (h, static_cast<Algorithm> (m));
                    h.set (params::grainOn, 1.0f);
                    route (h, first);
                    h.set (params::lfo2Target, static_cast<float> (second));
                    const auto start = juce::Time::getMillisecondCounterHiRes();
                    run (h, 2.0, tone);
                    best = std::min (best, juce::Time::getMillisecondCounterHiRes() - start);
                }
                return best / 20.0;
            };
            const auto off = cost (LfoTarget::off, LfoTarget::off), on = cost (LfoTarget::tone, LfoTarget::grainPitch);
            logMessage ("LFO CPU, " + juce::String (algorithmNames[m]) + ": " + juce::String (off, 2) + " % of a core, " + juce::String (on - off, 2) + " more with both LFOs");
        }
    }
};

static LfoRenderTests lfoRenderTests;
#endif
