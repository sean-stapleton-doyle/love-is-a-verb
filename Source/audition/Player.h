#pragma once

#include "Source.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

// The Standalone app's player (docs/audition.md, "Playback" and "Real-time
// rules"). It plays a source in place of the device input, with repeat, a gap
// of silence between repeats, a level and a 5 ms fade on stop. No JUCE.
//
// Threads:
// - The message thread hands over sources and sends commands.
// - The audio thread calls prepare() and process(). process() never
//   allocates, locks, waits or frees.
//
// Sources are owned by the message thread. The player reads one through a
// hazard pointer: before using the source it was handed, the audio thread
// publishes that pointer, then checks the hand-over hasn't changed meanwhile.
// The owner may free a source once isInUse() says false for it.

namespace liv::audition
{
    class Player
    {
    public:
        enum class Phase : int
        {
            stopped,
            playing,
            gap,
            fading,
        };

        static constexpr double stopFadeSeconds = 0.005;

        //======================================================================
        // Message thread.

        // Hands over a source (or nullptr for none). The caller keeps it alive
        // until isInUse (source) is false. Playing switches to it at once,
        // from its beginning.
        void setSource (const Source* source) noexcept { handedOver.store (source, std::memory_order_seq_cst); }

        const Source* source() const noexcept { return handedOver.load (std::memory_order_seq_cst); }

        // True while the audio thread may still read the source.
        bool isInUse (const Source* source) const noexcept
        {
            return source != nullptr
                && (source == handedOver.load (std::memory_order_seq_cst) || source == hazard.load (std::memory_order_seq_cst));
        }

        void play() noexcept { command.store (Command::play, std::memory_order_release); }
        void stop() noexcept { command.store (Command::stop, std::memory_order_release); }

        void setRepeat (bool shouldRepeat) noexcept { repeat.store (shouldRepeat, std::memory_order_relaxed); }
        void setGap (double seconds) noexcept { gapSeconds.store (std::max (0.0, seconds), std::memory_order_relaxed); }
        void setLevel (float gain) noexcept { level.store (std::max (0.0f, gain), std::memory_order_relaxed); }

        bool getRepeat() const noexcept { return repeat.load (std::memory_order_relaxed); }
        double getGap() const noexcept { return gapSeconds.load (std::memory_order_relaxed); }
        float getLevel() const noexcept { return level.load (std::memory_order_relaxed); }

        //======================================================================
        // Any thread: what the audio thread last published.

        Phase phase() const noexcept { return publishedPhase.load (std::memory_order_relaxed); }
        bool isPlaying() const noexcept { return phase() != Phase::stopped; }

        // Samples into the source; 0 in the gap and when stopped.
        std::int64_t position() const noexcept { return publishedPosition.load (std::memory_order_relaxed); }

        //======================================================================
        // Audio thread.

        void prepare (double sampleRate) noexcept
        {
            rate = sampleRate;
            fadeLength = std::max<std::int64_t> (1, static_cast<std::int64_t> (std::lround (stopFadeSeconds * sampleRate)));
            currentLevel = level.load (std::memory_order_relaxed);
            setPhase (Phase::stopped);
        }

