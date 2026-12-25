#pragma once

#include "Concepts.h"
#include "DelayLine.h"
#include "Units.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <vector>

// The granulator's recording (docs/domain-model.md, "The granulator";
// docs/buffer-and-sync.md, "Buffer"): a delay line of a minute or more.
//
// Clearing that much memory takes too long for the audio thread. So the
// history counts how much it has recorded since it was cleared, and anything
// older reads as silence. Clearing is then one number, at any length.
//
// It reads and writes by DelayLine's convention: read, then write.

namespace liv::dsp
{
    class History
    {
    public:
        // Allocates. Call from prepare, never from the audio thread.
        void prepare (units::Samples maxDelay)
        {
            const auto needed = static_cast<std::size_t> (std::ceil (maxDelay.value)) + 4;
            std::size_t size = 1;
            while (size < needed)
                size <<= 1;

            buffer.assign (size, 0.0f);
            mask = size - 1;
            writeIndex = 0;
            recorded = 0;
        }

        // Takes no time, whatever the length.
        void reset() { recorded = 0; }

        // The longest delay any interpolator can read without wrapping.
        units::Samples capacity() const { return { static_cast<double> (buffer.size()) - 4.0 }; }

        template <Interpolator I = interpolation::Linear>
        float read (double delaySamples) const
        {
            assert (delaySamples >= I::minimumDelay);
            assert (delaySamples + static_cast<double> (I::extraSamples) <= static_cast<double> (buffer.size()));
            if (delaySamples + static_cast<double> (I::extraSamples) <= static_cast<double> (recorded))
                return I::read (buffer, writeIndex, delaySamples);
            return readPastTheStart<I> (delaySamples);
        }

        void write (float x)
        {
            buffer[writeIndex] = x;
            writeIndex = (writeIndex + 1) & mask;
            recorded = std::min (recorded + 1, buffer.size());
        }

    private:
        // A read that touches what was recorded before the clear: the samples
        // round it, with silence for the old ones, and the same interpolator.
        template <Interpolator I>
        float readPastTheStart (double delaySamples) const
        {
            constexpr std::size_t nearby = 16, middle = 8;
            const auto whole = static_cast<std::size_t> (delaySamples);
            const auto moved = whole > middle ? whole - middle : 0;   // how much nearer the copy is

            std::array<float, nearby> copy {};
            for (std::size_t d = 1; d < nearby; ++d)
                if (d + moved <= recorded)
                    copy[nearby - d] = buffer[(writeIndex - d - moved) & mask];
            return I::read (copy, 0, delaySamples - static_cast<double> (moved));
        }

        std::vector<float> buffer;
        std::size_t mask = 0;
        std::size_t writeIndex = 0;
        std::size_t recorded = 0;   // samples since the last clear, up to the length
    };
}
