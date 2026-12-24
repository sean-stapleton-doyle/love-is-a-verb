# Algorithms and the Moorer reverb

## Goal

Add a second reverb, Moorer's 1979 design, and an **Algorithm** control that picks between it and the plate. The algorithm parameter, the shared controls and the switching are built so that the FDN and Gerzon's network, which come next, drop in the same way.

The research is in [Reverb_Design_Research.md](Reverb_Design_Research.md), "Moorer: lowpass combs, early reflections and noise". The terms, layers and rules are those of [domain-model.md](domain-model.md); this document adds to them and doesn't repeat them.

### In scope

- An `algorithm` choice parameter: Plate or Moorer, switched without a click.
- Decay as a time in seconds for every algorithm, replacing the plate's decay gain.
- The Moorer reverb: early reflections, two banks of six lowpass combs (one per channel), an allpass per channel.
- Its controls: Early and Width.
- The page: an algorithm selector, and only the active algorithm's own controls shown.

### Out of scope for now

- Syncing Decay or Predelay to the host's tempo (note values such as a dotted quarter). The design leaves room for it: see [Decay](#decay).
- Moorer's 7-tap early pattern. Only the 19-tap Boston Symphony Hall set is built; another pattern is a new description.
- Moorer's noise-burst impulse response (convolution).
- The FDN and Gerzon's network.
- Tuning by ear. It waits until more algorithms exist.

## Glossary

Added to [domain-model.md](domain-model.md), "Glossary":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Algorithm | Which reverb runs: Plate or Moorer, later FDN and Gerzon | — | algorithm, program |
| Early reflections | A tapped delay line whose taps model a hall's first reflections | tap times in seconds, gains | early pattern, FIR, ER |
| Lowpass comb | A loop of a delay, a damping lowpass and a decay gain, whose output is also the comb's output | seconds, hertz, gain | comb with lowpass, LBCF, filtered feedback comb |
| Comb bank | Lowpass combs in parallel, fed the same input, outputs summed | — | parallel combs |
| Late delay | A delay before the comb bank, so the first late echo follows the last early tap | seconds | — |
| Width | How far apart the two channels' late reverb is: 0 is the same on both, 1 is each channel's own bank | 0 to 1 | stereo width, spread |
| Stereo spread | How much longer the right bank's delays are than the left's | seconds | stereospread |
| Crossfade | The short equal-power fade between algorithms when Algorithm changes | seconds | — |

**Decay** keeps its meaning: the gain applied once per pass around a loop. The control a user turns is **decay time**: the time to fall 60 dB.

## Algorithms

### The algorithm parameter

`algorithm` is a choice: **Plate** (index 0), **Moorer** (1). Its nine algorithms, their order and the spare places after them are in [algorithms-and-styles.md](algorithms-and-styles.md); an index never changes once released, because saved sessions store it.

Controls are shared where they mean the same thing in every algorithm, and belong to one algorithm where they don't:

| Control | ID | Algorithms |
| --- | --- | --- |
| Predelay | `predelay` | all |
| Decay | `decayTime` | all |
| Damping | `damping` | all |
| Size | `size` | all |
| Mix | `mix` | all |
| Grains | `grain*` | all: the granulator sits before, after or beside whichever algorithm runs ([grains.md](grains.md)) |
| Bandwidth | `bandwidth` | Plate |
| Input diffusion | `inputDiffusion` | Plate |
| Modulation depth, rate | `modulationDepth`, `modulationRate` | Plate, FDN ([fdn.md](fdn.md)) |
| Early | `early` | Moorer, FDN |
| Width | `width` | Moorer, FDN, Gerzon ([gerzon.md](gerzon.md)) |

A control that belongs to another algorithm keeps its value while hidden.

### Switching

