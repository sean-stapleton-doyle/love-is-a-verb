#include "Harness.h"
#include "../Source/audition/Audition.h"
#include "../Source/editor/AuditionBindings.h"
#include "../Source/audition/Player.h"
#include "../Source/audition/Signals.h"
#include "Signals.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <memory>
#include <thread>

// Tests for the Standalone app's test player (docs/audition.md, "Tests"):
// category "audition".

using namespace liv::audition;

namespace
{
    float peakOf (const std::vector<float>& x)
    {
        float peak = 0.0f;
        for (const auto v : x)
            peak = std::max (peak, std::abs (v));
        return peak;
    }

    bool allFinite (const std::vector<float>& x)
    {
        return std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v); });
    }
}

class SignalTests : public juce::UnitTest
{
public:
    SignalTests() : UnitTest ("Signals", "audition") {}

    void runTest() override
    {
        for (const auto rate : { 44100.0, 96000.0 })
        {
            for (const auto signal : allSignals)
            {
                const auto name = juce::String (std::string { nameOf (signal) }) + " at " + juce::String (rate) + " Hz";
                const auto s = makeSignal (signal, rate);

                beginTest (name + ": length, rate and channels");
                const auto expected = signal == Signal::click ? std::size_t { 1 }
                                                              : static_cast<std::size_t> (std::lround (lengthOf (signal) * rate));
                expectEquals (static_cast<int> (s.length()), static_cast<int> (expected));
                expectEquals (static_cast<int> (s.right.size()), static_cast<int> (expected));
                expectEquals (s.sampleRate, rate);
                expect (s.name == nameOf (signal));

                beginTest (name + ": peaks at -6 dBFS, finite");
                expectWithinAbsoluteError (peakOf (s.left), signalPeak, 1.0e-6f);
                expectWithinAbsoluteError (20.0f * std::log10 (peakOf (s.left)), -6.0f, 0.01f);
                expect (allFinite (s.left));
                expect (s.left == s.right, "both channels hold the same samples");

                if (signal != Signal::click)
                {
                    beginTest (name + ": starts and ends at zero");
                    expectEquals (s.left.front(), 0.0f);
                    expectEquals (s.left.back(), 0.0f);
                }

                beginTest (name + ": the same on every call");
                expect (makeSignal (signal, rate).left == s.left);
            }
        }

        beginTest ("The signals differ from one another");
        {
            const auto noise = makeSignal (Signal::noiseBurst, 48000.0);
            const auto drums = makeSignal (Signal::drums, 48000.0);
            const auto pluck = makeSignal (Signal::pluck, 48000.0);
            expect (drums.left != pluck.left);
            expect (noise.length() < drums.length());
        }

        beginTest ("The electric piano holds its five notes for 3 s, without DC, and lets go");
        for (const auto rate : { 44100.0, 48000.0, 96000.0 })
        {
            const auto x = makeSignal (Signal::electricPiano, rate).left;
            for (const auto note : { 130.81, 196.0, 246.94, 293.66, 329.63 })
                expectGreaterThan (liv::testing::toneAt (x, note, 2.0, 3.0, rate), 0.01, juce::String (note) + " Hz");
            expectLessThan (liv::testing::toneAt (x, 277.18, 2.0, 3.0, rate), 0.001, "and no C sharp");

            const auto early = liv::testing::level (x, 0.1, 0.6, rate), late = liv::testing::level (x, 2.8, 3.3, rate);
            expectGreaterThan (late, 0.1 * early, "it sustains");
            expectLessThan (liv::testing::level (x, 3.95, 4.0, rate), 0.05 * late);
            auto sum = 0.0;
            for (const auto v : x)
                sum += static_cast<double> (v);
            expectLessThan (std::abs (sum / static_cast<double> (x.size())), 1.0e-3);
        }

        beginTest ("The pluck carries energy through to its last beat");
        {
            const auto pluck = makeSignal (Signal::pluck, 48000.0);
            const auto lastBeat = std::vector<float> (pluck.left.begin() + 3 * 28800, pluck.left.end() - 2000);
            expect (peakOf (lastBeat) > 0.1f * signalPeak, "the fourth note sounds");
        }
    }
};

class PlayerTests : public juce::UnitTest
{
public:
    PlayerTests() : UnitTest ("Player", "audition") {}

    // A source of `length` samples: left is 1, 2, 3 ... and right is its negative.
    static Source ramp (std::size_t length, double rate)
    {
        Source s;
        s.name = "ramp";
        s.sampleRate = rate;
        for (std::size_t i = 0; i < length; ++i)
        {
            s.left.push_back (static_cast<float> (i + 1));
            s.right.push_back (-static_cast<float> (i + 1));
        }
        return s;
    }

    // Runs the player for `total` samples in blocks, collecting its output.
    // A block where it returns false (stopped) collects NaN, to tell
    // "untouched" from silence.
    static std::pair<std::vector<float>, std::vector<float>> run (Player& player, int total, int block = 64)
    {
        std::vector<float> left, right;
        std::vector<float> l ((size_t) block), r ((size_t) block);

        for (int done = 0; done < total; done += block)
        {
            const auto n = std::min (block, total - done);
            std::fill (l.begin(), l.end(), 7.0f);
            std::fill (r.begin(), r.end(), 7.0f);
            const auto active = player.process (l.data(), r.data(), n);
            for (int i = 0; i < n; ++i)
            {
                left.push_back (active ? l[(size_t) i] : std::nanf (""));
                right.push_back (active ? r[(size_t) i] : std::nanf (""));
            }
        }
        return { left, right };
    }

