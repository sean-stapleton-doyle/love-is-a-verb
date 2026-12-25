#include "Audition.h"

namespace plugin
{
    using liv::audition::Signal;
    using liv::audition::Source;

    namespace
    {
        const juce::Identifier sourceKey { "source" };
        const juce::Identifier fileKey { "file" };
        const juce::Identifier repeatKey { "repeat" };
        const juce::Identifier gapKey { "gap" };
        const juce::Identifier tempoKey { "tempo" };
        const juce::Identifier levelKey { "level" };

        std::optional<Signal> signalFor (const juce::String& id)
        {
            for (const auto s : liv::audition::allSignals)
                if (Audition::idOf (s) == id)
                    return s;
            return std::nullopt;
        }
    }

    juce::String Audition::idOf (Signal s)
    {
        switch (s)
        {
            case Signal::click:      return "click";
            case Signal::noiseBurst: return "noiseBurst";
            case Signal::drums:      return "drums";
            case Signal::pluck:      return "pluck";
            case Signal::electricPiano: return "electricPiano";
        }
        return {};
    }

    juce::File Audition::defaultSettingsFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("Application Support")
            .getChildFile (JucePlugin_Name)
            .getChildFile ("Audition.settings");
    }

    juce::File Audition::defaultRendersFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
            .getChildFile (JucePlugin_Name)
            .getChildFile ("Renders");
    }

    Audition::Audition (liv::audition::Player& p, Options o)
        : player (p), options (std::move (o))
    {
        if (options.settingsFile != juce::File {})
        {
            juce::PropertiesFile::Options format;
            format.storageFormat = juce::PropertiesFile::storeAsXML;
            format.millisecondsBeforeSaving = 500;
            settings = std::make_unique<juce::PropertiesFile> (options.settingsFile, format);
            restore();
        }

        if (options.runTimer)
            startTimerHz (15);
    }

    Audition::~Audition()
    {
        stopTimer();
        cancelRender.store (true);
        renderer.removeAllJobs (true, 10000);
        loader.removeAllJobs (true, 10000);
        player.setSource (nullptr);

        if (settings != nullptr)
            settings->saveIfNeeded();
    }

    //==========================================================================
    // Settings.

    void Audition::restore()
    {
        // The setters below would save the half-restored settings.
        const juce::ScopedValueSetter<bool> quiet (restoring, true);

        setRepeat (settings->getBoolValue (repeatKey, true));
        setGap (settings->getDoubleValue (gapKey, 2.0));
        setTempo (settings->getDoubleValue (tempoKey, defaultTempo));
        setLevelDb (static_cast<float> (settings->getDoubleValue (levelKey, 0.0)));

        const auto id = settings->getValue (sourceKey, "click");
        if (signalFor (id).has_value())
            selectedId = id;

        if (const auto path = settings->getValue (fileKey); path.isNotEmpty())
        {
            if (const auto f = juce::File (path); f.existsAsFile())
            {
                const auto selectWhenLoaded = id == fileId;
                ++loadsInFlight;
                loader.addJob ([this, f, selectWhenLoaded]
                {
                    Finished done { Finished::Kind::loaded, fileId, 0.0, nullptr, load (f), f.getFullPathName(), selectWhenLoaded };
                    const juce::ScopedLock lock (finishedLock);
                    finished.push_back (std::move (done));
                });
            }
        }
    }

    void Audition::save()
    {
        if (settings == nullptr || restoring)
            return;

        settings->setValue (sourceKey, selectedId);
        settings->setValue (fileKey, filePath);
        settings->setValue (repeatKey, player.getRepeat());
        settings->setValue (gapKey, player.getGap());
        settings->setValue (tempoKey, tempo.load());
        settings->setValue (levelKey, levelDb);
    }

    //==========================================================================
    // Sources.

    std::vector<Audition::Choice> Audition::sources() const
    {
        std::vector<Choice> list;
        for (const auto s : liv::audition::allSignals)
            list.push_back ({ idOf (s), juce::String (std::string { liv::audition::nameOf (s) }) });

        if (file != nullptr)
            list.push_back ({ fileId, fileName });

        return list;
    }

    bool Audition::select (const juce::String& id)
    {
        if (! signalFor (id).has_value() && ! (id == fileId && file != nullptr))
            return false;

        error = {};
        selectedId = id;
        save();
        update();
        return true;
    }

    void Audition::openFile (const juce::File& f)
    {
        error = {};
        ++loadsInFlight;
        loader.addJob ([this, f]
        {
            Finished done { Finished::Kind::loaded, fileId, 0.0, nullptr, load (f), f.getFullPathName(), true };
            const juce::ScopedLock lock (finishedLock);
            finished.push_back (std::move (done));
        });
    }

    void Audition::chooseFile()
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        const auto start = filePath.isNotEmpty() ? juce::File (filePath).getParentDirectory()
                                                 : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

        chooser = std::make_unique<juce::FileChooser> ("Open an audio file", start, formats.getWildcardForAllFormats());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c)
                              {
                                  if (const auto f = c.getResult(); f != juce::File {})
                                      openFile (f);
                              });
    }

    Audition::SourcePtr Audition::make (const juce::String& id, double rate, const SourcePtr& fileSource)
    {
        if (const auto s = signalFor (id))
            return std::make_shared<const Source> (liv::audition::makeSignal (*s, rate));

        if (id == fileId && fileSource != nullptr)
            return std::make_shared<const Source> (resample (*fileSource, rate));

        return nullptr;
    }

    void Audition::request (const juce::String& id)
    {
        if (builtRate <= 0.0 || built.contains (id) || requested.contains (id))
            return;

        requested.insert (id);
        loader.addJob ([this, id, rate = builtRate, fileSource = file, generation = fileGeneration]
        {
            Finished done { Finished::Kind::built, id, rate, make (id, rate, fileSource), {}, {}, false, generation };
            const juce::ScopedLock lock (finishedLock);
            finished.push_back (std::move (done));
        });
    }

    void Audition::retire (SourcePtr s)
    {
        if (s != nullptr)
            retired.push_back (std::move (s));
    }

    void Audition::handOver()
    {
        const auto it = built.find (selectedId);
        const auto* wanted = it != built.end() ? it->second.get() : nullptr;

        if (player.source() != wanted)
            player.setSource (wanted);
    }

    void Audition::update()
    {
        // A new device rate: everything is rebuilt at it.
        if (const auto rate = deviceRate.load(); rate > 0.0 && std::abs (rate - builtRate) > 0.5)
        {
            builtRate = rate;
            for (auto& [id, s] : built)
                retire (std::move (s));
            built.clear();
            requested.clear();
        }

        std::vector<Finished> done;
        {
            const juce::ScopedLock lock (finishedLock);
            done.swap (finished);
        }

        for (auto& f : done)
        {
            if (f.kind == Finished::Kind::rendered)
            {
                rendering = false;
                if (f.rendered.error.isNotEmpty())
                    error = f.rendered.error;
                else
                    lastRenderFile = f.rendered.wav;
            }
            else if (f.kind == Finished::Kind::loaded)
            {
                --loadsInFlight;

                if (f.loaded.error.isNotEmpty())
                {
                    error = f.loaded.error;
                    continue;
                }

                file = f.loaded.source;
                ++fileGeneration;
                fileName = file->name;
                filePath = f.path;
                fileTruncated = f.loaded.truncated;

                // The old file's sources at the device rate are stale.
                if (const auto it = built.find (fileId); it != built.end())
                {
                    retire (std::move (it->second));
                    built.erase (it);
                }
                requested.erase (fileId);

                if (f.selectWhenLoaded)
                    selectedId = fileId;

                save();
            }
            else
            {
                requested.erase (f.id);

                // Made for a rate or a file that has since changed: dropped.
                const auto staleFile = f.id == fileId && f.generation != fileGeneration;
                if (std::abs (f.rate - builtRate) > 0.5 || f.source == nullptr || staleFile)
                    continue;

                retire (std::exchange (built[f.id], f.source));
            }
        }

        request (selectedId);
        handOver();

        std::erase_if (retired, [this] (const SourcePtr& s) { return ! player.isInUse (s.get()); });
    }

    bool Audition::waitUntilIdle (int timeoutMs)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (timeoutMs);

        while (juce::Time::getMillisecondCounter() < end)
        {
            update();

            const auto busy = [this]
            {
                const juce::ScopedLock lock (finishedLock);
                return ! finished.empty() || loader.getNumJobs() > 0 || loadsInFlight > 0 || ! requested.empty() || rendering;
            }();

            if (! busy)
                return true;

            juce::Thread::sleep (2);
        }
        return false;
    }

    //==========================================================================
    // Playback.

    void Audition::play()
    {
        error = {};
        update();
        player.play();
    }

    void Audition::stop()
    {
        player.stop();
    }

    void Audition::setRepeat (bool shouldRepeat)
    {
        player.setRepeat (shouldRepeat);
        save();
    }

    void Audition::setTempo (double beatsPerMinute)
    {
        tempo.store (juce::jlimit (minTempo, maxTempo, beatsPerMinute));
        save();
    }

    void Audition::setGap (double seconds)
    {
        player.setGap (juce::jlimit (minGap, maxGap, seconds));
        save();
    }

    void Audition::setLevelDb (float db)
    {
        levelDb = juce::jlimit (minLevelDb, maxLevelDb, db);
        player.setLevel (juce::Decibels::decibelsToGain (levelDb, -1000.0f));
        save();
    }

    Audition::Status Audition::status() const
    {
        Status s;
        s.playing = player.isPlaying();
        s.loading = loadsInFlight > 0;
        s.error = error;
        s.rendering = rendering;
        s.progress = rendering ? renderProgress.load() : 0.0;
        s.lastRender = lastRenderFile.getFileName();

        if (selectedId == fileId)
        {
            s.source = fileName;
            if (fileTruncated)
                s.note = "cut at " + juce::String (static_cast<int> (maxFileSeconds)) + " s";
        }
        else if (const auto signal = signalFor (selectedId))
            s.source = juce::String (std::string { liv::audition::nameOf (*signal) });

        if (const auto it = built.find (selectedId); it != built.end() && it->second->sampleRate > 0.0)
        {
            s.length = static_cast<double> (it->second->length()) / it->second->sampleRate;
            s.position = static_cast<double> (player.position()) / it->second->sampleRate;
        }

        return s;
    }

    //==========================================================================
    // Render support.

    double Audition::renderRate() const
    {
        const auto rate = deviceRate.load();
        return rate > 0.0 ? rate : 48000.0;
    }

    std::shared_ptr<const Source> Audition::makeForRender (double rate) const
    {
        return make (selectedId, rate, file);
    }

    bool Audition::startRender (std::unique_ptr<juce::AudioProcessor> processor)
    {
        if (rendering || processor == nullptr)
            return false;

        error = {};
        rendering = true;
        renderProgress.store (0.0);

        const auto folder = options.rendersFolder != juce::File {} ? options.rendersFolder : defaultRendersFolder();

        renderer.addJob ([this, id = selectedId, fileSource = file, rate = renderRate(), folder,
                          shared = std::shared_ptr<juce::AudioProcessor> (std::move (processor))]() mutable
        {
            Finished done { Finished::Kind::rendered, id, rate, nullptr, {}, {}, false, 0, {}, {} };

            if (const auto source = make (id, rate, fileSource))
                done.rendered = render::toFile (*shared, *source, render::nameFor (folder, *source, juce::Time::getCurrentTime()),
                                                &renderProgress, &cancelRender);
            else
                done.rendered.error = "Nothing to render: no file is loaded";

            done.processor = std::move (shared);
            const juce::ScopedLock lock (finishedLock);
            finished.push_back (std::move (done));
        });

        return true;
    }

    bool Audition::revealLastRender() const
    {
        if (! lastRenderFile.existsAsFile())
            return false;

        lastRenderFile.revealToUser();
        return true;
    }

    //==========================================================================
    // Files.

    Audition::Loaded Audition::load (const juce::File& f)
    {
        Loaded result;

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr || reader->sampleRate <= 0.0)
        {
            result.error = "Can't read " + f.getFileName() + ": not an audio file this app can open";
            return result;
        }

        const auto limit = static_cast<juce::int64> (maxFileSeconds * reader->sampleRate);
        const auto length = std::min (reader->lengthInSamples, limit);
        result.truncated = reader->lengthInSamples > limit;

        if (length <= 0)
        {
            result.error = f.getFileName() + " is empty";
            return result;
        }

        const auto channels = static_cast<int> (std::min<unsigned int> (reader->numChannels, 2));
        juce::AudioBuffer<float> buffer (channels, static_cast<int> (length));
        if (! reader->read (&buffer, 0, static_cast<int> (length), 0, true, channels > 1))
        {
            result.error = "Can't read " + f.getFileName();
            return result;
        }

        auto source = std::make_shared<Source>();
        source->name = f.getFileName().toStdString();
        source->sampleRate = reader->sampleRate;
        source->left.assign (buffer.getReadPointer (0), buffer.getReadPointer (0) + length);
        source->right.assign (buffer.getReadPointer (channels - 1), buffer.getReadPointer (channels - 1) + length);
        result.source = std::move (source);
        return result;
    }

    Source Audition::resample (const Source& in, double rate)
    {
        Source out;
        out.name = in.name;
        out.sampleRate = rate;

        if (std::abs (in.sampleRate - rate) < 0.5 || in.length() == 0)
        {
            out.left = in.left;
            out.right = in.right;
            out.sampleRate = rate;
            return out;
        }

        // Input samples per output sample.
        const auto ratio = in.sampleRate / rate;
        const auto length = static_cast<int> (std::lround (static_cast<double> (in.length()) / ratio));

        // The interpolator lags by its latency; make that many extra samples
        // (fed zeros past the end) and drop them from the start.
        const auto latency = static_cast<int> (std::lround (juce::WindowedSincInterpolator::getBaseLatency() / ratio));
        std::vector<float> scratch (static_cast<std::size_t> (length + latency));

        auto convert = [&] (const std::vector<float>& from, std::vector<float>& to)
        {
            juce::WindowedSincInterpolator interpolator;
            interpolator.process (ratio, from.data(), scratch.data(), length + latency, static_cast<int> (from.size()), 0);
            to.assign (scratch.begin() + latency, scratch.end());
        };

        convert (in.left, out.left);
        convert (in.right, out.right);
        return out;
    }
}
