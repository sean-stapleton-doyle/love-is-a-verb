#pragma once

// Units for the domain model (docs/domain-model.md, "Units").
//
// Each quantity is its own type with no implicit conversion, so a time in
// seconds can't be passed where a count of samples is wanted. Descriptions
// store Seconds; processors convert to Samples for the rate they run at.

namespace liv::units
{
    struct Seconds     { double value {}; };
    struct Samples     { double value {}; };   // fractional allowed
    struct Hertz       { double value {}; };
    struct Gain        { float value {}; };
    struct Coefficient { float value {}; };

    constexpr Samples toSamples (Seconds t, Hertz sampleRate) { return { t.value * sampleRate.value }; }
    constexpr Seconds toSeconds (Samples n, Hertz sampleRate) { return { n.value / sampleRate.value }; }

    // A time published as a sample count at a given rate, kept as seconds so
    // that it can be prepared at any rate. samplesAt (4453, 29761) is
    // Dattorro's 4453-sample delay.
    constexpr Seconds samplesAt (double samples, double publishedRate) { return { samples / publishedRate }; }

    constexpr Seconds operator+ (Seconds a, Seconds b) { return { a.value + b.value }; }
    constexpr Seconds operator* (Seconds a, double k)  { return { a.value * k }; }
    constexpr Samples operator+ (Samples a, Samples b) { return { a.value + b.value }; }
    constexpr Samples operator* (Samples a, double k)  { return { a.value * k }; }

    constexpr bool operator< (Seconds a, Seconds b) { return a.value < b.value; }
    constexpr bool operator< (Samples a, Samples b) { return a.value < b.value; }

    namespace literals
    {
        constexpr Seconds operator""_s  (long double v)        { return { static_cast<double> (v) }; }
        constexpr Seconds operator""_s  (unsigned long long v) { return { static_cast<double> (v) }; }
        constexpr Seconds operator""_ms (long double v)        { return { static_cast<double> (v) / 1000.0 }; }
        constexpr Seconds operator""_ms (unsigned long long v) { return { static_cast<double> (v) / 1000.0 }; }
        constexpr Hertz   operator""_Hz (long double v)        { return { static_cast<double> (v) }; }
        constexpr Hertz   operator""_Hz (unsigned long long v) { return { static_cast<double> (v) }; }
    }
}