    void runTest() override
    {
        beginTest ("Plays the source, then the gap's silence, then repeats");
        {
            const auto source = ramp (100, 1000.0);
            Player player;
            player.prepare (1000.0);
            player.setSource (&source);
            player.setGap (0.05);
            player.play();

            const auto [left, right] = run (player, 400);
            for (int i = 0; i < 400; ++i)
            {
                const auto cycle = i % 150;
                const auto expected = cycle < 100 ? static_cast<float> (cycle + 1) : 0.0f;
                if (! juce::exactlyEqual (left[(size_t) i], expected) || ! juce::exactlyEqual (right[(size_t) i], -expected))
                {
                    expect (false, "sample " + juce::String (i) + " is " + juce::String (left[(size_t) i]) + ", expected " + juce::String (expected));
                    break;
                }
            }
            expect (player.isPlaying());
        }

        beginTest ("With no gap, repeats straight away");
        {
            const auto source = ramp (10, 1000.0);
            Player player;
            player.prepare (1000.0);
            player.setSource (&source);
            player.setGap (0.0);
            player.play();
            const auto [left, right] = run (player, 25, 8);
            expectEquals (left[9], 10.0f);
            expectEquals (left[10], 1.0f);
            expectEquals (left[24], 5.0f);
        }

        beginTest ("With Repeat off, stops at the end and lets the input through");
        {
            const auto source = ramp (100, 1000.0);
            Player player;
            player.prepare (1000.0);
            player.setSource (&source);
            player.setRepeat (false);
            player.play();

            const auto [left, right] = run (player, 192);
            expectEquals (left[99], 100.0f);
            expectEquals (left[100], 0.0f, "the rest of the last block is silence");
            expect (std::isnan (left[128]), "the next block is left alone");
            expect (! player.isPlaying());
        }

        beginTest ("Stop reaches silence within 5 ms, falling all the way");
        {
            Source source;
            source.sampleRate = 48000.0;
            source.left.assign (48000, 1.0f);
            source.right.assign (48000, 1.0f);

            Player player;
            player.prepare (48000.0);
            player.setSource (&source);
            player.play();
            run (player, 64);
            player.stop();

            const auto [left, right] = run (player, 512);
            const auto fade = static_cast<int> (std::lround (Player::stopFadeSeconds * 48000.0));
            bool falling = true;
            for (int i = 1; i < fade; ++i)
                falling = falling && left[(size_t) i] < left[(size_t) i - 1];
            expect (falling, "the fade falls sample by sample");
            expect (left[0] > 0.99f, "the fade starts from the source's level");
            expectEquals (left[(size_t) fade], 0.0f);
            expect (std::isnan (left[511]), "stopped: the input passes");
            expect (! player.isPlaying());
        }

        beginTest ("Stop in the gap stops at once");
        {
            const auto source = ramp (10, 1000.0);
            Player player;
            player.prepare (1000.0);
            player.setSource (&source);
            player.play();
            run (player, 16, 16);
            expect (player.phase() == Player::Phase::gap);
            player.stop();
            const auto [left, right] = run (player, 16, 16);
            expect (std::isnan (left[0]));
        }

        beginTest ("Level scales the output, ramping over one block");
        {
            Source source;
            source.sampleRate = 1000.0;
            source.left.assign (1000, 1.0f);
            source.right.assign (1000, 1.0f);

            Player player;
            player.prepare (1000.0);
            player.setSource (&source);
            player.play();
            run (player, 64);
            player.setLevel (0.5f);

            const auto [left, right] = run (player, 128);
            expect (left[0] < 1.0f && left[0] > 0.5f, "ramping");
            expectWithinAbsoluteError (left[63], 0.5f, 1.0e-5f);
            expectWithinAbsoluteError (left[64], 0.5f, 1.0e-6f);
            expectWithinAbsoluteError (left[127], 0.5f, 1.0e-6f);
        }

        beginTest ("A source made at another rate plays silence");
        {
            const auto source = ramp (100, 44100.0);
            Player player;
            player.prepare (48000.0);
            player.setSource (&source);
            player.play();
            const auto [left, right] = run (player, 64);
            expect (std::all_of (left.begin(), left.end(), [] (float v) { return juce::exactlyEqual (v, 0.0f); }));
            expect (player.isPlaying());
        }

        beginTest ("Stopped or without a source, the input passes untouched");
        {
            Player player;
            player.prepare (1000.0);
            expect (std::isnan (run (player, 64).first[0]));
            player.play();
            expect (std::isnan (run (player, 64).first[0]), "Play with no source does nothing");
            expect (! player.isPlaying());
        }

        beginTest ("Switching source while playing starts the new one from its beginning");
        {
            const auto a = ramp (1000, 1000.0);
            auto b = ramp (1000, 1000.0);
            for (auto& v : b.left)
                v += 5000.0f;

            Player player;
            player.prepare (1000.0);
            player.setSource (&a);
            player.play();
            run (player, 64);
            player.setSource (&b);
            const auto [left, right] = run (player, 64);
            expectEquals (left[0], 5001.0f);
            expectEquals (player.position(), std::int64_t { 64 });
        }

        beginTest ("A replaced source stays in use until the audio thread moves off it");
        {
            const auto a = ramp (100, 1000.0);
            const auto b = ramp (100, 1000.0);
            Player player;
            player.prepare (1000.0);
            player.setSource (&a);
            run (player, 64);
            expect (player.isInUse (&a));

            player.setSource (&b);
            expect (player.isInUse (&a), "the audio thread last published a");
            expect (player.isInUse (&b));
            run (player, 64);
            expect (! player.isInUse (&a), "the audio thread has moved to b");
            expect (player.isInUse (&b));
            expect (! player.isInUse (nullptr));
        }

        beginTest ("Freed sources are never read, with the threads racing");
        {
            Player player;
            player.prepare (48000.0);
            player.setRepeat (true);
            player.setGap (0.0);

            auto make = [] (float value)
            {
                auto s = std::make_unique<Source>();
                s->sampleRate = 48000.0;
                s->left.assign (257, value);
                s->right.assign (257, value);
                return s;
            };

            auto live = make (1.0f);
            player.setSource (live.get());
            player.play();

            std::atomic<bool> running { true };
            std::atomic<int> badSamples { 0 };
            std::atomic<int> blocks { 0 };

            std::thread audio ([&]
            {
                std::vector<float> l (64), r (64);
                while (running.load())
                {
                    player.process (l.data(), r.data(), 64);
                    for (const auto v : l)
                        if (! std::isfinite (v) || v < 0.0f)
                            badSamples.fetch_add (1);
                    blocks.fetch_add (1);
                }
            });

            std::vector<std::unique_ptr<Source>> retired;
            int swaps = 0;
            const auto end = juce::Time::getMillisecondCounterHiRes() + 300.0;

            while (juce::Time::getMillisecondCounterHiRes() < end)
            {
                auto next = make (static_cast<float> (swaps % 7) + 1.0f);
                player.setSource (next.get());
                retired.push_back (std::move (live));
                live = std::move (next);
                ++swaps;

                // Free what the audio thread has moved off, poisoning it first
                // so a late read would show as a negative sample.
                for (auto it = retired.begin(); it != retired.end();)
                {
                    if (! player.isInUse (it->get()))
                    {
                        std::fill ((*it)->left.begin(), (*it)->left.end(), -1.0f);
                        it = retired.erase (it);
                    }
                    else
                        ++it;
                }
            }

            running.store (false);
            audio.join();

            logMessage ("swaps: " + juce::String (swaps) + ", audio blocks: " + juce::String (blocks.load()));
            expect (swaps > 100 && blocks.load() > 100, "both threads ran");
            expectEquals (badSamples.load(), 0);
        }
    }
};