        // Writes the player's output into left and right and returns true, or
        // returns false and leaves them alone when stopped, so the device
        // input passes through.
        bool process (float* left, float* right, int numSamples) noexcept
        {
            const auto* s = acquire();

            if (s != current)
            {
                current = s;
                cursor = 0;
                if (playState != Phase::stopped)
                    playState = Phase::playing;
            }

            switch (command.exchange (Command::none, std::memory_order_acquire))
            {
                case Command::play:
                    if (current != nullptr)
                    {
                        playState = Phase::playing;
                        cursor = 0;
                    }
                    break;

                case Command::stop:
                    if (playState == Phase::playing)
                    {
                        playState = Phase::fading;
                        fadeRemaining = fadeLength;
                    }
                    else if (playState == Phase::gap)
                    {
                        playState = Phase::stopped;
                    }
                    break;

                case Command::none:
                    break;
            }

            if (playState == Phase::stopped || current == nullptr)
            {
                playState = Phase::stopped;
                publish();
                return false;
            }

            const auto targetLevel = level.load (std::memory_order_relaxed);
            const auto levelStep = (targetLevel - currentLevel) / static_cast<float> (std::max (1, numSamples));
            const auto shouldRepeat = repeat.load (std::memory_order_relaxed);
            const auto gapLength = static_cast<std::int64_t> (std::lround (gapSeconds.load (std::memory_order_relaxed) * rate));

            // A source made for another rate plays silence until it is rebuilt.
            const bool rateMatches = std::abs (current->sampleRate - rate) < 0.5;
            const auto length = static_cast<std::int64_t> (current->length());

            for (int i = 0; i < numSamples; ++i)
            {
                currentLevel += levelStep;
                float l = 0.0f, r = 0.0f;

                if ((playState == Phase::playing || playState == Phase::fading) && rateMatches && cursor < length)
                {
                    auto gain = currentLevel;
                    if (playState == Phase::fading)
                        gain *= static_cast<float> (fadeRemaining) / static_cast<float> (fadeLength);

                    l = gain * current->left[static_cast<std::size_t> (cursor)];
                    r = gain * current->right[static_cast<std::size_t> (cursor)];
                }

                left[i] = l;
                right[i] = r;
                advance (length, shouldRepeat, gapLength, rateMatches);

                if (playState == Phase::stopped)
                {
                    std::fill (left + i + 1, left + numSamples, 0.0f);
                    std::fill (right + i + 1, right + numSamples, 0.0f);
                    break;
                }
            }

            currentLevel = targetLevel;
            publish();
            return true;
        }

    private:
        enum class Command : int
        {
            none,
            play,
            stop,
        };

        // Publishes the handed-over source as in use, and returns it once the
        // hand-over is known not to have changed after the publish.
        const Source* acquire() noexcept
        {
            const Source* s = nullptr;
            do
            {
                s = handedOver.load (std::memory_order_seq_cst);
                hazard.store (s, std::memory_order_seq_cst);
            }
            while (s != handedOver.load (std::memory_order_seq_cst));
            return s;
        }

        void advance (std::int64_t length, bool shouldRepeat, std::int64_t gapLength, bool rateMatches) noexcept
        {
            switch (playState)
            {
                case Phase::playing:
                    if (rateMatches && ++cursor >= length)
                        endOfSource (shouldRepeat, gapLength);
                    break;

                case Phase::fading:
                    if (rateMatches)
                        ++cursor;
                    if (--fadeRemaining <= 0 || cursor >= length)
                    {
                        playState = Phase::stopped;
                        cursor = 0;
                    }
                    break;

                case Phase::gap:
                    if (--gapRemaining <= 0)
                    {
                        playState = Phase::playing;
                        cursor = 0;
                    }
                    break;

                case Phase::stopped:
                    break;
            }
        }

        void endOfSource (bool shouldRepeat, std::int64_t gapLength) noexcept
        {
            cursor = 0;

            if (! shouldRepeat)
                playState = Phase::stopped;
            else if (gapLength > 0)
            {
                playState = Phase::gap;
                gapRemaining = gapLength;
            }
        }

        void setPhase (Phase p) noexcept
        {
            playState = p;
            cursor = 0;
            publish();
        }

        void publish() noexcept
        {
            publishedPhase.store (playState, std::memory_order_relaxed);
            publishedPosition.store (playState == Phase::gap ? 0 : cursor, std::memory_order_relaxed);
        }

        // Shared between the threads.
        std::atomic<const Source*> handedOver { nullptr };
        std::atomic<const Source*> hazard { nullptr };
        std::atomic<Command> command { Command::none };
        std::atomic<bool> repeat { true };
        std::atomic<double> gapSeconds { 2.0 };
        std::atomic<float> level { 1.0f };
        std::atomic<Phase> publishedPhase { Phase::stopped };
        std::atomic<std::int64_t> publishedPosition { 0 };

        // The audio thread's own.
        const Source* current = nullptr;
        double rate = 48000.0;
        Phase playState = Phase::stopped;
        std::int64_t cursor = 0;
        std::int64_t gapRemaining = 0;
        std::int64_t fadeRemaining = 0;
        std::int64_t fadeLength = 240;
        float currentLevel = 1.0f;
    };
}