- Each algorithm's processor is built and prepared up front, so switching allocates nothing.
- Only the active algorithm runs. When Algorithm changes, both run for a 50 ms equal-power crossfade, both fed the input; then the old one stops.
- An algorithm is reset just before it fades in, so it never brings back a tail from the last time it ran.
- The tail length the host is told is the active algorithm's.
- The crossfade is a `liv::dsp` type, `AlgorithmCrossfade`, so it is tested without the plugin.

### Decay

- `decayTime` replaces `decay`: 0.2 s to 30 s, skewed so that 2 s sits mid-travel, default 2 s.
- The plugin isn't released, so the old ID can go. Changing an ID after release would break saved sessions (AGENTS.md).
- Each algorithm turns the time into its own loop gains:
  - **Plate**: the inverse of `estimatedDecayTime`, from loop A's length and the Size, clamped to Dattorro's 0.99. Decay diffusion 2 still follows Dattorro's rule from that gain.
  - **Moorer**: each comb's gain is g = 10^(−3·τ/T60), where τ is the comb's delay at the current Size. All six then fall at the same rate.
- Later, tempo sync adds new IDs (a sync switch and a note value) and the adapter turns the note into seconds from the host's tempo. `liv::dsp` only ever sees seconds, so nothing below the adapter changes.

## The Moorer reverb

### Signal flow

```
input L+R → mono sum → (granulator, in Pre) → Predelay
  → Early reflections (19 taps) ─────────────────────────── × Early ──┐
  → Late delay → Comb bank L (6 lowpass combs) → Allpass L ──┐        │
               → Comb bank R (6, delays + spread) → Allpass R ┴ Width ┴→ out L, R
→ Mix with the dry input
```

- The early reflections go to both channels alike.
- The late delay is the last tap time minus the shortest comb delay, both at the current Size. The shortest comb's first echo of the first tap then lands at the last tap time, as Moorer describes.
- **Width** mixes the two banks, as Freeverb does: left = a·L + b·R and right = a·R + b·L, with a = (1 + width)/2 and b = (1 − width)/2. At 1 each channel has its own bank; at 0 both get the average.
- The comb bank's sum is scaled by 1/6; the render tests check the loudness against the plate (see [Tests](#tests)).
- Two banks of six combs are Freeverb's answer to Moorer's mono design, not Moorer's own. This is said in the code too.

### Lowpass comb

A Loop, as in [domain-model.md](domain-model.md), "Loop": delay, damping (a one-pole lowpass with unity gain at DC), decay gain, fed back into itself. Its output is the delay's output.

This is Moorer's lowpass comb: his loop gain g2 = g·(1 − g1) with a lowpass 1/(1 − g1·z⁻¹) is the same as a unity-gain lowpass followed by a gain g. It is stable for 0 < g < 1 at every frequency, because the lowpass never exceeds unity gain.

### Description

```cpp
struct EarlyTap { Seconds time; Gain gain; };
struct CombSpec { Seconds delay; Hertz damping; };

struct MoorerDescription {
    std::array<EarlyTap, 19> early;
    std::array<CombSpec, 6> combs;
    AllpassSpec allpass;
    Seconds stereoSpread;
};

inline constexpr MoorerDescription moorerHall {
    .early = {{ { 0.0_s, Gain { 1.0f } }, { 0.0043_s, Gain { 0.841f } }, /* ... the 19-tap set */ }},
    .combs = {{ { 50_ms, Hertz { 5678.3 } }, { 56_ms, Hertz { 5359.8 } }, { 61_ms, Hertz { 5065.0 } },
                { 68_ms, Hertz { 4925.3 } }, { 72_ms, Hertz { 4790.5 } }, { 78_ms, Hertz { 4533.7 } } }},
    .allpass = { 6_ms, Coefficient { 0.7f } },
    .stereoSpread = samplesAt (23, 44100),
};
```