namespace
{
    // A scratch folder for one test, removed when it goes.
    struct TempFolder
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("liv-audition-tests-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()));
        TempFolder() { folder.createDirectory(); }
        ~TempFolder() { folder.deleteRecursively(); }
        juce::File operator/ (const char* name) const { return folder.getChildFile (name); }
    };

    // Writes a 16-bit WAV of `channels`, each a sine of its own frequency.
    void writeWav (const juce::File& f, double rate, double seconds, std::vector<double> frequencies)
    {
        const auto length = static_cast<int> (std::lround (seconds * rate));
        juce::AudioBuffer<float> buffer (static_cast<int> (frequencies.size()), length);
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            for (int i = 0; i < length; ++i)
                buffer.setSample (c, i, 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * frequencies[(size_t) c] * i / rate)));

        f.deleteFile();
        juce::WavAudioFormat wav;
        const std::unique_ptr<juce::AudioFormatWriter> writer (
            wav.createWriterFor (f.createOutputStream().release(), rate,
                                 static_cast<unsigned int> (buffer.getNumChannels()), 16, {}, 0));
        jassert (writer != nullptr);
        writer->writeFromAudioSampleBuffer (buffer, 0, length);
    }

    // Upward zero crossings per second, a rough frequency.
    double frequencyOf (const std::vector<float>& x, double rate)
    {
        int crossings = 0;
        for (size_t i = 1; i < x.size(); ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
                ++crossings;
        return crossings * rate / static_cast<double> (x.size());
    }

    // Plays one block, as the audio thread would, so the player moves to the
    // source it was handed.
    void tick (Player& player)
    {
        std::array<float, 64> l {}, r {};
        player.process (l.data(), r.data(), 64);
    }
}

class AuditionTests : public juce::UnitTest
{
public:
    AuditionTests() : UnitTest ("Audition", "audition") {}

