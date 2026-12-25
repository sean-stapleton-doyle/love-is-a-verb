#include "Harness.h"
#include "../Source/algorithms/Granulators.h"
#include "../Source/algorithms/Moorers.h"
#include "../Source/algorithms/Spectrals.h"
#include "../Source/algorithms/TapeEchoes.h"

#include <array>
#include <functional>
#include <memory>

// Render tests for the effect kind (PLUGIN_KIND effect), and the checks that
// hold for every kind. InstrumentTests.cpp and MidiEffectTests.cpp cover the
// others; each file registers only the tests for the kind being built.

using test::blockSize;
using test::Harness;
using test::Host;

#if ! JucePlugin_IsSynth && ! JucePlugin_IsMidiEffect
namespace
{
    bool near (float a, float b) { return std::abs (a - b) < 1.0e-4f; }
}

class EffectTests : public juce::UnitTest
{
public:
    EffectTests() : UnitTest ("Render: effect", "render") {}

    // Feeds an impulse on both inputs, then silence, for `blocks` blocks;
    // returns the output as one buffer.
    static juce::AudioBuffer<float> impulse (Harness& h, int blocks, float left = 1.0f, float right = 1.0f)
    {
        juce::AudioBuffer<float> all (2, blocks * blockSize);
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (int b = 0; b < blocks; ++b)
        {
            buffer.clear();
            if (b == 0)
            {
                buffer.setSample (0, 0, left);
                buffer.setSample (1, 0, right);
            }
            h.processor.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                all.copyFrom (c, b * blockSize, buffer, c, 0, blockSize);
        }
        return all;
    }

    // Feeds seeded stereo noise for `blocks` blocks; returns the input and
    // the output.
    static std::pair<juce::AudioBuffer<float>, juce::AudioBuffer<float>> noise (Harness& h, int blocks, std::uint64_t seed)
    {
        juce::AudioBuffer<float> in (2, blocks * blockSize);
        liv::dsp::Random r { seed };
        for (int n = 0; n < in.getNumSamples(); ++n)
        {
            in.setSample (0, n, static_cast<float> (0.3 * r.bipolar()));
            in.setSample (1, n, static_cast<float> (0.3 * r.bipolar()));
        }
        return { in, through (h, in) };
    }

    static float valueIn (const Harness& h, const char* id)
    {
        return const_cast<Harness&> (h).processor.getState().getRawParameterValue (id)->load();
    }

    // Runs a whole input through the processor, block by block.
    static juce::AudioBuffer<float> through (Harness& h, const juce::AudioBuffer<float>& in)
    {
        juce::AudioBuffer<float> out (2, in.getNumSamples());
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        for (int start = 0; start + blockSize <= in.getNumSamples(); start += blockSize)
        {
            for (int c = 0; c < 2; ++c)
                buffer.copyFrom (c, 0, in, c, start, blockSize);
            h.processor.processBlock (buffer, midi);
            for (int c = 0; c < 2; ++c)
                out.copyFrom (c, start, buffer, c, 0, blockSize);
        }
        return out;
    }

    void runTest() override
    {
        beginTest ("mix 0 passes the input unchanged");
        {
            Harness h;
            h.set (params::mix, 0.0f);
            const auto out = h.render (0.5f, -0.25f);
            expect (near (out.getSample (0, blockSize - 1), 0.5f));
            expect (near (out.getSample (1, blockSize - 1), -0.25f));
        }

        beginTest ("silence in gives silence out");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            const auto out = h.render (0.0f, 0.0f);
            expectEquals (out.getMagnitude (0, 0, blockSize), 0.0f);
            expectEquals (out.getMagnitude (1, 0, blockSize), 0.0f);
        }

        beginTest ("an impulse at full mix gives a decorrelated stereo tail");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            const auto out = impulse (h, 40);   // about 0.4 s

            // Energy after 200 ms, in both channels.
            const auto from = static_cast<int> (0.2 * test::sampleRate);
            const auto rest = out.getNumSamples() - from;
            expectGreaterThan (out.getRMSLevel (0, from, rest), 1.0e-4f);
            expectGreaterThan (out.getRMSLevel (1, from, rest), 1.0e-4f);