- The tap times and gains are Moorer's 19-tap set, as in the research's table.
- Moorer gives the comb filters as g1 = 0.24, 0.26, 0.28, 0.29, 0.30, 0.32 at 25 kHz. A one-pole with its pole at g1 has the cutoff fc = −ln(g1)·25000/(2π), which gives the cutoffs above. Storing cutoffs keeps the description valid at any rate. A test checks the conversion.
- The stereo spread is Freeverb's 23 samples at 44.1 kHz, about 0.52 ms.

### Checks on the description

`consteval bool isValid (const MoorerDescription&)`, enforced by `static_assert` as for the plate:

- tap times are non-negative and rise; gains are positive;
- every comb delay is at least 10 ms at the smallest Size (shorter ones sound like "the inside of a garbage can");
- no two comb delays are equal;
- every cutoff is positive; the allpass coefficient lies in (−1, 1);
- the longest time at the largest Size, plus the spread, fits the buffers.

### Parameters

| Parameter | Range | Default | Maps to |
| --- | --- | --- | --- |
| Damping | 1 kHz to 20 kHz | 18 kHz | the first comb's cutoff; the others keep Moorer's ratios to it. The top of the range turns damping off in every comb, as in the plate. |
| Size | 0.5 to 1.5 | 1 | scales the tap times, the comb delays, the allpass delay and the spread |
| Early | 0 to 1 | 1 | gain of the early reflections at the output |
| Width | 0 to 1 | 1 | see [Signal flow](#signal-flow) |

Moorer's own damping, about 5.7 kHz, is darker than the shared default of 18 kHz. Switching algorithms doesn't move a control, so the Moorer algorithm starts bright until Damping is turned down.

## The page

- An **Algorithm** selector in the header, beside Bypass, bound to `algorithm` like any choice.
- Each control or group that belongs to one algorithm is marked with the algorithms it shows in (`data-algorithms="plate"`). The page hides the others when Algorithm changes.
- A new **Moorer** group holds Early and Width.

The page has changed since: each algorithm now has a panel of its own. See [ui.md](ui.md).

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Lowpass comb | with damping off, an impulse returns every delay length, the k-th time at g^k |
| Lowpass comb | with damping on, high frequencies fall faster than low ones; DC falls at g per pass |
| Early reflections | at 25 kHz, the output of an impulse is the published taps, at their times and gains |
| Moorer | the cutoffs match −ln(g1)·25000/(2π) within 0.1 Hz |
| Moorer | at Size 1, damping off, Early 1: the first late echo arrives at the last tap time |
| Moorer | the tail's decay time (Schroeder backward integration, fitted from −5 to −35 dB) is within 10% of the decay time set, for 1, 2 and 5 s |
| Plate | the same measure, within 20%: the estimate ignores the allpasses inside the loops |
| Moorer | Width 0 gives the same left and right; Width 1 gives a tail whose left–right correlation is below 0.3 |
| Moorer | no NaN, no denormal and no growth across the full parameter range; silent within the decay time plus 1 s at 1 s decay |
| Algorithm crossfade | equal power across the fade; the old algorithm stops after 50 ms; an algorithm is reset before it fades in |

`render`:

- Switching Algorithm while noise plays gives no step larger than the signal's own largest step.
- With Mix at 1, the Moorer tail's RMS at the defaults is within 6 dB of the plate's.
- `algorithm`, `decayTime`, `early` and `width` are saved and restored.

`bindings`: 23 parameters (`decay` goes; `decayTime`, `algorithm`, `early` and `width` come), and `algorithm` has a combo-box relay.

Page: the Algorithm selector is bound; switching to Moorer hides Bandwidth, Input diffusion and Modulation and shows Early and Width; switching back reverses it.

## Changes to domain-model.md

- Open question 1 (decay control) is answered: a time in seconds, as above.
- The plate's Decay row in "Parameters" becomes the decay time.
- "Out of scope": the Moorer reverb moves into scope; the extension check's Moorer line points here.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- In the Standalone app's test player, both algorithms play, and switching between them while playing doesn't click.
- AGENTS.md's table says `Source/dsp/` holds the Moorer reverb too.
