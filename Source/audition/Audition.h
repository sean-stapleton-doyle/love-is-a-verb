#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Player.h"
#include "Render.h"
#include "Signals.h"

#include <map>
#include <optional>
#include <memory>
#include <set>

//==============================================================================
// The Standalone app's audition (docs/audition.md, "Design"): the message
// thread's side of the test player. It makes the sources, at the device's
// rate, on a loader thread; hands the selected one to the player; frees the
// ones the player has moved off; and keeps the panel's settings in the app's
// settings file.
//
// Everything here runs on the message thread, apart from setDeviceRate()
// (any thread) and the loader thread's jobs, which share nothing with the
// rest but the finished-jobs list.
//==============================================================================
namespace plugin
{
    class Audition : private juce::Timer
    {
    public:
        // The source IDs the page uses: the signals', and "file".
        static constexpr const char* fileId = "file";
        static juce::String idOf (liv::audition::Signal);

        static constexpr double maxFileSeconds = 60.0;
        static constexpr double minGap = 0.0, maxGap = 10.0;
        static constexpr double minTempo = 40.0, maxTempo = 240.0;
        static constexpr double defaultTempo = 100.0;   // the drums' and the pluck's
        static constexpr float minLevelDb = -24.0f, maxLevelDb = 6.0f;

        struct Options
        {
            // Where the panel's settings are kept. Empty: not kept.
            juce::File settingsFile;

            // Calls update() about 15 times a second. Tests call it themselves.
            bool runTimer = true;

            // Where renders go. Empty: defaultRendersFolder().
            juce::File rendersFolder;
        };

        static juce::File defaultSettingsFile();
        static juce::File defaultRendersFolder();

        Audition (liv::audition::Player&, Options);
        ~Audition() override;

        // Any thread: the processor reports the device's rate from prepareToPlay.
        void setDeviceRate (double rate) noexcept { deviceRate.store (rate); }

        //======================================================================
        // Message thread.

        struct Choice
        {
            juce::String id;
            juce::String name;
        };

        // The signals, then the loaded file, if any.
        std::vector<Choice> sources() const;

        // Picks a signal or the loaded file. False if there is no such source.
        bool select (const juce::String& id);
        juce::String selected() const { return selectedId; }

        // Loads a file on the loader thread; once loaded it is selected.
        void openFile (const juce::File&);

        // Shows the open dialog, then loads the chosen file.
        void chooseFile();

        void play();
        void stop();
        void setRepeat (bool);
        void setGap (double seconds);
        void setLevelDb (float);
        void setTempo (double beatsPerMinute);

        bool getRepeat() const { return player.getRepeat(); }
        double getGap() const { return player.getGap(); }
        float getLevelDb() const { return levelDb; }

        // Any thread: what the note lengths go by, as there is no host.
        double getTempo() const noexcept { return tempo.load(); }

        struct Status
        {
            juce::String source;   // the selected source's name
            bool playing = false;
            double position = 0.0; // seconds into the source
            double length = 0.0;   // seconds
            bool loading = false;
            juce::String error;    // the last error, until the next action
            juce::String note;     // such as "cut at 60 s"
            bool rendering = false;
            double progress = 0.0; // of the render, 0 to 1
            juce::String lastRender;   // the last render's file name
        };

        Status status() const;

        // Installs finished sources, rebuilds at a new device rate, hands the
        // selected source to the player and frees sources it no longer uses.
        void update();

        // Tests: runs update() until the loader thread is idle, or the time is up.
        bool waitUntilIdle (int timeoutMs = 10000);

        // The selected source made afresh at `rate`, for a render: a signal
        // is made, the file is resampled. Empty if there is nothing to make.
        // Any thread: it reads only the file's copy, which is never changed
        // once loaded.
        std::shared_ptr<const liv::audition::Source> makeForRender (double rate) const;

        // The rate a render uses: the device's, or 48 kHz before any device ran.
        double renderRate() const;

        // Renders the selected source through `processor`, a copy of the
        // plugin made for the purpose, on the render thread. False if a
        // render is already running.
        bool startRender (std::unique_ptr<juce::AudioProcessor> processor);

        // The last render's WAV, once finished; empty before.
        juce::File lastRender() const { return lastRenderFile; }

        // Shows the last render in Finder (or Explorer).
        bool revealLastRender() const;

        //======================================================================
        // Shared with the tests.

        struct Loaded
        {
            std::shared_ptr<const liv::audition::Source> source;   // at the file's own rate
            bool truncated = false;
            juce::String error;
        };

        // Reads a file: stereo (mono doubled, extra channels dropped), at
        // most maxFileSeconds long.
        static Loaded load (const juce::File&);

        // A source at another rate (windowed sinc), the same length in seconds.
        static liv::audition::Source resample (const liv::audition::Source&, double rate);

    private:
        void timerCallback() override { update(); }

        using SourcePtr = std::shared_ptr<const liv::audition::Source>;

        static SourcePtr make (const juce::String& id, double rate, const SourcePtr& file);

        void request (const juce::String& id);
        void retire (SourcePtr);
        void handOver();
        void save();
        void restore();

        liv::audition::Player& player;
        Options options;
        std::unique_ptr<juce::PropertiesFile> settings;
        bool restoring = false;

        std::atomic<double> deviceRate { 0.0 };
        double builtRate = 0.0;

        juce::String selectedId { "click" };
        float levelDb = 0.0f;
        std::atomic<double> tempo { defaultTempo };

        // Sources made at builtRate, by ID.
        std::map<juce::String, SourcePtr> built;
        std::set<juce::String> requested;

        // The loaded file, at its own rate.
        SourcePtr file;
        juce::String fileName;
        juce::String filePath;
        bool fileTruncated = false;
        int fileGeneration = 0;

        juce::String error;

        // Sources the player may still be reading.
        std::vector<SourcePtr> retired;

        // What the loader thread finished; update() takes it.
        struct Finished
        {
            enum class Kind { built, loaded, rendered } kind;
            juce::String id;
            double rate = 0.0;
            SourcePtr source;
            Loaded loaded;
            juce::String path;
            bool selectWhenLoaded = true;
            int generation = 0;   // the file's, for a source made from it
            render::Result rendered {};

            // The render's processor, handed back so that it is destroyed on
            // the message thread: its parameter state runs a timer.
            std::shared_ptr<juce::AudioProcessor> processor {};
        };

        juce::CriticalSection finishedLock;
        std::vector<Finished> finished;
        int loadsInFlight = 0;

        std::unique_ptr<juce::FileChooser> chooser;

        bool rendering = false;
        std::atomic<double> renderProgress { 0.0 };
        std::atomic<bool> cancelRender { false };
        juce::File lastRenderFile;

        // Last, so their jobs stop before anything they use is destroyed.
        juce::ThreadPool renderer { juce::ThreadPoolOptions{}.withThreadName ("Audition render").withNumberOfThreads (1) };
        juce::ThreadPool loader { juce::ThreadPoolOptions{}.withThreadName ("Audition loader").withNumberOfThreads (1) };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Audition)
    };
}