            // The two outputs come from different taps, so they differ.
            double difference = 0.0;
            for (int n = 0; n < out.getNumSamples(); ++n)
                difference += std::abs (out.getSample (0, n) - out.getSample (1, n));
            expectGreaterThan (difference, 1.0);
        }

        beginTest ("bypass passes the input through, whatever the settings");
        {
            Harness h;
            h.set (params::mix, 1.0f);
            h.set (params::decayTime, 10.0f);
            h.set (params::bypass, 1.0f);
            const auto out = h.render (0.5f, -0.25f);
            expectEquals (out.getSample (0, 0), 0.5f);
            expectEquals (out.getSample (1, 0), -0.25f);
            expectEquals (out.getSample (0, blockSize - 1), 0.5f);
            expectEquals (out.getSample (1, blockSize - 1), -0.25f);
        }

        beginTest ("Grain amount 0, with the grains on, leaves the output as the plate alone makes it");
        {
            Harness a, b;
            a.set (params::mix, 1.0f);
            b.set (params::mix, 1.0f);
            b.set (params::grainOn, 1.0f);
            b.set (params::grainAmount, 0.0f);
            b.set (params::grainDensity, 200.0f);   // grain settings do nothing while the amount is 0
            b.set (params::grainPitch, 7.0f);
            const auto outA = impulse (a, 20);
            const auto outB = impulse (b, 20);
            bool same = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < outA.getNumSamples(); ++n)
                    same = same && juce::exactlyEqual (outA.getSample (c, n), outB.getSample (c, n));
            expect (same);
        }

        beginTest ("Grain amount 1 changes the tail, and nothing goes non-finite");
        {
            Harness a, b;
            a.set (params::mix, 1.0f);
            b.set (params::mix, 1.0f);
            b.set (params::grainOn, 1.0f);
            b.set (params::grainAmount, 1.0f);
            b.set (params::grainPosition, 100.0f);
            const auto outA = impulse (a, 60);
            const auto outB = impulse (b, 60);
            double difference = 0.0;
            bool finite = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < outB.getNumSamples(); ++n)
                {
                    difference += std::abs (outA.getSample (c, n) - outB.getSample (c, n));
                    finite = finite && std::isfinite (outB.getSample (c, n));
                }
            expect (finite);
            expectGreaterThan (difference, 1.0);
        }

        beginTest ("the tail length follows the decay time and predelay");
        {
            Harness h;
            h.set (params::decayTime, 1.5f);
            const auto shortTail = h.processor.getTailLengthSeconds();
            expectWithinAbsoluteError (shortTail, 1.5, 1.0e-3);
            h.set (params::decayTime, 10.0f);
            h.set (params::predelay, 100.0f);
            const auto longTail = h.processor.getTailLengthSeconds();
            expectGreaterThan (shortTail, 1.0);
            expectGreaterThan (longTail, shortTail + 0.1);

            h.set (params::grainOn, 1.0f);
            h.set (params::grainAmount, 0.5f);
            h.set (params::grainFeedback, 0.0f);
            h.set (params::grainPosition, 500.0f);
            expectGreaterThan (h.processor.getTailLengthSeconds(), longTail + 0.5);
        }

        beginTest ("the grains' tail: added in Pre and Post, the longer in Parallel, infinite when frozen or sustaining");
        {
            Harness h;
            h.set (params::decayTime, 2.0f);
            h.set (params::predelay, 0.0f);
            const auto algorithmTail = h.processor.getTailLengthSeconds();

            h.set (params::grainOn, 1.0f);
            h.set (params::grainAmount, 0.5f);
            h.set (params::grainFeedback, 0.0f);
            h.set (params::grainPosition, 1000.0f);
            h.set (params::grainPositionSpray, 500.0f);
            h.set (params::grainDuration, 500.0f);
            const auto reach = 2.0;

            for (const auto order : { params::GrainOrder::pre, params::GrainOrder::post })
            {
                h.set (params::grainOrder, static_cast<float> (order));
                expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), algorithmTail + reach, 0.01);
            }
            h.set (params::grainOrder, static_cast<float> (params::GrainOrder::parallel));
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), std::max (algorithmTail, reach), 0.01);

            // Feedback 0.5 keeps 0.75 a pass: 60 dB takes 24 passes.
            h.set (params::grainOrder, static_cast<float> (params::GrainOrder::pre));
            h.set (params::grainFeedback, 0.5f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), algorithmTail + reach * 3.0 / -std::log10 (0.75), 0.05);

            // Buffer stretches Position, and a tail is never shorter than its reach.
            h.set (params::grainPosition, 6000.0f);
            h.set (params::grainBuffer, 60.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), algorithmTail + 61.0, 0.05);

            h.set (params::grainFeedback, 0.8f);   // 1.2 a pass: it sustains
            expect (std::isinf (h.processor.getTailLengthSeconds()));
            h.set (params::grainFeedback, 0.0f);
            h.set (params::grainFreeze, 1.0f);
            expect (std::isinf (h.processor.getTailLengthSeconds()));

            h.set (params::grainOn, 0.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), algorithmTail, 1.0e-6);
        }

        beginTest ("with the grains off, every order gives the same output");
        {
            std::array<juce::AudioBuffer<float>, 3> outs;
            for (int order = 0; order < 3; ++order)
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::grainAmount, 1.0f);
                h.set (params::grainFeedback, 0.9f);
                h.set (params::grainOrder, static_cast<float> (order));
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                outs[static_cast<std::size_t> (order)] = noise (h, 40, 12).second;
            }
            bool same = true;
            for (std::size_t k = 1; k < 3; ++k)
                for (int c = 0; c < 2; ++c)
                    for (int n = 0; n < outs[0].getNumSamples(); ++n)
                        same = same && juce::exactlyEqual (outs[0].getSample (c, n), outs[k].getSample (c, n));
            expect (same);
        }

        beginTest ("at Amount 1 and Mix 1: Pre feeds the algorithm the cloud, Post granulates the algorithm, Parallel is the cloud alone");
        {
            // A granulator on its own, with the processor's settings, and a
            // processor with the grains off standing in for the algorithm.
            const auto grainsOn = [] (Harness& h, params::GrainOrder order)
            {
                h.set (params::mix, 1.0f);
                h.set (params::grainOn, 1.0f);
                h.set (params::grainAmount, 1.0f);
                h.set (params::grainFeedback, 0.4f);
                h.set (params::grainReverse, 0.3f);
                h.set (params::grainOrder, static_cast<float> (order));
                h.processor.prepareToPlay (test::sampleRate, blockSize);
            };
            const auto algorithmAlone = [] (Harness& h)
            {
                h.set (params::mix, 1.0f);
                h.processor.prepareToPlay (test::sampleRate, blockSize);
            };
            const auto standalone = [] (const Harness& settingsFrom)
            {
                auto g = std::make_unique<liv::dsp::Granulator> (liv::algorithms::granulator);
                g->setFeedback (valueIn (settingsFrom, params::grainFeedback));
                g->setTone (liv::units::Hertz { valueIn (settingsFrom, params::grainTone) });
                g->setDiffusion (valueIn (settingsFrom, params::grainDiffusion));
                g->prepare ({ test::sampleRate, blockSize });
                g->set (settingsFrom.processor.currentGrainSettings());
                return g;
            };
            const auto same = [] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
            {
                bool equal = true;
                for (int c = 0; c < 2; ++c)
                    for (int n = 0; n < a.getNumSamples(); ++n)
                        equal = equal && juce::exactlyEqual (a.getSample (c, n), b.getSample (c, n));
                return equal;
            };
            constexpr int blocks = 60;

            // Parallel: the cloud of the input.
            {
                Harness h;
                grainsOn (h, params::GrainOrder::parallel);
                const auto [in, out] = noise (h, blocks, 3);
                auto g = standalone (h);
                juce::AudioBuffer<float> expected (2, in.getNumSamples());
                for (int n = 0; n < in.getNumSamples(); ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    g->processCloud (in.getSample (0, n), in.getSample (1, n), true, l, r);
                    expected.setSample (0, n, l);
                    expected.setSample (1, n, r);
                }
                expect (same (out, expected), "Parallel");
                expectGreaterThan (out.getRMSLevel (0, 0, out.getNumSamples()), 1.0e-3f);
            }

            // Post: the cloud of what the algorithm alone gives.
            {
                Harness h, algorithm;
                grainsOn (h, params::GrainOrder::post);
                algorithmAlone (algorithm);
                const auto [in, out] = noise (h, blocks, 3);
                const auto wet = noise (algorithm, blocks, 3).second;
                auto g = standalone (h);
                juce::AudioBuffer<float> expected (2, in.getNumSamples());
                for (int n = 0; n < in.getNumSamples(); ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    g->processCloud (wet.getSample (0, n), wet.getSample (1, n), true, l, r);
                    expected.setSample (0, n, l);
                    expected.setSample (1, n, r);
                }
                expect (same (out, expected), "Post");
            }

            // Pre: the algorithm alone, fed what the granulator makes of the input.
            {
                Harness h, algorithm;
                grainsOn (h, params::GrainOrder::pre);
                algorithmAlone (algorithm);
                const auto [in, out] = noise (h, blocks, 3);
                auto g = standalone (h);
                juce::AudioBuffer<float> fed (2, in.getNumSamples());
                for (int n = 0; n < in.getNumSamples(); ++n)
                {
                    float l = 0.0f, r = 0.0f;
                    g->processStereo (in.getSample (0, n), in.getSample (1, n), 1.0f, l, r);
                    fed.setSample (0, n, l);
                    fed.setSample (1, n, r);
                }
                expect (same (out, through (algorithm, fed)), "Pre");
            }
        }

        beginTest ("frozen, Feedback sends the cloud into the algorithm, in every order");
        {
            // By hand: a granulator of its own, and a processor with the
            // grains off as the algorithm. Position 1 s and 300 ms grains read
            // nothing recorded within 700 ms of freezing, so the cloud then
            // doesn't depend on what the fade records.
            constexpr int before = 200, after = 60;   // blocks: 2 s, then 0.6 s frozen
            for (const auto order : { params::GrainOrder::pre, params::GrainOrder::post, params::GrainOrder::parallel })
                for (const auto feedback : { 0.0f, 0.6f })
                {
                    Harness h, algorithm, sent;
                    h.set (params::mix, 1.0f);
                    h.set (params::grainOn, 1.0f);
                    h.set (params::grainAmount, 0.5f);
                    h.set (params::grainFeedback, feedback);
                    h.set (params::grainPosition, 1000.0f);
                    h.set (params::grainPositionSpray, 0.0f);
                    h.set (params::grainReverse, 0.0f);
                    h.set (params::grainOrder, static_cast<float> (order));
                    for (auto* p : { &h, &algorithm, &sent })
                    {
                        p->set (params::mix, 1.0f);
                        p->processor.prepareToPlay (test::sampleRate, blockSize);
                    }

                    // The same input for all, and the algorithm alone's output.
                    const auto [in, wetAlone] = noise (algorithm, before + after, 17);
                    const auto part = [&in] (int from, int count)
                    {
                        juce::AudioBuffer<float> b (2, count * blockSize);
                        for (int c = 0; c < 2; ++c)
                            b.copyFrom (c, 0, in, c, from * blockSize, count * blockSize);
                        return b;
                    };
                    through (h, part (0, before));
                    h.set (params::grainFreeze, 1.0f);
                    const auto out = through (h, part (before, after));

                    liv::dsp::Granulator g { liv::algorithms::granulator };
                    g.setFeedback (feedback);
                    g.setTone (liv::units::Hertz { valueIn (h, params::grainTone) });
                    g.setDiffusion (valueIn (h, params::grainDiffusion));
                    g.prepare ({ test::sampleRate, blockSize });
                    g.set (h.processor.currentGrainSettings());

                    const auto& source = order == params::GrainOrder::post ? wetAlone : in;
                    juce::AudioBuffer<float> cloud (2, in.getNumSamples()), algorithmIn (2, in.getNumSamples());
                    auto lastLeft = 0.0f, lastRight = 0.0f, lastSend = 0.0f;
                    for (int n = 0; n < in.getNumSamples(); ++n)
                    {
                        if (n == before * blockSize)
                            g.setFreeze (true);
                        float l = 0.0f, r = 0.0f;
                        g.processCloud (source.getSample (0, n), source.getSample (1, n), true, l, r);
                        cloud.setSample (0, n, l);
                        cloud.setSample (1, n, r);

                        auto x = in.getSample (0, n), y = in.getSample (1, n);
                        if (order == params::GrainOrder::pre)
                        {
                            x = 0.5f * x + 0.5f * l;
                            y = 0.5f * y + 0.5f * r;
                        }
                        const auto post = order == params::GrainOrder::post;
                        const auto send = post ? lastSend : g.freezeSend();
                        x += send * (post ? lastLeft : l);
                        y += send * (post ? lastRight : r);
                        algorithmIn.setSample (0, n, x);
                        algorithmIn.setSample (1, n, y);
                        lastLeft = l;
                        lastRight = r;
                        lastSend = g.freezeSend();
                    }
                    const auto wet = through (sent, algorithmIn);

                    bool same = true;
                    auto sendMatters = 0.0f;
                    for (int c = 0; c < 2; ++c)
                        for (int n = 0; n < out.getNumSamples(); ++n)
                        {
                            const auto at = before * blockSize + n;
                            const auto w = wet.getSample (c, at);
                            const auto expected = order == params::GrainOrder::pre ? w : 0.5f * w + 0.5f * cloud.getSample (c, at);
                            same = same && juce::exactlyEqual (out.getSample (c, n), expected);
                            if (order != params::GrainOrder::pre)
                                sendMatters = std::max (sendMatters, std::abs (w - wetAlone.getSample (c, at)));
                        }
                    const auto name = "order " + juce::String (static_cast<int> (order)) + ", Feedback " + juce::String (feedback, 1);
                    expect (same, name);
                    if (order != params::GrainOrder::pre)
                        expect (feedback > 0.0f ? sendMatters > 1.0e-3f : juce::exactlyEqual (sendMatters, 0.0f), name + ": the send reaches the algorithm only with Feedback up");
                }
        }

        beginTest ("switching the grains on and changing Order while a tone plays makes no step larger than the signal's own");
        {
            // The largest step within 100 ms of a change, against the
            // largest over 300 ms before it and once it has settled.
            const auto largestSteps = [] (Harness& h, const std::function<void()>& change)
            {
                const auto total = static_cast<int> (2.0 * test::sampleRate);
                const auto at = static_cast<int> (1.0 * test::sampleRate);
                juce::AudioBuffer<float> buffer (2, blockSize);
                juce::MidiBuffer midi;
                auto last = 0.0f, nearChange = 0.0f, away = 0.0f;
                for (int start = 0; start < total; start += blockSize)
                {
                    if (start <= at && at < start + blockSize)
                        change();
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const auto x = static_cast<float> (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (start + i) / test::sampleRate));
                        buffer.setSample (0, i, x);
                        buffer.setSample (1, i, x);
                    }
                    h.processor.processBlock (buffer, midi);
                    for (int i = 0; i < blockSize; ++i)
                    {
                        const auto n = start + i;
                        const auto step = std::abs (buffer.getSample (0, i) - last);
                        last = buffer.getSample (0, i);
                        if (n >= at && n < at + static_cast<int> (0.1 * test::sampleRate))
                            nearChange = std::max (nearChange, step);
                        else if ((n >= at - static_cast<int> (0.3 * test::sampleRate) && n < at)
                                 || n >= at + static_cast<int> (0.6 * test::sampleRate))
                            away = std::max (away, step);
                    }
                }
                return std::pair { nearChange, away };
            };

            const auto setUp = [] (Harness& h, bool on, params::GrainOrder order)
            {
                h.set (params::mix, 1.0f);
                h.set (params::grainOn, on ? 1.0f : 0.0f);
                h.set (params::grainAmount, 0.8f);
                h.set (params::grainPosition, 50.0f);
                h.set (params::grainPositionSpray, 40.0f);
                h.set (params::grainDuration, 60.0f);
                h.set (params::grainDensity, 40.0f);
                h.set (params::grainOrder, static_cast<float> (order));
                h.processor.prepareToPlay (test::sampleRate, blockSize);
            };

            for (const auto order : { params::GrainOrder::pre, params::GrainOrder::post, params::GrainOrder::parallel })
            {
                Harness h;
                setUp (h, false, order);
                const auto [nearChange, away] = largestSteps (h, [&h] { h.set (params::grainOn, 1.0f); });
                expectLessOrEqual (nearChange, 1.5f * away, "switching on, order " + juce::String (static_cast<int> (order)));
            }

            const std::array<std::pair<params::GrainOrder, params::GrainOrder>, 3> changes {{
                { params::GrainOrder::pre, params::GrainOrder::post },
                { params::GrainOrder::post, params::GrainOrder::parallel },
                { params::GrainOrder::parallel, params::GrainOrder::pre },
            }};
            for (const auto& [from, to] : changes)
            {
                Harness h;
                setUp (h, true, from);
                const auto target = to;
                const auto [nearChange, away] = largestSteps (h, [&h, target] { h.set (params::grainOrder, static_cast<float> (target)); });
                expectLessOrEqual (nearChange, 1.5f * away, "order " + juce::String (static_cast<int> (from)) + " to " + juce::String (static_cast<int> (to)));
            }

            // Freeze on, off, and an Order change while frozen, with
            // Feedback at 1, so the send is at its loudest.
            const auto tone = [] (Harness& h, int blocks)
            {
                juce::AudioBuffer<float> in (2, blocks * blockSize);
                for (int n = 0; n < in.getNumSamples(); ++n)
                    for (int c = 0; c < 2; ++c)
                        in.setSample (c, n, static_cast<float> (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * n / test::sampleRate)));
                through (h, in);
            };
            for (const auto& [from, to] : changes)
            {
                const auto name = "order " + juce::String (static_cast<int> (from));
                const auto target = to;
                const auto check = [&, order = from] (bool frozen, const std::function<void (Harness&)>& change, const juce::String& what)
                {
                    Harness h;
                    setUp (h, true, order);
                    h.set (params::grainFeedback, 1.0f);
                    // Whole cycles of 220 Hz, so the tones join up.
                    tone (h, 75);
                    if (frozen)
                    {
                        h.set (params::grainFreeze, 1.0f);
                        tone (h, 75);
                    }
                    const auto [nearChange, away] = largestSteps (h, [&h, &change] { change (h); });
                    logMessage (name + ", " + what + ": largest step " + juce::String (nearChange, 4) + " against " + juce::String (away, 4));
                    expectLessOrEqual (nearChange, 1.5f * away, name + ", " + what);
                };
                check (false, [] (Harness& h) { h.set (params::grainFreeze, 1.0f); }, "freezing");
                check (true, [] (Harness& h) { h.set (params::grainFreeze, 0.0f); }, "thawing");
                check (true, [target] (Harness& h) { h.set (params::grainOrder, static_cast<float> (target)); }, "Order while frozen");
            }
        }

        beginTest ("switching between any two algorithms while noise plays makes no step larger than the two algorithms' own");
        {
            // Renders `blocks` blocks of the same noise; switches to `nextAlgorithm` at block `switchAt`.
            const auto run = [] (int startAlgorithm, int nextAlgorithm, int switchAt, int blocks)
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (startAlgorithm));
                juce::Random rng (5);
                juce::AudioBuffer<float> all (2, blocks * blockSize), buffer (2, blockSize);
                juce::MidiBuffer midi;
                for (int b = 0; b < blocks; ++b)
                {
                    if (b == switchAt)
                        h.set (params::algorithm, static_cast<float> (nextAlgorithm));
                    for (int n = 0; n < blockSize; ++n)
                    {
                        const auto x = 0.5f * (rng.nextFloat() * 2.0f - 1.0f);
                        buffer.setSample (0, n, x);
                        buffer.setSample (1, n, x);
                    }
                    h.processor.processBlock (buffer, midi);
                    for (int c = 0; c < 2; ++c)
                        all.copyFrom (c, b * blockSize, buffer, c, 0, blockSize);
                }
                return all;
            };
            const auto largestStep = [] (const juce::AudioBuffer<float>& b, int from, int to)
            {
                float step = 0.0f;
                for (int c = 0; c < 2; ++c)
                    for (int n = std::max (1, from); n < to; ++n)
                        step = std::max (step, std::abs (b.getSample (c, n) - b.getSample (c, n - 1)));
                return step;
            };

            constexpr int blocks = 200, switchAt = 100;
            const auto from = switchAt * blockSize, to = (switchAt + 10) * blockSize;
            const std::array algorithms { params::Algorithm::plate, params::Algorithm::moorer, params::Algorithm::fdn, params::Algorithm::gerzon, params::Algorithm::tapeEcho,
                                    params::Algorithm::expanse, params::Algorithm::ambient, params::Algorithm::spectral, params::Algorithm::resonator };
            const juce::StringArray names { "Plate", "Moorer", "FDN", "Gerzon", "Tape echo", "Expanse", "Ambient", "Spectral", "Resonator" };

            std::array<float, algorithms.size()> alone {};
            for (std::size_t m = 0; m < algorithms.size(); ++m)
                alone[m] = largestStep (run (static_cast<int> (algorithms[m]), -1, -1, blocks), from, to);

            for (std::size_t a = 0; a < algorithms.size(); ++a)
                for (std::size_t b = 0; b < algorithms.size(); ++b)
                {
                    if (a == b)
                        continue;
                    // An equal-power fade of two sounds without clicks steps by at
                    // most the root of the sum of their squares.
                    const auto own = std::hypot (alone[a], alone[b]);
                    const auto atSwitch = largestStep (run (static_cast<int> (algorithms[a]), static_cast<int> (algorithms[b]), switchAt, blocks), from, to);
                    logMessage (names[static_cast<int> (a)] + " to " + names[static_cast<int> (b)] + ": largest step at the switch "
                                + juce::String (atSwitch, 4) + ", at most " + juce::String (own, 4));
                    expectLessOrEqual (atSwitch, own);
                }
        }

        beginTest ("at Mix 1 and the defaults, the Moorer, FDN, Gerzon, Ambient and Expanse tails are within 6 dB of the plate's");
        {
            const auto tailRms = [] (params::Algorithm algorithm)
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (algorithm));
                const auto out = impulse (h, 200);   // about 2 s
                const auto from = static_cast<int> (0.1 * test::sampleRate);
                const auto rest = out.getNumSamples() - from;
                return 0.5 * (out.getRMSLevel (0, from, rest) + out.getRMSLevel (1, from, rest));
            };
            const auto plate = tailRms (params::Algorithm::plate);
            const auto moorer = tailRms (params::Algorithm::moorer);
            const auto db = 20.0 * std::log10 (moorer / plate);
            logMessage ("Moorer tail against the plate's: " + juce::String (db, 2) + " dB");
            expectLessThan (std::abs (db), 6.0);

            const auto fdn = tailRms (params::Algorithm::fdn);
            const auto fdnDb = 20.0 * std::log10 (fdn / plate);
            logMessage ("FDN tail against the plate's: " + juce::String (fdnDb, 2) + " dB");
            expectLessThan (std::abs (fdnDb), 6.0);

            const auto gerzon = tailRms (params::Algorithm::gerzon);
            const auto gerzonDb = 20.0 * std::log10 (gerzon / plate);
            logMessage ("Gerzon tail against the plate's: " + juce::String (gerzonDb, 2) + " dB");
            expectLessThan (std::abs (gerzonDb), 6.0);

            const auto ambient = tailRms (params::Algorithm::ambient);
            const auto ambientDb = 20.0 * std::log10 (ambient / plate);
            logMessage ("Ambient tail against the plate's: " + juce::String (ambientDb, 2) + " dB");
            expectLessThan (std::abs (ambientDb), 6.0);

            const auto expanseDb = 20.0 * std::log10 (tailRms (params::Algorithm::expanse) / plate);
            logMessage ("Expanse tail against the plate's: " + juce::String (expanseDb, 2) + " dB");
            expectLessThan (std::abs (expanseDb), 6.0);

            // And under a steady sound, which a long tail piles up.
            const auto steady = [] (params::Algorithm algorithm)
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (algorithm));
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                const auto wet = noise (h, 1000, 11).second;   // about 10 s
                const auto half = wet.getNumSamples() / 2;
                return 0.5 * (wet.getRMSLevel (0, half, half) + wet.getRMSLevel (1, half, half));
            };
            const auto steadyDb = 20.0 * std::log10 (steady (params::Algorithm::ambient) / steady (params::Algorithm::plate));
            logMessage ("Ambient under steady noise against the plate: " + juce::String (steadyDb, 2) + " dB");
            expectLessThan (std::abs (steadyDb), 6.0);
            const auto expanseSteadyDb = 20.0 * std::log10 (steady (params::Algorithm::expanse) / steady (params::Algorithm::plate));
            logMessage ("Expanse under steady noise against the plate: " + juce::String (expanseSteadyDb, 2) + " dB");
            expectLessThan (std::abs (expanseSteadyDb), 6.0);
        }

        beginTest ("a spare place in the Algorithm list sounds like the plate");
        {
            const auto render = [] (int place)
            {
                Harness h;
                h.set (params::algorithm, static_cast<float> (place));
                h.set (params::mix, 1.0f);
                return noise (h, 40, 9).second;
            };
            const auto plate = render (0);
            for (const auto place : { params::algorithmCount, params::algorithmPlaces - 1 })
            {
                const auto spare = render (place);
                auto same = true;
                for (int c = 0; c < 2; ++c)
                    for (int n = 0; n < plate.getNumSamples(); ++n)
                        same = same && juce::exactlyEqual (plate.getSample (c, n), spare.getSample (c, n));
                expect (same, "place " + juce::String (place));
            }
        }

        beginTest ("the tail length is the active algorithm's");
        {
            Harness h;
            h.set (params::decayTime, 30.0f);
            const auto plate = h.processor.getTailLengthSeconds();
            h.set (params::algorithm, static_cast<float> (params::Algorithm::moorer));
            const auto moorer = h.processor.getTailLengthSeconds();
            expectWithinAbsoluteError (plate, 30.0, 0.01, "30 s needs a gain of about 0.96: under the clamp");
            expectWithinAbsoluteError (moorer, 30.0 + 0.0797, 1.0e-3, "the Moorer's tail starts after the early reflections");
            h.set (params::algorithm, static_cast<float> (params::Algorithm::fdn));
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 30.0 + 0.0797, 1.0e-3, "so does the FDN's");

            // Gerzon's late tail: Decay, or the top of its measured table; at
            // Balance 0 and a short Decay, the outer loop's floor.
            h.set (params::algorithm, static_cast<float> (params::Algorithm::gerzon));
            h.set (params::decayTime, 5.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 5.0, 1.0e-3, "Gerzon's late tail is Decay");
            h.set (params::decayTime, 0.5f);
            h.set (params::balance, 0.0f);
            expectGreaterThan (h.processor.getTailLengthSeconds(), 3.5, "below the floor, the floor");

            // The tape echo's: head 1's repeats falling 60 dB at 0.45 a
            // pass, plus the springs' 2 s and the predelay; infinite once
            // the loop sustains itself (docs/tape-echo.md, "Tail length").
            h.set (params::algorithm, static_cast<float> (params::Algorithm::tapeEcho));
            h.set (params::predelay, 100.0f);
            const auto tau = liv::dsp::headDistance (liv::algorithms::tapeEcho, 0) / liv::dsp::targetSpeed (liv::algorithms::tapeEcho, 0.5);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), tau * 3.0 / -std::log10 (0.45) + 2.0 + 0.1, 1.0e-3,
                                       "the tape echo's repeats and springs");
            h.set (params::intensity, 1.0f);
            expect (std::isinf (h.processor.getTailLengthSeconds()), "infinite when the loop sustains itself");

            // Spectral: a frame late, and longer the less is refreshed.
            h.set (params::algorithm, static_cast<float> (params::Algorithm::spectral));
            h.set (params::decayTime, 3.0f);
            h.set (params::spectralRefresh, 0.5f);
            const auto frame = static_cast<double> (liv::dsp::spectralFrame (liv::algorithms::spectralCloud, test::sampleRate)) / test::sampleRate;
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 6.0 + 0.1 + frame, 1.0e-2);
            h.set (params::spectralRefresh, 0.0f);
            expect (std::isinf (h.processor.getTailLengthSeconds()), "held, it never ends");
            h.set (params::algorithm, static_cast<float> (params::Algorithm::resonator));
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 3.1, 1.0e-3);

            // Ambient: the swell, then its own Decay; held, for ever.
            h.set (params::algorithm, static_cast<float> (params::Algorithm::ambient));
            h.set (params::ambientBloom, 2.0f);
            h.set (params::ambientDecay, 20.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 22.1, 1.0e-2);
            h.set (params::ambientHold, 1.0f);
            expect (std::isinf (h.processor.getTailLengthSeconds()), "held, it never ends");
            h.set (params::algorithm, static_cast<float> (params::Algorithm::expanse));
            h.set (params::expanseDecay, 90.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 90.1, 1.0e-2);
            h.set (params::expanseDelay, 0.8f);
            h.set (params::expanseStyle, static_cast<float> (params::ExpanseStyle::swell));
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 92.1, 1.0e-2);
            h.set (params::expanseStyle, static_cast<float> (params::ExpanseStyle::twins));
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 90.4, 1.0e-2);
            h.set (params::expanseStyle, 12.0f);   // a spare: Wide
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 90.1, 1.0e-2);
            h.set (params::algorithm, static_cast<float> (params::Algorithm::resonator));

            // The taps: as far back as the last one.
            h.set (params::grainOn, 1.0f);
            h.set (params::grainEngine, static_cast<float> (params::GrainEngine::taps));
            h.set (params::tapSync, static_cast<float> (params::TapSync::free));
            h.set (params::tapTime, 500.0f);
            h.set (params::tapCount, 4.0f);
            h.set (params::grainFeedback, 0.0f);
            expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 3.1 + 2.0, 1.0e-2);
        }

        beginTest ("two renders of each new algorithm and engine are the same, and sound");
        for (const auto& [algorithm, engine, timing] : { std::tuple { params::Algorithm::spectral, -1, params::Timing::random },
                                                    { params::Algorithm::resonator, -1, params::Timing::random },
                                                    { params::Algorithm::ambient, -1, params::Timing::random },
                                                    { params::Algorithm::expanse, -1, params::Timing::random },
                                                    { params::Algorithm::plate, 0, params::Timing::eighth },
                                                    { params::Algorithm::plate, 1, params::Timing::random } })
        {
            const auto render = [&]
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (algorithm));
                h.set (params::grainOn, engine >= 0 ? 1.0f : 0.0f);
                h.set (params::grainAmount, 1.0f);
                h.set (params::grainEngine, static_cast<float> (std::max (engine, 0)));
                h.set (params::grainTiming, static_cast<float> (timing));
                h.set (params::spectralWarp, 0.3f);
                h.set (params::spectralRefresh, 0.7f);
                h.set (params::grainPitch, 5.0f);
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                return noise (h, 200, 11).second;
            };
            const auto first = render(), second = render();
            auto same = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < first.getNumSamples(); ++n)
                    same = same && std::equal_to<float>() (first.getSample (c, n), second.getSample (c, n));
            expect (same);
            expectGreaterThan (first.getRMSLevel (0, first.getNumSamples() / 2, first.getNumSamples() / 2), 0.01f);
        }

        beginTest ("the wet Spectral sound is a frame late, and the dry isn't");
        {
            Harness h;
            h.set (params::algorithm, static_cast<float> (params::Algorithm::spectral));
            h.set (params::mix, 0.5f);
            h.set (params::spectralPhase, 0.0f);
            h.processor.prepareToPlay (test::sampleRate, blockSize);
            const auto out = impulse (h, 60);
            const auto frame = static_cast<int> (liv::dsp::spectralFrame (liv::algorithms::spectralCloud, test::sampleRate));
            expectGreaterThan (out.getSample (0, 0), 0.3f);
            expectLessThan (out.getMagnitude (0, 1, blockSize), 1.0e-6f);
            auto loudest = 1;
            for (int n = 1; n < out.getNumSamples(); ++n)
                if (std::abs (out.getSample (0, n)) > std::abs (out.getSample (0, loudest)))
                    loudest = n;
            expectEquals (loudest, frame);
        }

        beginTest ("the host's tempo and position reach the taps and the grains");
        {
            // A quarter at 90 is two thirds of a second: one tap there, and grains each time.
            for (const auto engine : { params::GrainEngine::taps, params::GrainEngine::cloud })
            {
                Host host;
                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::mix, 1.0f);
                h.set (params::grainOn, 1.0f);
                h.set (params::grainAmount, 1.0f);
                h.set (params::grainOrder, static_cast<float> (params::GrainOrder::parallel));
                h.set (params::grainEngine, static_cast<float> (engine));
                h.set (params::grainFeedback, 0.0f);
                h.set (params::grainDiffusion, 0.0f);
                h.set (params::grainPanSpray, 0.0f);
                h.set (params::tapSync, static_cast<float> (params::TapSync::quarter));
                h.set (params::tapCount, 1.0f);
                h.set (params::grainTiming, static_cast<float> (params::Timing::quarter));
                h.set (params::grainShape, 0.0f);
                h.set (params::grainDuration, 100.0f);
                h.set (params::grainReverse, 0.0f);
                h.set (params::grainPosition, 0.0f);
                h.set (params::grainPositionSpray, 0.0f);
                h.processor.prepareToPlay (test::sampleRate, blockSize);

                const auto beat = juce::roundToInt (test::sampleRate * 60.0 / 90.0);
                juce::AudioBuffer<float> buffer (2, blockSize);
                juce::MidiBuffer midi;
                std::vector<float> out;
                for (int b = 0; b * blockSize < 3 * beat; ++b)
                {
                    host.quarters = b * blockSize * 1.5 / test::sampleRate;
                    for (int n = 0; n < blockSize; ++n)
                    {
                        // Taps: an impulse. Cloud: a tone, cut into a grain a beat.
                        const auto t = b * blockSize + n;
                        const auto x = engine == params::GrainEngine::taps ? (t == 0 ? 1.0f : 0.0f) : 0.5f * static_cast<float> (std::sin (0.06 * t));
                        buffer.setSample (0, n, x);
                        buffer.setSample (1, n, x);
                    }
                    h.processor.processBlock (buffer, midi);
                    out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
                }
                const auto peak = [&out] (int from, int to)
                {
                    auto p = 0.0f;
                    for (auto i = from; i < to; ++i)
                        p = std::max (p, std::abs (out[static_cast<std::size_t> (i)]));
                    return p;
                };
                if (engine == params::GrainEngine::taps)
                {
                    expectGreaterThan (std::abs (out[static_cast<std::size_t> (beat)]), 0.5f);
                    expectLessThan (peak (1, beat - 10), 1.0e-3f);
                }
                else
                {
                    for (const auto start : { beat, 2 * beat })
                    {
                        expectGreaterThan (peak (start + 100, start + 4000), 0.2f);
                        expectLessThan (peak (start - 4000, start - 4), 0.02f);
                    }
                }
                h.processor.setPlayHead (nullptr);
            }
        }

        beginTest ("a note length sets Buffer, Duration and Position's grid, at the host's tempo and bar");
        {
            Host host;
            Harness h;
            h.processor.setPlayHead (&host);
            const auto at = [&] (double tempo, int numerator, int denominator)
            {
                host.tempo = tempo, host.numerator = numerator, host.denominator = denominator;
                h.process();
                return h.processor.currentGrainSettings();
            };
            const auto pick = [&h] (const char* id, liv::dsp::Sync note) { h.set (id, static_cast<float> (note)); };
            using liv::dsp::Sync;

            h.set (params::grainPosition, 3000.0f);   // half of the buffer
            pick (params::grainDurationSync, Sync::eighth);
            expectWithinAbsoluteError (at (90.0, 4, 4).duration.value, 1.0 / 3.0, 1.0e-9);
            expectWithinAbsoluteError (h.processor.currentGrainSettings().position.value, 3.0, 1.0e-4);
            pick (params::grainBufferSync, Sync::eightBars);
            expectWithinAbsoluteError (at (120.0, 7, 8).position.value, 7.0, 1.0e-4);       // 8 x 1.75 s, halved
            expectWithinAbsoluteError (at (60.0, 4, 4).position.value, 16.0, 1.0e-4);       // 32 s
            expectWithinAbsoluteError (at (30.0, 4, 4).position.value, 16.0, 1.0e-4);       // 64 s is too long: 32
            pick (params::grainPositionSync, Sync::oneBar);
            expectWithinAbsoluteError (at (120.0, 7, 8).position.value, 7.0, 1.0e-9);       // 4 bars of 1.75 s
            h.set (params::grainPosition, 3300.0f);
            expectWithinAbsoluteError (at (120.0, 7, 8).position.value, 7.0, 1.0e-9);       // 7.7 s: still nearest
            h.set (params::grainPosition, 6000.0f);
            expectWithinAbsoluteError (at (120.0, 7, 8).position.value, 14.0, 1.0e-9);
            h.set (params::grainPositionSync, 25.0f);                                       // a spare place is Free
            h.set (params::grainPosition, 3300.0f);
            expectWithinAbsoluteError (at (120.0, 7, 8).position.value, 7.7, 1.0e-3);
            h.processor.setPlayHead (nullptr);
        }

        beginTest ("grains on every 1/8, a beat back and an 1/8 long, play what was played a beat ago, sample for sample");
        {
            Host host;
            Harness h;
            h.processor.setPlayHead (&host);
            host.tempo = 90.0;   // a beat is 32000 samples
            h.set (params::mix, 1.0f);
            h.set (params::grainOn, 1.0f);
            h.set (params::grainAmount, 1.0f);
            h.set (params::grainOrder, static_cast<float> (params::GrainOrder::parallel));
            h.set (params::grainFeedback, 0.0f);
            h.set (params::grainDiffusion, 0.0f);
            h.set (params::grainPanSpray, 0.0f);
            h.set (params::grainShape, 0.0f);
            h.set (params::grainReverse, 0.0f);
            h.set (params::grainPositionSpray, 0.0f);
            h.set (params::grainPosition, 750.0f);
            h.set (params::grainTiming, static_cast<float> (params::Timing::eighth));
            h.set (params::grainDurationSync, static_cast<float> (liv::dsp::Sync::eighth));
            h.set (params::grainPositionSync, static_cast<float> (liv::dsp::Sync::quarter));
            h.processor.prepareToPlay (test::sampleRate, blockSize);

            // Clicks at odd places in the first beat.
            const std::array<int, 3> clicks { 3000, 9111, 23456 };
            std::vector<float> out;
            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;
            for (int b = 0; b < 130; ++b)
            {
                host.quarters = b * blockSize / 32000.0;
                buffer.clear();
                for (const auto click : clicks)
                    if (click / blockSize == b)
                        for (int c = 0; c < 2; ++c)
                            buffer.setSample (c, click % blockSize, 1.0f);
                h.processor.processBlock (buffer, midi);
                out.insert (out.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + blockSize);
            }
            for (const auto click : clicks)
            {
                const auto heard = std::abs (out[static_cast<std::size_t> (click + 32000)]);
                expectGreaterThan (heard, 0.3f);
                expectLessThan (std::abs (out[static_cast<std::size_t> (click + 31998)]) + std::abs (out[static_cast<std::size_t> (click + 32002)]), 0.1f * heard);
            }
            h.processor.setPlayHead (nullptr);
        }

        beginTest ("a click's echo comes back on the note, for Predelay, Expanse and each choice of tape heads");
        {
            using liv::dsp::Sync;
            const auto pick = [] (Harness& h, const char* id, Sync note) { h.set (id, static_cast<float> (note)); };
            const auto loudest = [] (const juce::AudioBuffer<float>& out, int from, int to)
            {
                auto at = from;
                for (int n = from; n < to; ++n)
                    if (std::abs (out.getSample (0, n)) > std::abs (out.getSample (0, at)))
                        at = n;
                return at;
            };
            Host host;
            host.tempo = 90.0;   // a beat is 32000 samples

            {   // Moorer's first reflection comes at Predelay: 1/8 is 16000 samples
                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (params::Algorithm::moorer));
                pick (h, params::predelaySync, Sync::eighth);
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                const auto out = impulse (h, 40);
                expectLessThan (out.getMagnitude (0, 0, 15999), 1.0e-6f);
                expectWithinAbsoluteError (loudest (out, 0, out.getNumSamples()), 16000, 1);
                expectWithinAbsoluteError (h.processor.getTailLengthSeconds() - static_cast<double> (h.processor.getState().getRawParameterValue (params::decayTime)->load())
                                               - liv::algorithms::moorerHall.early.back().time.value, 1.0 / 3.0, 1.0e-3);
                h.processor.setPlayHead (nullptr);
            }
            {   // Expanse as a plain echo
                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (params::Algorithm::expanse));
                h.set (params::expanseWarp, 0.0f);
                h.set (params::expanseDensity, 0.0f);
                h.set (params::expanseDepth, 0.0f);
                h.set (params::expanseTone, 20000.0f);   // its filter would round the click, and delay its top by 8 samples
                h.set (params::expanseLowCut, 20.0f);
                pick (h, params::expanseDelaySync, Sync::quarterDotted);
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                const auto out = impulse (h, 110);
                expectWithinAbsoluteError (loudest (out, 1000, out.getNumSamples()), 48000, 3);   // its lines are read at least 3 samples back
                h.processor.setPlayHead (nullptr);
            }
            {   // The swell of Ambient, by its settings alone: a note, not the knob
                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::algorithm, static_cast<float> (params::Algorithm::ambient));
                h.set (params::ambientDecay, 10.0f);
                pick (h, params::ambientBloomSync, Sync::oneBar);
                h.process();
                expectWithinAbsoluteError (h.processor.getTailLengthSeconds(), 10.0 + 4.0 * 60.0 / 90.0, 1.0e-3);
                h.processor.setPlayHead (nullptr);
            }
            const auto& tape = liv::algorithms::tapeEcho;
            for (int heads = 0; heads < 7; ++heads)
            {
                const auto last = liv::dsp::lastHead (heads);
                const auto limits = liv::dsp::headLimits (tape, last);
                const auto note = liv::dsp::fitted ({ 60.0 / 90.0 }, limits);
                expectWithinAbsoluteError (liv::dsp::headDistance (tape, last) / liv::dsp::targetSpeed (tape, liv::dsp::repeatRateFor (tape, last, note)), note.value, 1.0e-12);

                Harness h;
                h.processor.setPlayHead (&host);
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (params::Algorithm::tapeEcho));
                h.set (params::springLevel, 0.0f);
                h.set (params::intensity, 0.0f);
                h.set (params::wowFlutter, 0.0f);
                h.set (params::tapeHeads, static_cast<float> (heads));
                pick (h, params::tapeSync, Sync::quarter);
                h.processor.prepareToPlay (test::sampleRate, blockSize);
                const auto out = impulse (h, 60);
                const auto wanted = juce::roundToInt (note.value * test::sampleRate);
                expectWithinAbsoluteError (loudest (out, wanted - 1500, wanted + 1500), wanted, 48);   // the loss filter rounds the click
                expectLessThan (out.getMagnitude (0, wanted + 1500, 5000), 0.1f * out.getMagnitude (0, wanted - 100, 200));
                h.processor.setPlayHead (nullptr);
            }
        }

        beginTest ("the tape echo sounds, and Repeat rate sets its delay");
        {
            // An impulse at Mix 1, Spring 0: the first echo arrives at head
            // 1's delay for the Repeat rate set.
            for (const auto rate : { 0.0f, 0.5f, 1.0f })
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (params::Algorithm::tapeEcho));
                h.set (params::springLevel, 0.0f);
                h.set (params::wowFlutter, 0.0f);
                h.set (params::repeatRate, rate);
                const auto out = impulse (h, 60);
                // After the dry impulse; before head 2's first echo.
                auto peakAt = static_cast<int> (0.03 * test::sampleRate);
                for (int n = peakAt + 1; n < static_cast<int> (0.3 * test::sampleRate); ++n)
                    if (std::abs (out.getSample (0, n)) > std::abs (out.getSample (0, peakAt)))
                        peakAt = n;
                const auto wanted = liv::dsp::headDistance (liv::algorithms::tapeEcho, 0) / liv::dsp::targetSpeed (liv::algorithms::tapeEcho, rate);
                expectWithinAbsoluteError (peakAt / test::sampleRate, wanted, 0.002);
            }
        }

        beginTest ("the Gerzon algorithm takes the stereo input; the plate takes the mono sum");
        {
            const auto rightEnergy = [] (params::Algorithm algorithm, float left, float right)
            {
                Harness h;
                h.set (params::mix, 1.0f);
                h.set (params::algorithm, static_cast<float> (algorithm));
                h.set (params::spread, 0.0f);
                h.set (params::width, 1.0f);
                impulse (h, 60, 0.0f, 0.0f);   // past the fade-in, the Mix ramp and Spread's smoothing
                return impulse (h, 50, left, right);
            };
            const auto gerzonLeft = rightEnergy (params::Algorithm::gerzon, 1.0f, 0.0f);
            const auto early = static_cast<int> (0.05 * test::sampleRate);
            expectGreaterThan (gerzonLeft.getRMSLevel (0, 0, early), 100.0f * gerzonLeft.getRMSLevel (1, 0, early),
                               "at Spread 0 a left input stays left at first");
            expectGreaterThan (gerzonLeft.getRMSLevel (1, early, gerzonLeft.getNumSamples() - early), 0.0f, "then reaches the right");

            const auto plateLeft = rightEnergy (params::Algorithm::plate, 1.0f, 0.0f);
            const auto plateBoth = rightEnergy (params::Algorithm::plate, 0.5f, 0.5f);
            bool same = true;
            for (int c = 0; c < 2; ++c)
                for (int n = 0; n < plateLeft.getNumSamples(); ++n)
                    same = same && std::abs (plateLeft.getSample (c, n) - plateBoth.getSample (c, n)) < 1.0e-9f;
            expect (same, "the plate hears the mono sum");
        }

        beginTest ("the meter reports the output peak, then clears");
        {
            Harness h;
            h.set (params::mix, 0.0f);
            h.render (0.5f, -0.25f);
            auto& meter = h.processor.getOutputMeter();
            expectWithinAbsoluteError (meter.take (0), 0.5f, 1.0e-3f);
            expectWithinAbsoluteError (meter.take (1), 0.25f, 1.0e-3f);
            expectEquals (meter.take (0), 0.0f);
        }
    }
};