    void runTest() override
    {
        const TempFolder temp;
        using plugin::Audition;

        beginTest ("A mono 22.05 kHz file loads as two channels and resamples to 48 kHz");
        {
            writeWav (temp / "mono.wav", 22050.0, 1.0, { 1000.0 });
            const auto loaded = Audition::load (temp / "mono.wav");
            expect (loaded.error.isEmpty(), loaded.error);
            expect (loaded.source != nullptr && loaded.source->left == loaded.source->right);
            expectEquals (loaded.source->sampleRate, 22050.0);
            expect (! loaded.truncated);

            const auto at48 = Audition::resample (*loaded.source, 48000.0);
            expectEquals (static_cast<int> (at48.length()), 48000);
            expectEquals (at48.sampleRate, 48000.0);
            expectWithinAbsoluteError (frequencyOf (at48.left, 48000.0), 1000.0, 5.0);

            float peak = 0.0f;
            for (size_t i = 1000; i < 47000; ++i)
                peak = std::max (peak, std::abs (at48.left[i]));
            expectWithinAbsoluteError (peak, 0.5f, 0.02f);

            // The resampler's latency is taken out: the sine starts at the start.
            expect (std::abs (at48.left[12]) > 0.1f || std::abs (at48.left[13]) > 0.1f, "no leading silence");
        }

        beginTest ("A stereo file keeps its two channels apart");
        {
            writeWav (temp / "stereo.wav", 48000.0, 0.5, { 500.0, 2000.0 });
            const auto loaded = Audition::load (temp / "stereo.wav");
            expectWithinAbsoluteError (frequencyOf (loaded.source->left, 48000.0), 500.0, 5.0);
            expectWithinAbsoluteError (frequencyOf (loaded.source->right, 48000.0), 2000.0, 5.0);
        }

        beginTest ("A 70 s file is cut at 60 s");
        {
            writeWav (temp / "long.wav", 8000.0, 70.0, { 100.0 });
            const auto loaded = Audition::load (temp / "long.wav");
            expect (loaded.truncated);
            expectEquals (static_cast<int> (loaded.source->length()), 60 * 8000);
        }

        beginTest ("An unreadable file gives an error and keeps the current source");
        {
            (temp / "notes.wav").replaceWithText ("not audio");
            Player player;
            player.prepare (48000.0);
            Audition audition (player, { {}, false, {} });
            audition.setDeviceRate (48000.0);
            expect (audition.select ("drums"));
            expect (audition.waitUntilIdle());
            tick (player);

            audition.openFile (temp / "notes.wav");
            expect (audition.waitUntilIdle());
            expect (audition.status().error.contains ("notes.wav"), audition.status().error);
            expectEquals (audition.selected(), juce::String ("drums"));
            expect (player.source() != nullptr && player.source()->name == "Drums");
            expect (! audition.select ("file"), "no file is loaded");
        }

        beginTest ("Before any device rate, nothing is handed to the player");
        {
            Player player;
            Audition audition (player, { {}, false, {} });
            expect (audition.waitUntilIdle());
            expect (player.source() == nullptr);
            expectEquals (audition.sources().size(), allSignals.size());
        }

        beginTest ("Sources are made at the device's rate, and remade when it changes");
        {
            Player player;
            player.prepare (44100.0);
            Audition audition (player, { {}, false, {} });
            audition.setDeviceRate (44100.0);
            expect (audition.waitUntilIdle());
            expect (player.source() != nullptr && player.source()->name == "Click");
            expectEquals (player.source()->sampleRate, 44100.0);

            writeWav (temp / "tone.wav", 22050.0, 1.0, { 440.0 });
            audition.openFile (temp / "tone.wav");
            expect (audition.waitUntilIdle());
            expectEquals (audition.selected(), juce::String ("file"));
            expect (player.source()->name == "tone.wav");
            expectEquals (player.source()->sampleRate, 44100.0);
            expectEquals (static_cast<int> (player.source()->length()), 44100);
            expectEquals (audition.sources().back().name, juce::String ("tone.wav"));
            expectWithinAbsoluteError (audition.status().length, 1.0, 1.0e-6);

            tick (player);
            audition.setDeviceRate (96000.0);
            expect (audition.waitUntilIdle());
            expectEquals (player.source()->sampleRate, 96000.0);
            expectEquals (static_cast<int> (player.source()->length()), 96000);
        }

        beginTest ("The level, gap and repeat are clamped and passed to the player");
        {
            Player player;
            Audition audition (player, { {}, false, {} });
            audition.setLevelDb (-100.0f);
            expectEquals (audition.getLevelDb(), Audition::minLevelDb);
            audition.setLevelDb (-6.0f);
            expectWithinAbsoluteError (player.getLevel(), 0.501187f, 1.0e-5f);
            audition.setGap (30.0);
            expectEquals (player.getGap(), Audition::maxGap);
            audition.setRepeat (false);
            expect (! player.getRepeat());
            expectEquals (audition.getTempo(), 100.0);
            audition.setTempo (10.0);
            expectEquals (audition.getTempo(), Audition::minTempo);
            audition.setTempo (1000.0);
            expectEquals (audition.getTempo(), Audition::maxTempo);
        }

        beginTest ("The panel's settings are kept between runs");
        {
            const auto settingsFile = temp / "Audition.settings";
            writeWav (temp / "kept.wav", 48000.0, 0.25, { 300.0 });
            {
                Player player;
                Audition audition (player, { settingsFile, false, {} });
                audition.setDeviceRate (48000.0);
                audition.setRepeat (false);
                audition.setGap (3.5);
                audition.setTempo (87.0);
                audition.setLevelDb (-6.0f);
                audition.openFile (temp / "kept.wav");
                expect (audition.waitUntilIdle());
                expect (audition.select ("pluck"));
            }
            {
                Player player;
                Audition audition (player, { settingsFile, false, {} });
                audition.setDeviceRate (48000.0);
                expect (audition.waitUntilIdle());
                expect (! audition.getRepeat());
                expectEquals (audition.getGap(), 3.5);
                expectEquals (audition.getTempo(), 87.0);
                expectEquals (audition.getLevelDb(), -6.0f);
                expectEquals (audition.selected(), juce::String ("pluck"), "the file loads but pluck stays selected");
                expectEquals (audition.sources().back().name, juce::String ("kept.wav"));
                expect (audition.select ("file"));
            }
            {
                Player player;
                Audition audition (player, { settingsFile, false, {} });
                audition.setDeviceRate (48000.0);
                expect (audition.waitUntilIdle());
                expectEquals (audition.selected(), juce::String ("file"));
                expect (player.source() != nullptr && player.source()->name == "kept.wav");
            }
        }

        beginTest ("A render's source is made afresh at the rate asked for");
        {
            Player player;
            Audition audition (player, { {}, false, {} });
            expectEquals (audition.renderRate(), 48000.0);
            audition.setDeviceRate (44100.0);
            expectEquals (audition.renderRate(), 44100.0);
            expect (audition.select ("noiseBurst"));
            const auto s = audition.makeForRender (96000.0);
            expect (s != nullptr && s->sampleRate == 96000.0);
            expectEquals (static_cast<int> (s->length()), 4800);
        }
    }
};

