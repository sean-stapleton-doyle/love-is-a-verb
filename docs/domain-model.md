# Domain model: reverb and granular processing

Dec 20, 2026 · draft for review

## Goal

Model the reverb and granular domain in code, in the vocabulary the literature uses, so that each reverb algorithm is a description written in that vocabulary, not a new piece of hand-written DSP. The first two features built on the model are:

1. **The plate**, after Dattorro's tank ([Reverb_Design_Research.md](Reverb_Design_Research.md), "Griesinger and Dattorro").
2. **The granular pre-diffuser**: grains read from the input's recent history, fed into the plate's input. It is now the granulator, which can also sit after or beside the algorithm: see [grains.md](grains.md).

The research behind both is in [Reverb_Design_Research.md](Reverb_Design_Research.md). This document defines the terms, the types and the rules; it does not repeat the research.

### In scope

- The glossary: each term, its meaning, its unit and the names the literature uses for it.
- The layers of the code and the rule for what may depend on what.
- The C++ concepts that name each role.
- The descriptions of the plate and the granulator.
- The Moorer reverb and switching between algorithms, specified in [moorer.md](moorer.md).
- The FDN reverb, specified in [fdn.md](fdn.md).
- Gerzon's two-stage network, with stereo input, specified in [gerzon.md](gerzon.md).
- What makes each piece done.

### Out of scope for now

