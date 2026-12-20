#pragma once

#include "Concepts.h"
#include "Stages.h"

#include <array>
#include <cstddef>
#include <tuple>
#include <utility>

// Loops and diffusers (docs/domain-model.md, "Loop", "Diffuser").
//
// A Loop runs its stages in order. It doesn't close itself: the tank decides
// where a loop's output goes (back into itself, into another loop, through a
// matrix), which is what Coupling means in the glossary. A Loop is itself a
// SampleProcessor, so loops can nest inside larger structures.

namespace liv::dsp
{
    template <SampleProcessor... Stages>
    class Loop
    {
    public:
        Loop() = default;
        explicit Loop (Stages... s) : stages (std::move (s)...) {}

        void prepare (const ProcessContext& c)
        {
            std::apply ([&c] (auto&... s) { (s.prepare (c), ...); }, stages);
        }

        void reset()
        {
            std::apply ([] (auto&... s) { (s.reset(), ...); }, stages);
        }

        float process (float x)
        {
            return std::apply ([x] (auto&... s) mutable { ((x = s.process (x)), ...); return x; }, stages);
        }

        template <std::size_t Index>
        auto& stage() { return std::get<Index> (stages); }

        template <std::size_t Index>
        const auto& stage() const { return std::get<Index> (stages); }

        static constexpr std::size_t numStages = sizeof... (Stages);

    private:
        std::tuple<Stages...> stages;
    };

    // Allpasses in series, used to raise echo density.
    template <std::size_t N, Interpolator I = interpolation::None>
    class Diffuser
    {
    public:
        Diffuser() = default;
        explicit Diffuser (const std::array<AllpassSpec, N>& specs, double longestScale = 1.0)
        {
            for (std::size_t i = 0; i < N; ++i)
                allpasses[i] = Allpass<I> (specs[i], specs[i].delay * longestScale);
        }

        void prepare (const ProcessContext& c) { for (auto& a : allpasses) a.prepare (c); }
        void reset()                           { for (auto& a : allpasses) a.reset(); }

        float process (float x)
        {
            for (auto& a : allpasses)
                x = a.process (x);
            return x;
        }

        Allpass<I>& allpass (std::size_t i) { return allpasses[i]; }

    private:
        std::array<Allpass<I>, N> allpasses;
    };

    static_assert (SampleProcessor<Loop<Delay<>, OnePoleLowpass, DecayGain>>);
    static_assert (SampleProcessor<Diffuser<4>>);
}