class StandaloneProcessorTests : public juce::UnitTest
{
public:
    StandaloneProcessorTests() : UnitTest ("Processor with the player", "audition") {}

    struct Standalone
    {
        // JUCE reads the next processor's wrapper type when it is built.
        static PluginProcessor* make (const juce::File& rendersFolder)
        {
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
            auto* p = new PluginProcessor ({ {}, false, rendersFolder });
            juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
            return p;
        }

        std::unique_ptr<PluginProcessor> processor;

        explicit Standalone (const juce::File& rendersFolder = {})
            : processor (make (rendersFolder))
        {
            processor->setRateAndBufferSizeDetails (test::sampleRate, test::blockSize);
            processor->prepareToPlay (test::sampleRate, test::blockSize);
        }

        void set (const char* id, float value)
        {
            auto* parameter = processor->getState().getParameter (id);
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
        }

        // One block of constant input.
        juce::AudioBuffer<float> block (float input)
        {
            juce::AudioBuffer<float> buffer (2, test::blockSize);
            juce::MidiBuffer midi;
            buffer.clear();
            for (int c = 0; c < 2; ++c)
                juce::FloatVectorOperations::fill (buffer.getWritePointer (c), input, test::blockSize);
            processor->processBlock (buffer, midi);
            return buffer;
        }
    };

    void runTest() override
    {
        beginTest ("Built as a plugin, there is no audition");
        {
            test::Harness h;
            expect (h.processor.getAudition() == nullptr);
        }

        beginTest ("In the Standalone app, a playing click with Mix at 0 comes out as the click");
        {
            Standalone s;
            auto* audition = s.processor->getAudition();
            expect (audition != nullptr);
            s.set (params::mix, 0.0f);
            for (int i = 0; i < test::settleBlocks; ++i)
                s.block (0.25f);

            expect (audition->select ("click"));
            expect (audition->waitUntilIdle());
            audition->play();

            const auto out = s.block (0.25f);
            expectWithinAbsoluteError (out.getSample (0, 0), signalPeak, 1.0e-6f);
            expectWithinAbsoluteError (out.getSample (1, 0), signalPeak, 1.0e-6f);
            expectEquals (out.getMagnitude (0, 1, test::blockSize - 1), 0.0f, "the input is replaced");
        }

        beginTest ("In the Standalone app, with the source stopped, the input passes");
        {
            Standalone s;
            s.set (params::mix, 0.0f);
            for (int i = 0; i < test::settleBlocks; ++i)
                s.block (0.25f);
            const auto out = s.block (0.25f);
            expectWithinAbsoluteError (out.getSample (0, 100), 0.25f, 1.0e-6f);
        }

        beginTest ("In the Standalone app, bypass gives the source dry");
        {
            Standalone s;
            s.set (params::bypass, 1.0f);
            s.set (params::mix, 1.0f);
            auto* audition = s.processor->getAudition();
            expect (audition->select ("click"));
            expect (audition->waitUntilIdle());
            audition->play();
            const auto out = s.block (0.0f);
            expectWithinAbsoluteError (out.getSample (0, 0), signalPeak, 1.0e-6f);
            expectEquals (out.getMagnitude (0, 1, test::blockSize - 1), 0.0f);
        }

        beginTest ("In the Standalone app, the click with Mix at 1 gives the plate's tail");
        {
            Standalone s;
            s.set (params::mix, 1.0f);
            auto* audition = s.processor->getAudition();
            audition->setRepeat (false);
            expect (audition->select ("click"));
            expect (audition->waitUntilIdle());
            audition->play();

            float tail = 0.0f;
            for (int i = 0; i < 40; ++i)
                tail = std::max (tail, s.block (0.0f).getMagnitude (0, 0, test::blockSize));
            expect (tail > 1.0e-3f, "the reverb answers the click");
        }
    }
};