static EffectTests effectTests;
#endif

class CommonTests : public juce::UnitTest
{
public:
    CommonTests() : UnitTest ("Render: every kind", "render") {}

    void runTest() override
    {
        beginTest ("the host's bypass is the bypass parameter");
        {
            Harness h;
            expect (h.processor.getBypassParameter() == h.processor.getState().getParameter (params::bypass));
        }

        beginTest ("the state saves and restores every parameter");
        {
            Harness a;
            a.set (params::decayTime, 8.0f);
            a.set (params::damping, 5000.0f);
            a.set (params::bypass, 1.0f);
            a.set (params::grainShape, 0.8f);
            a.set (params::grainPitch, -5.0f);
            a.set (params::algorithm, static_cast<float> (params::Algorithm::moorer));
            a.set (params::early, 0.25f);
            a.set (params::width, 0.6f);
            a.set (params::spread, 0.2f);
            a.set (params::balance, 0.7f);
            a.set (params::tapeHeads, static_cast<float> (params::Heads::twoThree));
            a.set (params::repeatRate, 0.8f);
            a.set (params::intensity, 0.6f);
            a.set (params::echoLevel, 0.9f);
            a.set (params::springLevel, 0.1f);
            a.set (params::bass, -4.0f);
            a.set (params::treble, 6.0f);
            a.set (params::inputDrive, 12.0f);
            a.set (params::wowFlutter, 0.7f);
            a.set (params::tapeDrive, -3.0f);
            a.set (params::grainOn, 1.0f);
            a.set (params::grainOrder, static_cast<float> (params::GrainOrder::parallel));
            a.set (params::grainFeedback, 0.65f);
            a.set (params::grainReverse, 0.4f);
            a.set (params::grainFreeze, 1.0f);
            a.set (params::grainTone, 2500.0f);
            a.set (params::grainDiffusion, 0.8f);
            const std::vector<std::pair<const char*, float>> newer {
                { params::grainEngine, 1.0f },
                { params::tapTime, 700.0f },
                { params::tapSync, 2.0f },
                { params::tapCount, 6.0f },
                { params::tapFilter, -0.4f },
                { params::grainTiming, 7.0f },
                { params::grainBuffer, 42.0f },
                { params::spectralWarp, 0.3f },
                { params::spectralShift, -7.0f },
                { params::spectralPhase, 0.9f },
                { params::spectralRefresh, 0.2f },
                { params::resonatorPitch, 61.25f },
                { params::resonatorStructure, 0.6f },
                { params::resonatorBrightness, 0.8f },
                { params::resonatorPosition, 0.1f },
                { params::ambientDecay, 33.0f },
                { params::ambientBloom, 2.5f },
                { params::ambientShimmer, 0.7f },
                { params::ambientInterval, 2.0f },
                { params::ambientTone, 2500.0f },
                { params::ambientLowCut, 250.0f },
                { params::ambientRate, 1.5f },
                { params::ambientDepth, 0.9f },
                { params::expanseRate, 0.05f },
                { params::expanseDepth, 0.7f },
                { params::lfo1Rate, 0.4f },
                { params::lfo1Shape, 1.0f },
                { params::lfo1Amount, -0.6f },
                { params::lfo1Target, 4.0f },
                { params::lfo2Target, 9.0f },
                { params::ambientHold, 1.0f },
            };
            for (const auto& [id, value] : newer)
                a.set (id, value);
            juce::MemoryBlock saved;
            a.processor.getStateInformation (saved);

            Harness b;
            b.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
            auto& state = b.processor.getState();
            expectWithinAbsoluteError (state.getRawParameterValue (params::decayTime)->load(), 8.0f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::damping)->load(), 5000.0f, 1.0f);
            expectEquals (state.getRawParameterValue (params::bypass)->load(), 1.0f);
            expectEquals (state.getRawParameterValue (params::grainShape)->load(), 0.8f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainPitch)->load(), -5.0f, 1.0e-3f);
            expectEquals (state.getRawParameterValue (params::algorithm)->load(), static_cast<float> (params::Algorithm::moorer));
            expectWithinAbsoluteError (state.getRawParameterValue (params::early)->load(), 0.25f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::width)->load(), 0.6f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::spread)->load(), 0.2f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::balance)->load(), 0.7f, 1.0e-3f);
            expectEquals (state.getRawParameterValue (params::tapeHeads)->load(), static_cast<float> (params::Heads::twoThree));
            expectWithinAbsoluteError (state.getRawParameterValue (params::repeatRate)->load(), 0.8f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::intensity)->load(), 0.6f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::echoLevel)->load(), 0.9f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::springLevel)->load(), 0.1f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::bass)->load(), -4.0f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::treble)->load(), 6.0f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::inputDrive)->load(), 12.0f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::wowFlutter)->load(), 0.7f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::tapeDrive)->load(), -3.0f, 1.0e-3f);
            expectEquals (state.getRawParameterValue (params::grainOn)->load(), 1.0f);
            expectEquals (state.getRawParameterValue (params::grainOrder)->load(), static_cast<float> (params::GrainOrder::parallel));
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainFeedback)->load(), 0.65f, 1.0e-3f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainReverse)->load(), 0.4f, 1.0e-3f);
            expectEquals (state.getRawParameterValue (params::grainFreeze)->load(), 1.0f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainTone)->load(), 2500.0f, 1.0f);
            expectWithinAbsoluteError (state.getRawParameterValue (params::grainDiffusion)->load(), 0.8f, 1.0e-3f);
            for (const auto& [id, value] : newer)
                expectWithinAbsoluteError (state.getRawParameterValue (id)->load(), value, 2.0e-3f * std::max (1.0f, std::abs (value)), id);
        }

        beginTest ("a project from 0.1.0, which has no Buffer, opens with it at 6 s, even over an instance that had another");
        {
            Harness old;
            old.set (params::grainPosition, 3000.0f);
            auto tree = old.processor.getState().copyState();
            tree.removeChild (tree.getChildWithProperty ("id", params::grainBuffer), nullptr);
            juce::MemoryBlock saved;
            juce::AudioProcessor::copyXmlToBinary (*tree.createXml(), saved);

            Harness h;
            h.set (params::grainBuffer, 42.0f);
            h.processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
            expectEquals (h.processor.getState().getRawParameterValue (params::grainBuffer)->load(), 6.0f);
            expectWithinAbsoluteError (h.processor.currentGrainSettings().position.value, 3.0, 1.0e-3);
        }
    }
};

static CommonTests commonTests;