- Other algorithms. The model has to allow them, and the [Extension check](#extension-check) shows that it does.
- Era colour. The model keeps every time in seconds so that a tank can later run at 20 or 32 kHz, but no era profile is built.
- The page's design beyond a control for each new parameter.
- Granular synthesis from stored files and time-shrinking. (Freeze is now built: see [grains.md](grains.md).)

## Glossary

One name per thing, used the same way in code, tests, parameters and the page. Where the literature uses another name, it is listed so that a reader can map a paper onto the code.

### Shared

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Delay line | A circular buffer written once per sample, read at one or more positions behind the write position | length in seconds | delay, line, shift register |
| Read position | How far behind the write position a read happens; may be fractional | seconds, converted to samples at prepare | tap position, offset |
| Tap | A read position with a gain, fixed for the life of the processor apart from modulation | seconds, gain | output tap, pickup |
| Interpolation | How a fractional read position is turned into a value: none, linear, allpass or cubic | — | fractional delay |
| Modulation | A slow change to a read position, given as excursion and rate | seconds, hertz | chorus, wander, jitter, excursion |
| Excursion | The peak deviation of a modulated read position | seconds | depth |
| Sample rate context | The rate a processor runs at, given at prepare | hertz | — |

### Reverb

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Allpass | A Schroeder allpass: a delay with a coefficient, output −c·x + (1 − c²)·(loop) | seconds, coefficient in (−1, 1) | allpass lattice, diffuser stage |
| Diffuser | Allpasses in series, used to raise echo density before or inside the tank | — | input diffusion, diffusion network |
| Diffusion | The coefficient of a diffuser's allpasses | coefficient | input diffusion 1 and 2, decay diffusion 1 and 2 |
| Bandwidth | A one-pole lowpass at the tank's input | cutoff in hertz | bandwidth (Dattorro gives a filter coefficient) |
| Damping | A one-pole lowpass inside a loop, so that high frequencies decay faster | cutoff in hertz | damping, absorption, loop filter |
| Decay | The gain applied once per pass around a loop | gain in [0, 1) | decay, loop gain, feedback, g |
| Decay time | The time for the tail to fall by 60 dB. The Decay control sets it; each algorithm derives its decays from it and its loop lengths | seconds | T60, RT60, reverb time |
| Stage | One element of a loop: a delay, an allpass, a damping filter or a decay gain | — | — |
| Loop | Stages in order, whose output returns to the tank | — | recirculating path, tank half |
| Tank | The loops and the way they connect | — | reverberator core, network |
| Coupling | How the end of one loop reaches the start of others: the plate's figure eight, or a feedback matrix | — | cross-feed, feedback matrix |
| Feedback matrix | A square matrix, orthogonal before decay is applied, that mixes loop outputs back into loop inputs | — | orthogonal matrix, unitary network, FDN matrix |
| FDN | Delay lines whose outputs return to their inputs through a feedback matrix ([fdn.md](fdn.md)) | — | feedback delay network, Jot reverb |
| Hadamard matrix | An orthogonal matrix whose entries are all ±1/√N; every line feeds every other equally | — | — |
| Absorption filter | The filter on one FDN line that sets its loss per pass at each frequency, so that every line falls at the same rate per second | gain, hertz | attenuation filter, G_i(z) |
| Half-decay frequency | The frequency at which the decay time is half the Decay control's time: what Damping sets in the FDN and Gerzon algorithms | hertz | — |
| Unitary circuit | An N-channel circuit that keeps the energy of every input: the N-channel version of an allpass ([gerzon.md](gerzon.md)) | — | unitary network, lossless, colourless |
| Feedback modification | A unitary circuit wrapped in a loop of gain g, output −g·input plus the loop: the result is unitary. Gerzon's boxes 2, 4 and 5 | — | Schroeder–Logan allpass, generalised allpass |
| Spread | The angle of the Gerzon short unit's rotation: how fast echoes leave their input channel | 0 to 1, as 0° to 45° | θ, cross-coupling |
| Balance | The share of reverberation in the Gerzon network's output, from 36% to 100% | 0 to 1 | direct-to-reverberant ratio, h |
| Predelay | A plain delay before everything else | seconds | pre-delay |
| Output taps | Per-channel taps read from delays inside the tank, summed with signs and gains | — | output tap table, pickups |
| Mix | The balance of dry input and reverb at the output | 0 to 1 | wet/dry |

### Granular

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| History | The recording that grains read from. It is always as long as the longest Buffer needs, and clears at once ([buffer-and-sync.md](buffer-and-sync.md)) | seconds | source buffer |
| Buffer | How far back Position reaches at the end of its travel | seconds (1 to 60) | buffer size, window |
| Grain | One windowed read from the history: born, read for its duration, then gone | — | particle, splice |
| Onset | When a grain is born | sample time | start time |
| Grain duration | How long a grain lasts | seconds (5 ms to 2 s) | grain size, window length |
| Source position | Where in the history the grain starts reading | seconds behind the write position | offset, position |
| Playback rate | How fast the grain reads, as a ratio; 1 is the original pitch | ratio | pitch, transposition |
| Envelope | The amplitude shape over a grain's duration | — | window, grain envelope |
| Shape | One number for the envelope: 0 a square, 1/3 a decay, 0.5 a bell, 1 a decay played backwards | 0 to 1 | Tukey, expodec, Hann, rexpodec |
| Pan | A grain's stereo position | −1 to 1 | spatial position |
| Emitter | Decides when grains are born and draws their parameters | — | scheduler, grain generator |
| Timing | When grains are born: Random or Even, Density times a second, or on each multiple of a note length | — | asynchronous, synchronous; stream |
| Transport | The host's tempo, bar length and position in quarter notes, and whether it plays | — | playhead |
| Density | Mean grains born per second | hertz | grain rate |
| Spray | Random spread of a parameter around its set value | same unit as the parameter | jitter, deviation, scatter |
| Cloud | The set of live grains, with a fixed maximum | — | grain pool, voices |
| Fill factor | density × grain duration: under 0.5 sparse, about 1 covered, over 1 packed | — | — |
| Granulator | The history, emitter and cloud together, wherever they sit in the chain | — | granular delay, granular processor |
| Algorithm | One reverb: its code and its knobs. It was called a mode ([algorithms-and-styles.md](algorithms-and-styles.md)) | — | mode, type, program |
| Family | A heading in the Algorithm menu. It has no code of its own | — | category, bank |
| Style | A set of numbers inside one algorithm that changes its character and leaves its knobs alone | — | mode, variation |
| Order | Where the granulator sits relative to the algorithm: Pre, Post or Parallel | — | routing, placement |
| Grain feedback | How much of the cloud is written back into the history with the source | 0 to 1 | regeneration |
| Reverse | The chance that a grain reads backwards | 0 to 1 | reverse probability |
| Freeze | Recording into the history stops; grains read what it holds | — | hold, capture |
| Reach | The furthest back a grain can start: Position plus its spray | s | — |
| Tone | The cutoff of the low-pass in the grains' feedback path | Hz | feedback filter, damping |
| Diffusion (grains) | How much of the cloud passes through the allpass diffuser | 0 to 1 | texture, smear |
| Freeze send | While frozen, the share of the cloud sent into the algorithm as well | 0 to 1 | — |

### Spectral, resonator and taps

From [clouds-rings-beads.md](clouds-rings-beads.md).

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Frame | One windowed stretch of input, transformed at once | samples | window, block |
| Hop | The distance between two frames, a quarter of a frame | samples | step |
| Smear | How long a bin's magnitude takes to fall 60 dB (Decay, in the spectral algorithm) | s | spectral blur |
| Warp | How far the spectrum is bent, keeping its two ends in place | −1 to 1 | — |
| Refresh | The share of bins that hear the input in each frame; at 0 the spectrum is held | 0 to 1 | — |
| Partial | One band-pass filter of the resonator | — | mode |
| Structure | How the partials are spaced: squeezed, harmonic or stretched | 0 to 1 | stiffness, inharmonicity |
| Note length | A time as a fraction of a bar in the host's tempo | — | division |

### Ambient

From [ambient.md](ambient.md).

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Bloom | How long the reverb takes to swell to its loudest | s | attack, swell, reverse envelope |
| Shimmer | How much of the tail changes pitch on each pass | 0 to 1 | pitch-shifted feedback |
| Interval | How far Shimmer shifts | semitones | — |
| Rate | The average speed of the delay lines' movement | Hz | modulation rate |
| Depth | How far the delay lines move | 0 to 1 | modulation depth, chorus |
| Hold | The tank loses nothing and hears nothing | — | freeze, infinite |
| Play over | While held, half the tank stays live | on or off | selective freeze |

### Expanse

From [expanse.md](expanse.md).

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Delay | The longest line's length, and the time between clean echoes | s | delay time |
| Warp | How far the other lines are shortened from Delay | 0 to 1 | — |
| Density | How much the lines feed each other | 0 to 1 | diffusion, mixing |
| Turn | The angle of one 2 × 2 step of the matrix: 0° keeps two groups of lines apart, 45° mixes them fully | degrees | kernel angle |

### Tempo sync

See [buffer-and-sync.md](buffer-and-sync.md).

| Term | Meaning | Unit | Literature also says |
|---|---|---|---|
| Sync | A time given as a note length at the host's tempo, or Free | — | tempo sync, division |
| Fitted | A note halved or doubled until it is within its control's limits | — | — |
| Snap | Position rounded to a multiple of a note length | — | quantise, grid |

### LFOs

From [lfos.md](lfos.md).

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| LFO | A slow, repeating or random curve that moves a control | — | low-frequency oscillator |
| Rate (LFO) | Cycles a second | Hz | speed, frequency |
| Amount | How far an LFO moves its target, and which way first | −100 to 100 % | depth, intensity |
| Target | The control that an LFO moves | — | destination |
| Travel | A knob's whole turn, from its smallest value to its largest | — | normalised range |

### Tape echo

From [tape-echo.md](tape-echo.md).

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Tape speed | How fast the tape passes the heads. The only thing that sets the delays | m/s | tape velocity |
| Head | A playback head at a fixed distance from the record head. Its delay is that distance over the tape speed | m | playback head, tap |
| Repeat rate | The control for the motor's target speed, from slowest to fastest | 0 to 1 | speed, rate |
| Motor | The lag between the target speed and the tape speed: faster up than down | s | transport |
| Wow and flutter | Small, quick changes of tape speed: sinusoids from the capstan and pinch roller, and a slow drift | fraction of speed | speed deviation |
| Tape curve | The static saturation the tape applies when it records | — | anhysteretic curve, tape saturation |
| Playback loss | The high-frequency loss at playback. Its cutoff is proportional to tape speed | Hz per m/s | spacing, thickness and gap loss |
| Intensity | The loop gain from the heads back to the record head | 0 to 1 | feedback, regeneration |
| Threshold | The Intensity at which the loop sustains itself | — | self-oscillation point |
| Soft limit | The gain inside the loop that holds the echo under 0 dBFS, from a knee at −3 dBFS | — | limiter, AGC |
| Spring | A parametric spring reverb: two loops of stretched allpass chains | — | spring tank |
| Stretched allpass | A first-order allpass whose unit delay is k samples long | — | dispersion filter |
| Transition frequency | The spring's frequency where its echoes are most delayed, and where its chirps turn | Hz | F_C |

## Layers

```
liv::units        Seconds, Samples, Hertz, Gain, Coefficient, conversions, literals
liv::dsp          domain types: DelayLine, Tap, Allpass, Loop, Tank, Grain, Cloud, ...
liv::algorithms        descriptions: PlateDescription, GranulatorDescription, checks
Source/ (JUCE)    PluginProcessor and Parameters: the adapter between the host and liv::
```

Rules:

1. `liv::` code includes no JUCE header. It uses the standard library only, so it can be tested without a host and reused.
2. Dependencies point down the list: algorithms use dsp, dsp uses units. Nothing in `liv::` knows about parameters, the page or the host.
3. The adapter in `Source/` reads parameters, turns them into description values or processor settings, and calls `process`.
4. New code lives in `Source/dsp/` (headers, mostly inline) and `Source/algorithms/`.
5. Description *types* (such as `PlateDescription`) live in `liv::dsp` beside the processor that reads them, because `dsp` may not depend on `algorithms`. `liv::algorithms` holds only the description *values*, such as `dattorroPlate`: an algorithm is data.

## Descriptions and processors

Every feature has two halves:

- A **description** is plain data: times in seconds, coefficients, gains, tap lists. It can be `constexpr`. It says what an algorithm is.
- A **processor** is built from a description at prepare time. It owns the buffers, converts seconds to samples for the current rate, and runs per sample. It says how the algorithm runs.

Why the split:

- An algorithm is a description, so a new algorithm is new data, checked by the compiler, not new DSP.
- Descriptions are checked once, at compile time where possible (see [Checks on descriptions](#checks-on-descriptions)).
- Processors can be statically composed, with no virtual calls on the per-sample path.
- The same description can be prepared at any sample rate, which keeps the door open for era colour.

## Concepts

Concepts name the roles. They are kept few and shallow.

```cpp
namespace liv::dsp {

struct ProcessContext { double sampleRate; int maxBlockSize; };

// Anything that sits in a signal path and runs one sample at a time.
template <typename P>
concept SampleProcessor = requires (P p, const ProcessContext& c, float x) {
    p.prepare (c);
    p.reset();
    { p.process (x) } -> std::same_as<float>;
};

// Turns a fractional read position into a value.
template <typename I>
concept Interpolator = requires (std::span<const float> buffer, std::size_t writeIndex, double delaySamples) {
    { I::read (buffer, writeIndex, delaySamples) } -> std::same_as<float>;
};

// Produces the next offset for a modulated read position, in samples.
template <typename M>
concept Modulator = requires (M m, const ProcessContext& c) {
    m.prepare (c);
    { m.next() } -> std::same_as<double>;
};

// Gives an amplitude for a position through a grain, phase in [0, 1].
template <typename E>
concept Envelope = requires (const E e, float phase) {
    { e.at (phase) } -> std::same_as<float>;
};

}
```

Allpasses, damping filters, decay gains and plain delays all satisfy `SampleProcessor`, which is what lets a `Loop` be a list of stages:

```cpp
template <SampleProcessor... Stages>
class Loop { /* runs Stages in order; exposes each stage's delay line for taps */ };
```

Interpolation is a policy because it changes the sound: Dattorro warns that linear interpolation adds a time-varying lowpass. The plate's modulated allpasses use linear interpolation first; allpass interpolation can replace it without touching the tank.

## Units

```cpp
namespace liv::units {
struct Seconds     { double value; };
struct Samples     { double value; };     // fractional allowed
struct Hertz       { double value; };
struct Gain        { float value; };
struct Coefficient { float value; };      // checked to lie in (-1, 1) where it must

constexpr Samples toSamples (Seconds, Hertz sampleRate);
constexpr Seconds toSeconds (Samples, Hertz sampleRate);

// Published values keep the rate they were published at:
constexpr Seconds samplesAt (double samples, double publishedRate);   // e.g. samplesAt (4453, 29761)
}
```

There is no implicit conversion between these types. A description stores `Seconds`; a processor stores `Samples` for its current rate.

## Real-time rules

These apply to everything a processor does after `prepare`:

1. No allocation, no locks, no waits, no exceptions on the audio thread. Buffers are sized in `prepare` for the longest time the description and the parameter ranges allow.
2. No virtual calls per sample. Runtime choice (which algorithm, which engine) happens at most once per block, through `std::variant` or a switch.
3. The cloud has a fixed capacity. When it is full, a new grain is dropped and a counter records it; the oldest grain is never cut off, because that clicks.
4. Randomness comes from a small seeded generator owned by the processor, so a render with a given seed is repeatable in tests.
5. Parameter changes are smoothed per block before they reach a loop, to avoid zipper noise in decay and damping.

## The plate

### Signal flow

```
input L+R → mono sum → Predelay → Bandwidth → Diffuser (4 allpasses)
          → Tank: Loop A and Loop B in a figure eight
          → Output taps L and R
→ Mix with the dry input
```

Loop A, in stage order: sum (diffuser output + end of loop B), modulated allpass, delay, damping, decay, allpass, delay, decay. Loop B is the same with its own times and modulation in quadrature. The end of each loop feeds the sum at the start of the other.

### Description

The published values, written once:

```cpp
inline constexpr double kDattorroRate = 29761.0;

inline constexpr PlateDescription dattorroPlate {
    .diffuser = {{
        { samplesAt (142, kDattorroRate), Coefficient { 0.75f } },
        { samplesAt (107, kDattorroRate), Coefficient { 0.75f } },
        { samplesAt (379, kDattorroRate), Coefficient { 0.625f } },
        { samplesAt (277, kDattorroRate), Coefficient { 0.625f } },
    }},
    .loops = {{
        { .modulatedAllpass = { samplesAt (672, kDattorroRate), Coefficient { -0.70f } },
          .delay1 = samplesAt (4453, kDattorroRate),
          .allpass = { samplesAt (1800, kDattorroRate), Coefficient { 0.50f } },
          .delay2 = samplesAt (3720, kDattorroRate) },
        { .modulatedAllpass = { samplesAt (908, kDattorroRate), Coefficient { -0.70f } },
          .delay1 = samplesAt (4217, kDattorroRate),
          .allpass = { samplesAt (2656, kDattorroRate), Coefficient { 0.50f } },
          .delay2 = samplesAt (3163, kDattorroRate) },
    }},
    .excursion = samplesAt (16, kDattorroRate),
    .taps = { /* Table 2: seven taps per channel, each naming a loop, a stage and a time */ },
};
```

A tap names what it reads, not a buffer: `{ Loop::B, Stage::Delay1, samplesAt (266, kDattorroRate), Gain { +0.6f } }`. The processor resolves the name to a buffer at prepare.

### Parameters

| Parameter | Range | Default | Maps to |
| --- | --- | --- | --- |
| Predelay | 0 to 500 ms | 0 ms | predelay time |
| Bandwidth | 1 kHz to 20 kHz | 20 kHz | input lowpass cutoff; the top of the range bypasses the filter, as Dattorro's 0.9995 does (its cutoff is above Nyquist) |
| Input diffusion | 0 to 1 | 1 | scales the four diffuser coefficients from 0 up to 0.75 and 0.625 |
| Decay (`decayTime`) | 0.2 to 30 s | 2 s | decay time; the decay gain is the inverse of the estimate from loop A's length at the current Size, clamped to 0.99. Second decay diffusion follows Dattorro's rule from that gain, decay + 0.15 clamped to 0.25 to 0.50 |
| Damping | 1 kHz to 20 kHz | 18 kHz | loop lowpass cutoff; the top of the range bypasses the filter |
| Modulation depth | 0 to 1 | 0.5 | excursion, up to 16 samples at Dattorro's rate |
| Modulation rate | 0.1 to 4 Hz | 1 Hz | LFO rate, quadrature between loops |
| Size | 0.5 to 1.5 | 1 | scales every time in the description |
| Mix | 0 to 1 | 0.3 | dry and wet balance |

The plugin is not released, so the template's example parameters `gain` and `channels` are replaced. `bypass` stays, because it drives the host's own bypass button. Once released, these IDs are fixed (AGENTS.md).

## The granulator

### Signal flow

The granulator sits before, after or beside the algorithm, by the Order parameter, and runs only while Grains On is on. [grains.md](grains.md) gives the three signal flows, the feedback through a soft limit, Reverse and Freeze; [grain-wash.md](grain-wash.md) gives the stereo history, Tone, Diffusion and the Freeze send; [clouds-rings-beads.md](clouds-rings-beads.md) gives Shape, Width, Timing and the Taps engine, a multitap delay that reads the history in place of the cloud. In Pre, the order this section first described:

```
input L, R → History (a delay line a side)
History → Cloud (up to N grains, each a moving read with an envelope and a pan)
Cloud L, R → blended with the dry input by Grain amount → the algorithm
```

The mono algorithms take the average of the cloud's left and right outputs; Gerzon's network takes both ([gerzon.md](gerzon.md)).

### Invariants

- A grain never reads ahead of the write position. With playback rate r > 1, duration d and source position p behind the write head, the grain must satisfy p ≥ (r − 1)·d. The emitter enforces this when it draws the grain's parameters; this is the "can't read the future" rule from Truax.
- A grain never reads behind the history's start. Its read moves from p to p + (1 − r)·d behind the write head, so max (p, p + (1 − r)·d) ≤ history length. (For r < 1 the read falls further behind as the grain plays.)
- The envelope is zero at both ends, so a grain begins and ends at silence.
- Output of a grain of duration below one period of its content has a DC component; a DC blocker sits after the cloud.

### Description and parameters

| Parameter | Range | Default |
| --- | --- | --- |
| Grains On | off, on | off |
| Order | Pre, Post, Parallel | Pre |
| Grain amount | 0 to 1 | 0.5 |
| Grain duration | 5 ms to 2 s | 300 ms |
| Density | 1 to 200 grains/s | 12 |
| Engine | Cloud, Taps | Cloud |
| Timing | Random, Even, or a note length from 1/2 to 1/32 | Random |
| Buffer | 1 to 60 s: how far back Position reaches at its end | 6 s |
| Position | 0 to 6 s behind the input at a Buffer of 6 s, and in proportion at others | 400 ms |
| Position spray | 0 to 2 s | 300 ms |
| Pitch | −12 to +12 semitones | 0 |
| Pitch spray | 0 to 12 semitones | 0 |
| Reverse | 0 to 1 | 0.25 |
| Shape | 0 to 1 | 0.5 |
| Width | 0 to 1 | 0.7 |
| Grain feedback | 0 to 1 | 0.3 |
| Grain tone | 1 to 20 kHz | 6 kHz |
| Grain diffusion | 0 to 1 | 0.5 |
| Freeze | off, on | off |
| Tap time | 20 to 1500 ms | 300 ms |
| Tap sync | Free, or a note length from 1/2 to 1/16 | 1/8D |
| Taps | 1 to 8 | 3 |
| Tap filter | −1 low-pass to 1 high-pass | 0 |

The cloud's capacity is fixed at 128 grains. Above that fill factor, a new grain is dropped, and the cloud's gain stops falling with the fill factor, so a full cloud keeps its level ([grains.md](grains.md), "Longer grains and reach").

## Checks on descriptions

A `consteval bool isValid (const PlateDescription&)` checks, and `static_assert` enforces for every built-in algorithm:

- every time is positive and below the buffer limit;
- every allpass coefficient lies in (−1, 1);
- every tap reads inside the delay it names, including the largest Size and excursion;
- the FDN's feedback matrix is a Hadamard matrix by construction; a `dsp` test checks that it keeps energy to rounding error ([fdn.md](fdn.md), "Checks on the description").

## Tests

A new test category, `dsp`, runs without a host. Each type has a property test:

| Type | Test |
| --- | --- |
| Units | round trip seconds → samples → seconds at 29761, 44100 and 48000 Hz |
| DelayLine and interpolators | integer delay is exact; fractional delay of a sine has the expected phase |
| Allpass | magnitude response flat within 0.01 dB from 20 Hz to 20 kHz |
| Loop | with decay < 1, an impulse's energy falls monotonically per pass |
| Plate | at 29761 Hz with modulation off, the first samples of the impulse response come from the published tap times; the tail falls 60 dB within 20% of the decay time set; output is silent after 30 s at the default 2 s |
| Plate | no NaN or denormal, and no output growth, across the full parameter range |
| Emitter | over at least 10 s and 10,000 grains the mean density is within 5% of the set density; no grain violates the read invariants |
| Cloud | never exceeds capacity; reports drops |
| Envelope | zero at both ends for every Shape; the bell is symmetric |
| Granulator | Grain amount 0, or Grains On off, is bit-identical to the plate alone; the three orders and the rest in [grains.md](grains.md), "Tests" |

The existing `render` tests keep checking the plugin end to end. The Moorer reverb's tests and the algorithm crossfade's are in [moorer.md](moorer.md), "Tests". The FDN's are in [fdn.md](fdn.md), "Tests". Gerzon's network's are in [gerzon.md](gerzon.md), "Tests".

## Extension check

To show the model is not plate-specific, these must be expressible without changing `liv::dsp`, only by adding descriptions and, at most, one new tank type:

- Moorer's reverb: an early-reflection tap list into six loops, each a delay, a damping and a decay, summed, then an allpass. Built: see [moorer.md](moorer.md).
- An FDN: loops of one delay and an absorption filter each, coupled by a feedback matrix. Built with 16 lines and a Hadamard matrix: see [fdn.md](fdn.md).
- Gerzon's two-stage network: two units of delays and a matrix, each in a feedback modification, in series inside a third. Built in its two-channel form: see [gerzon.md](gerzon.md).
- A tape echo with a spring: a delay whose read positions follow a moving tape, a static curve in its loop, and two loops of stretched allpass chains. Built as the fifth algorithm, with new types in `liv::dsp` for the transport, the tape delay, the curve and the spring: see [tape-echo.md](tape-echo.md). It is an echo, not a reverb, so it is outside the model's tank and loop types rather than a test of them.
- A phase vocoder and a bank of resonators: the sixth and seventh algorithms, `SpectralReverb` and `Resonator`, each a description and a processor with the same functions as the others. They have no loops or tanks, so they too are outside those types: see [clouds-rings-beads.md](clouds-rings-beads.md).
- An ambient reverb: the FDN's matrix and absorption filters round longer, drifting lines, with a swell before the tank and a pitch shifter inside its loop. Built as the eighth algorithm, `AmbientReverb`: see [ambient.md](ambient.md).
- A network of delays of up to 2 s whose matrix can be turned from separate lines to the full Hadamard mix. Built as the ninth algorithm, `ExpanseReverb`: see [expanse.md](expanse.md).

## Done means

- `docs/domain-model.md` reviewed, and the glossary used unchanged in code, tests and parameter names.
- The plate and the granulator built on `liv::dsp`, with the tests in [Tests](#tests) passing.
- The repo's own checks pass (AGENTS.md "Done means").
- The plate tuned by ear against the description, with any change from Dattorro's values recorded here.

## Open questions

1. **Decay control.** Answered: a decay time in seconds (`decayTime`), which each algorithm converts to its loop gains from its loop lengths and Size. Tempo sync ([buffer-and-sync.md](buffer-and-sync.md)) works the same way for the delay times: its own IDs, and a note turned into seconds in the adapter ([moorer.md](moorer.md), "Decay").
2. **True stereo.** The plate takes a mono sum. A later stereo-in version could feed each loop from one channel. Leave for later?
3. **Description loading.** Built-in descriptions are `constexpr` and checked at compile time. Loading them at run time (user-editable algorithms) would need the same checks run on load. Leave for later?