class RenderToFileTests : public juce::UnitTest
{
public:
    RenderToFileTests() : UnitTest ("Render to file", "audition") {}

    static juce::AudioBuffer<float> read (const juce::File& f, double& rate, unsigned int& bits)
    {
        juce::WavAudioFormat wav;
        const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (f.createInputStream().release(), true));
        if (reader == nullptr)
            return {};
        rate = reader->sampleRate;
        bits = reader->bitsPerSample;
        juce::AudioBuffer<float> buffer (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
        reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);
        return buffer;
    }

    void runTest() override
    {
        const TempFolder temp;
        const auto folder = temp / "Renders";

        beginTest ("Built as a plugin, there is nothing to render with");
        {
            test::Harness h;
            expect (! h.processor.startRender());
        }

        StandaloneProcessorTests::Standalone s (folder);
        s.set (params::mix, 1.0f);
        s.set (params::decayTime, 1.5f);
        s.set (params::predelay, 20.0f);
        auto* audition = s.processor->getAudition();
        expect (audition->select ("noiseBurst"));
        audition->setDeviceRate (48000.0);

        beginTest ("A render writes a stereo 24-bit WAV of the source plus the tail plus 0.5 s");
        expect (s.processor->startRender());
        expect (! s.processor->startRender(), "one render at a time");
        expect (audition->status().rendering);
        expect (audition->waitUntilIdle (30000));
        expect (audition->status().error.isEmpty(), audition->status().error);

        const auto first = audition->lastRender();
        expect (first.existsAsFile(), first.getFullPathName());
        expect (first.getParentDirectory() == folder);
        expect (first.getFileName().startsWith ("Noise burst-"), first.getFileName());
        expectEquals (audition->status().lastRender, first.getFileName());

        double rate = 0.0;
        unsigned int bits = 0;
        const auto rendered = read (first, rate, bits);
        expectEquals (rendered.getNumChannels(), 2);
        expectEquals (rate, 48000.0);
        expectEquals (static_cast<int> (bits), 24);

        const auto tail = std::min (s.processor->getTailLengthSeconds(), plugin::render::maxTailSeconds) + plugin::render::extraSeconds;
        const auto expectedLength = 2400 + static_cast<int> (std::lround (tail * 48000.0));
        expectEquals (rendered.getNumSamples(), expectedLength);
        expect (rendered.getMagnitude (0, 0, rendered.getNumSamples()) > 0.01f, "not silent");

        beginTest ("The render equals the source run through a fresh processor");
        {
            juce::MemoryBlock state;
            s.processor->getStateInformation (state);
            PluginProcessor fresh ({ {}, false, {} });
            fresh.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            fresh.setRateAndBufferSizeDetails (48000.0, 512);
            fresh.prepareToPlay (48000.0, 512);

            const auto source = makeSignal (Signal::noiseBurst, 48000.0);
            juce::AudioBuffer<float> block (2, 512);
            juce::MidiBuffer midi;
            float worst = 0.0f;

            for (int done = 0; done < expectedLength; done += 512)
            {
                const auto n = std::min (512, expectedLength - done);
                block.setSize (2, n, false, false, true);
                block.clear();
                for (int i = 0; i < n; ++i)
                    if (static_cast<size_t> (done + i) < source.length())
                        for (int c = 0; c < 2; ++c)
                            block.setSample (c, i, source.left[static_cast<size_t> (done + i)]);
                fresh.processBlock (block, midi);

                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                        worst = std::max (worst, std::abs (block.getSample (c, i) - rendered.getSample (c, done + i)));
            }

            expect (worst < 1.0f / 4194304.0f, "differs by " + juce::String (worst) + ", more than 24-bit rounding");
        }

        beginTest ("Two renders with the same settings are sample-identical");
        {
            expect (s.processor->startRender());
            expect (audition->waitUntilIdle (30000));
            const auto second = audition->lastRender();
            expect (second != first, "a new file each time");

            double rate2 = 0.0;
            unsigned int bits2 = 0;
            const auto again = read (second, rate2, bits2);
            bool same = again.getNumSamples() == rendered.getNumSamples();
            for (int c = 0; c < 2 && same; ++c)
                for (int i = 0; i < again.getNumSamples() && same; ++i)
                    same = juce::exactlyEqual (again.getSample (c, i), rendered.getSample (c, i));
            expect (same);
        }

        beginTest ("Two renders in the tape echo algorithm are sample-identical too");
        {
            // Its flutter and springs are random, from a seed the render's
            // copy takes from this instance (docs/tape-echo.md).
            auto* algorithm = s.processor->getState().getParameter (params::algorithm);
            const auto before = algorithm->getValue();
            algorithm->setValueNotifyingHost (algorithm->convertTo0to1 (static_cast<float> (params::Algorithm::tapeEcho)));

            std::array<juce::AudioBuffer<float>, 2> renders;
            for (auto& r : renders)
            {
                expect (s.processor->startRender());
                expect (audition->waitUntilIdle (30000));
                double rate2 = 0.0;
                unsigned int bits2 = 0;
                r = read (audition->lastRender(), rate2, bits2);
            }

            bool same = renders[0].getNumSamples() == renders[1].getNumSamples() && renders[0].getNumSamples() > 0;
            for (int c = 0; c < 2 && same; ++c)
                for (int i = 0; i < renders[0].getNumSamples() && same; ++i)
                    same = juce::exactlyEqual (renders[0].getSample (c, i), renders[1].getSample (c, i));
            expect (same);
            expect (renders[0].getMagnitude (0, 0, renders[0].getNumSamples()) > 0.01f, "not silent");
            algorithm->setValueNotifyingHost (before);
        }

        beginTest ("Two renders with the grains on, feedback, reverse, Tone and Diffusion are sample-identical");
        {
            // The emitter's seed is fixed, and a render's copy starts from it
            // (docs/grains.md, "Processor").
            auto& state = s.processor->getState();
            const auto setTo = [&state] (const char* id, float value)
            {
                auto* p = state.getParameter (id);
                const auto before = p->getValue();
                p->setValueNotifyingHost (p->convertTo0to1 (value));
                return std::pair { p, before };
            };
            const std::array changed {
                setTo (params::grainOn, 1.0f),
                setTo (params::grainOrder, static_cast<float> (params::GrainOrder::post)),
                setTo (params::grainFeedback, 0.5f),
                setTo (params::grainReverse, 0.4f),
                setTo (params::grainTone, 3000.0f),
                setTo (params::grainDiffusion, 0.7f),
            };

            std::array<juce::AudioBuffer<float>, 2> renders;
            for (auto& r : renders)
            {
                expect (s.processor->startRender());
                expect (audition->waitUntilIdle (30000));
                double rate2 = 0.0;
                unsigned int bits2 = 0;
                r = read (audition->lastRender(), rate2, bits2);
            }

            bool same = renders[0].getNumSamples() == renders[1].getNumSamples() && renders[0].getNumSamples() > 0;
            for (int c = 0; c < 2 && same; ++c)
                for (int i = 0; i < renders[0].getNumSamples() && same; ++i)
                    same = juce::exactlyEqual (renders[0].getSample (c, i), renders[1].getSample (c, i));
            expect (same);
            expect (renders[0].getMagnitude (0, 0, renders[0].getNumSamples()) > 0.01f, "not silent");
            for (const auto& [p, before] : changed)
                p->setValueNotifyingHost (before);
        }

        beginTest ("The JSON beside it lists every parameter's ID and value");
        {
            const auto json = juce::JSON::parse (first.withFileExtension ("json"));
            expect (json["source"].toString() == "Noise burst");
            expectEquals (static_cast<double> (json["sampleRate"]), 48000.0);

            const auto* parameters = json["parameters"].getDynamicObject();
            expect (parameters != nullptr);
            int count = 0;
            for (auto* p : s.processor->getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                {
                    ++count;
                    expect (parameters != nullptr && parameters->hasProperty (ranged->getParameterID()), ranged->getParameterID());
                }
            expectEquals (count, 92);
            expectWithinAbsoluteError (static_cast<double> (parameters->getProperty ("decayTime")), 1.5, 1.0e-6);
            expectWithinAbsoluteError (static_cast<double> (parameters->getProperty ("predelay")), 20.0, 1.0e-6);
        }

        beginTest ("A render of a file that isn't loaded fails with a message");
        {
            plugin::render::Result r = plugin::render::toFile (*s.processor, liv::audition::Source {}, temp / "empty.wav");
            expect (r.error.isNotEmpty());
        }
    }
};

