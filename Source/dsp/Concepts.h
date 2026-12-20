#pragma once

#include <concepts>
#include <cstddef>
#include <span>

// The roles in the domain model (docs/domain-model.md, "Concepts").
// Kept few and shallow: each names a role the glossary defines.

namespace liv::dsp
{
    struct ProcessContext
    {
        double sampleRate {};
        int maxBlockSize {};
    };

    // Anything that sits in a signal path and runs one sample at a time:
    // allpasses, damping filters, decay gains, plain delays.
    template <typename P>
    concept SampleProcessor = requires (P p, const ProcessContext& c, float x) {
        p.prepare (c);
        p.reset();
        { p.process (x) } -> std::same_as<float>;
    };

    // Turns a fractional read position into a value. The buffer's size is a
    // power of two; writeIndex is the slot the next sample will be written to;
    // delaySamples is how far behind it to read.
    template <typename I>
    concept Interpolator = requires (std::span<const float> buffer, std::size_t writeIndex, double delaySamples) {
        { I::read (buffer, writeIndex, delaySamples) } -> std::same_as<float>;
        { I::minimumDelay } -> std::convertible_to<double>;
        { I::extraSamples } -> std::convertible_to<std::size_t>;
    };

    // Produces the next offset for a modulated read position, in samples.
    template <typename M>
    concept Modulator = requires (M m, const ProcessContext& c) {
        m.prepare (c);
        m.reset();
        { m.next() } -> std::same_as<double>;
    };

    // Gives an amplitude for a position through a grain, phase in [0, 1].
    template <typename E>
    concept Envelope = requires (const E e, float phase) {
        { e.at (phase) } -> std::same_as<float>;
    };
}
