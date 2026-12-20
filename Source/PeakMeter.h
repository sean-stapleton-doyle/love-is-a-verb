#pragma once

#include <array>
#include <atomic>

namespace plugin
{
    //==========================================================================
    // The output level for the editor's meter. The audio thread records each
    // block's peak per channel, keeping the largest; the editor takes it about
    // 30 times a second, which clears it. Lock-free, so the audio thread never
    // waits on the editor, and a peak between two reads is never lost.
    //==========================================================================
    class PeakMeter
    {
    public:
        static constexpr int numChannels = 2;

        // Audio thread. Channels past the meter's are ignored.
        void record (int channel, float peak) noexcept
        {
            if (channel < 0 || channel >= numChannels)
                return;

            auto& slot = peaks[(size_t) channel];
            auto current = slot.load (std::memory_order_relaxed);

            while (peak > current && ! slot.compare_exchange_weak (current, peak, std::memory_order_relaxed))
            {
            }
        }

        // Editor. Returns the largest peak since the last take, and clears it.
        float take (int channel) noexcept
        {
            if (channel < 0 || channel >= numChannels)
                return 0.0f;

            return peaks[(size_t) channel].exchange (0.0f, std::memory_order_relaxed);
        }

    private:
        std::array<std::atomic<float>, numChannels> peaks {};
    };
}