class AuditionBindingTests : public juce::UnitTest
{
public:
    AuditionBindingTests() : UnitTest ("Audition bindings", "audition") {}

    static juce::var call (PluginProcessor& p, const juce::String& name, juce::var arg = {})
    {
        juce::Array<juce::var> args;
        if (! arg.isVoid())
            args.add (arg);
        return webview::callAudition (p, name, args);
    }

    void runTest() override
    {
        const TempFolder temp;

        beginTest ("Built as a plugin: no panel, and every function says so");
        {
            test::Harness h;
            expect (! static_cast<bool> (webview::hostInfo (h.processor)["standalone"]));
            expect (webview::auditionStatus (h.processor).isVoid());
            for (const auto& name : webview::auditionFunctions)
            {
                const auto result = call (h.processor, name);
                expect (! static_cast<bool> (result["ok"]), name);
                expect (result["error"].toString().contains ("Standalone"), name);
            }
        }

        StandaloneProcessorTests::Standalone s (temp / "Renders");
        auto& p = *s.processor;
        auto* audition = p.getAudition();

        beginTest ("In the Standalone app, getHostInfo says so");
        expect (static_cast<bool> (webview::hostInfo (p)["standalone"]));

        beginTest ("auditionSources answers the list, the status and the settings");
        {
            const auto result = call (p, "auditionSources");
            expect (static_cast<bool> (result["ok"]));
            expectEquals (result["sources"].size(), 5);
            expectEquals (result["sources"][2]["id"].toString(), juce::String ("drums"));
            expectEquals (result["sources"][2]["name"].toString(), juce::String ("Drums"));
            expectEquals (result["selected"].toString(), juce::String ("click"));
            expectEquals (result["source"].toString(), juce::String ("Click"));
            expect (static_cast<bool> (result["repeat"]));
            expectEquals (static_cast<double> (result["gap"]), 2.0);
            expectEquals (static_cast<double> (result["level"]), 0.0);
            expectEquals (static_cast<double> (result["tempo"]), 100.0);
            expect (! static_cast<bool> (result["playing"]));
        }

        beginTest ("auditionSelect picks a source, and refuses one that isn't there");
        {
            expect (static_cast<bool> (call (p, "auditionSelect", "drums")["ok"]));
            expectEquals (webview::auditionStatus (p)["source"].toString(), juce::String ("Drums"));
            const auto refused = call (p, "auditionSelect", "nope");
            expect (! static_cast<bool> (refused["ok"]));
            expect (refused["error"].toString().contains ("nope"));
            expect (! static_cast<bool> (call (p, "auditionSelect", "file")["ok"]), "no file loaded");
        }

        beginTest ("auditionSet sets any of repeat, gap, level and tempo");
        {
            auto* settings = new juce::DynamicObject();
            settings->setProperty ("repeat", false);
            settings->setProperty ("gap", 1.5);
            settings->setProperty ("level", -3.0);
            expect (static_cast<bool> (call (p, "auditionSet", juce::var (settings))["ok"]));
            expect (! audition->getRepeat());
            expectEquals (audition->getGap(), 1.5);
            expectEquals (audition->getLevelDb(), -3.0f);

            auto* levelOnly = new juce::DynamicObject();
            levelOnly->setProperty ("level", -6.0);
            call (p, "auditionSet", juce::var (levelOnly));
            expectEquals (audition->getGap(), 1.5, "the others stay");

            auto* tempoOnly = new juce::DynamicObject();
            tempoOnly->setProperty ("tempo", 80.0);
            call (p, "auditionSet", juce::var (tempoOnly));
            expectEquals (audition->getTempo(), 80.0);
            expectEquals (audition->getLevelDb(), -6.0f);
            s.block (0.0f);
            expectEquals (p.currentTempo(), 80.0, "the note lengths go by it");
            audition->setTempo (100.0);
            expect (! static_cast<bool> (call (p, "auditionSet", "loud")["ok"]));
            audition->setRepeat (true);
        }

        beginTest ("auditionPlay and auditionStop start and stop the source");
        {
            expect (audition->waitUntilIdle());
            expect (static_cast<bool> (call (p, "auditionPlay")["ok"]));
            s.block (0.0f);
            const auto playing = webview::auditionStatus (p);
            expect (static_cast<bool> (playing["playing"]));
            expectWithinAbsoluteError (static_cast<double> (playing["length"]), 2.4, 1.0e-6);
            expect (static_cast<double> (playing["position"]) > 0.0);

            expect (static_cast<bool> (call (p, "auditionStop")["ok"]));
            s.block (0.0f);
            s.block (0.0f);
            expect (! static_cast<bool> (webview::auditionStatus (p)["playing"]));
        }

        beginTest ("auditionRender renders once at a time, then auditionReveal has a file");
        {
            expect (! static_cast<bool> (call (p, "auditionReveal")["ok"]), "nothing rendered yet");
            expect (static_cast<bool> (call (p, "auditionRender")["ok"]));
            expect (static_cast<bool> (webview::auditionStatus (p)["rendering"]));
            expect (! static_cast<bool> (call (p, "auditionRender")["ok"]));
            expect (audition->waitUntilIdle (30000));
            const auto status = webview::auditionStatus (p);
            expect (! static_cast<bool> (status["rendering"]));
            expect (status["lastRender"].toString().startsWith ("Drums-"), status["lastRender"].toString());
            expect (audition->lastRender().existsAsFile());
        }

        beginTest ("a render's note lengths go by the panel's Tempo");
        {
            // The dry click, then Moorer's first reflection an 1/8 later.
            const auto set = [&p] (const char* id, float value)
            {
                auto* parameter = p.getState().getParameter (id);
                parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
            };
            set (params::algorithm, static_cast<float> (params::Algorithm::moorer));
            set (params::mix, 1.0f);
            set (params::predelaySync, static_cast<float> (liv::dsp::Sync::eighth));
            expect (audition->select ("click"));
            audition->setTempo (80.0);
            expect (audition->waitUntilIdle());
            expect (static_cast<bool> (call (p, "auditionRender")["ok"]));
            expect (audition->waitUntilIdle (30000));

            juce::WavAudioFormat wav;
            const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (audition->lastRender().createInputStream().release(), true));
            expect (reader != nullptr);
            juce::AudioBuffer<float> out (2, static_cast<int> (0.5 * reader->sampleRate));
            reader->read (&out, 0, out.getNumSamples(), 0, true, true);
            auto first = 0;
            while (first < out.getNumSamples() && std::abs (out.getSample (0, first)) < 0.001f)
                ++first;
            expectWithinAbsoluteError (first / reader->sampleRate, 0.375, 0.0001);
            audition->setTempo (100.0);
        }

        beginTest ("An unknown function gets an error");
        expect (! static_cast<bool> (call (p, "auditionDance")["ok"]));
    }
};

static SignalTests signalTests;
static AuditionBindingTests auditionBindingTests;
static RenderToFileTests renderToFileTests;
static StandaloneProcessorTests standaloneProcessorTests;
static AuditionTests auditionTests;
static PlayerTests playerTests;
