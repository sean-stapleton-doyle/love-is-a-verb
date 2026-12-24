# The FDN reverb

## Goal

Add a third algorithm, a feedback delay network (FDN) in the style of Stautner and Puckette (1982) with Jot's equal-decay attenuation (1991–1992). It is the hall-class algorithm in the research's mapping: long, smooth tails whose decay time holds at every frequency set.

The research is in [Reverb_Design_Research.md](Reverb_Design_Research.md): "Stautner and Puckette: the feedback delay network" and "Jot: equal decay for every algorithm". The terms, layers and rules are those of [domain-model.md](domain-model.md), and the algorithm parameter, the shared controls and the switching are those of [moorer.md](moorer.md). This document adds to them and doesn't repeat them.

### In scope

- **FDN**, a third choice of `algorithm` (index 2), switched with the same 50 ms crossfade.
- The FDN reverb: 16 delay lines, a 16×16 Hadamard feedback matrix, a Jot absorption filter per line, early reflections, and two output taps for stereo.
- Modulation of every line's length, by the existing Modulation depth and rate.
- Early and Width, shared with the Moorer algorithm.
- The page: the FDN choice, and the controls it shares shown in it.

### Out of scope for now

- **Gerzon's network.** His two-stage design (short delays and a variable matrix, then long delays, inside a feedback modification that holds the dry path) is a different structure with its own controls, so it is the next algorithm, not an option here. It will reuse this build's delay lines, matrix and absorption filters.
- Separate decay times for bass and treble (Jot's two-band or three-band filters). Damping gives one corner; see [Damping](#damping).
- A tone-correction filter after the network (Jot's T(z)).
- New parameters. The FDN uses only controls that exist.
- Tempo sync, tuning by ear and other early patterns, as in [moorer.md](moorer.md).

## Glossary

Added to [domain-model.md](domain-model.md), "Glossary":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| FDN | Delay lines whose outputs return to their inputs through a matrix | — | feedback delay network, Jot reverb |
| Feedback matrix | The N×N matrix that mixes the lines' outputs back into their inputs; orthogonal, so it keeps energy | — | mixing matrix, A, G |
| Hadamard matrix | An orthogonal matrix whose entries are all ±1/√N; every line feeds every other equally | — | — |
| Absorption filter | The filter on one line that sets how much that line loses per pass, at each frequency, so that every line falls at the same rate per second | gain, hertz | attenuation filter, G_i(z) |
| Half-decay frequency | The frequency at which the decay time is half the Decay control's time | hertz | — |

## The algorithm parameter

`algorithm` gains a third choice: **FDN** (index 2). Plate and Moorer keep 0 and 1.

The shared controls change as follows; the rest of the table in [moorer.md](moorer.md), "The algorithm parameter", stays:

| Control | ID | Algorithms |
| --- | --- | --- |
| Damping | `damping` | all; in the FDN it is the half-decay frequency (see [Damping](#damping)) |
| Modulation depth, rate | `modulationDepth`, `modulationRate` | Plate, FDN |
| Early | `early` | Moorer, FDN |
| Width | `width` | Moorer, FDN, Gerzon ([gerzon.md](gerzon.md)) |

The parameter count stays 23. Only `algorithm`'s choices grow.

## The FDN reverb

### Signal flow

```
input L+R → mono sum → (granulator, in Pre) → Predelay
  → Early reflections (19 taps) ──────────────────────────────── × Early ──┐
  → Late delay → × b_i into each of 16 lines                               │
       line i: delay (modulated) → absorption filter_i → s_i               │
       s → Hadamard matrix → back into the lines                           │
       left = Σ cL_i s_i, right = Σ cR_i s_i ─────────────────── Width ────┴→ out L, R
→ Mix with the dry input
```

- Each sample, every line is read, filtered and fed through the matrix; the matrix's outputs, plus the input times b_i, are written back. A pass around line i is exactly its delay, as in the lowpass comb.
- The early reflections and the late delay are those of the Moorer algorithm: the same 19-tap pattern, and a late delay of the last tap time minus the shortest line, both scaled by Size.
- b, cL and cR are sign patterns of ±1: b is all ones with alternating signs, cL and cR are two rows of the 16×16 Hadamard matrix other than the first. cL and cR are orthogonal, so the two channels' tails are uncorrelated at Width 1. Width mixes them as in the Moorer algorithm.
- The output is scaled by a constant, chosen so that the tail's RMS at the defaults is within 6 dB of the plate's; the render tests check it.

### Feedback matrix

The 16×16 Hadamard matrix, H₁₆/4, applied as a fast Walsh–Hadamard transform: 64 additions and one scale per sample, no multiplications by entries.

- It is orthogonal, so with no absorption the network is lossless: a test checks that energy is kept to rounding error (the research's stability check 9).
- Every entry has the same magnitude, so each line feeds every other equally. Jot names this the maximum-diffusion limit; a Householder matrix of size 16 keeps 7/8 of each line in itself and diffuses far less.

### Delay lines

Sixteen lines from 30 ms to 100 ms, spaced geometrically, each rounded to a prime number of samples at 48 kHz:

| Line | Samples at 48 kHz | ms |
| --- | --- | --- |
| 1–4 | 1439, 1559, 1693, 1831 | 29.98, 32.48, 35.27, 38.15 |
| 5–8 | 1987, 2153, 2333, 2521 | 41.40, 44.85, 48.60, 52.52 |
| 9–12 | 2741, 2963, 3209, 3491 | 57.10, 61.73, 66.85, 72.73 |
| 13–16 | 3769, 4091, 4423, 4799 | 78.52, 85.23, 92.15, 99.98 |

- These lengths are derived here, not taken from a source. Stautner and Puckette's four lines were 66 to 97 ms; Jot and the research's mapping call for 8 to 16 lines for a hall.
- The total is 0.94 s, so the network has about 0.94 algorithms per hertz, below Schroeder's 3. Modulation hides the gap, as in Stautner and Puckette; Size 1.5 raises it to 1.4.
- Primes keep the lines from sharing echoes at Size 1 and 48 kHz. At other rates and Sizes the lengths round to whole samples and may share factors; the tests measure the result, not the arithmetic.

### Decay

Jot's rule: line i, of length m_i seconds at the current Size, has the DC gain g_i = 10^(−3·m_i/T60), where T60 is the Decay control. Every line then loses the same number of decibels per second, so every algorithm of the network decays at the same rate. This is the Moorer comb's formula (`decayGainForLoop`), and it is recomputed whenever Size or Decay changes.

### Damping

Damping is the **half-decay frequency**: the frequency at which the decay time is half of Decay. At 20 kHz, damping is off, as in the other algorithms.

Each line's absorption filter is a one-pole lowpass with unity gain at DC, followed by g_i. Its coefficient is solved per line so that its gain at the half-decay frequency f_h is g_i: the loop then loses twice as many decibels per pass there as at DC, which halves the decay time. Because the solution depends on the line's length, every line has the same decay time at f_h, which a single cutoff for all lines (as in the Moorer combs) doesn't give.

With p = 1 − a the one-pole's pole, c = cos(2π f_h/fs) and |H(f_h)| = g:

p = ((1 − g²c) − √((1 − g²c)² − (1 − g²)²)) / (1 − g²)

Above f_h the decay keeps shortening, at the one-pole's slope. This is Jot's first-order method with its two matched points moved from DC and Nyquist to DC and f_h, so that the control keeps its meaning in hertz.

The meaning differs from the Moorer's Damping, which is its first comb's cutoff. Both make the tail darker as they fall, and both are off at 20 kHz.

### Modulation

Every line's read position moves by a sine, as in Stautner and Puckette, who jittered their four lines by 0.6 to 1.7 ms:

- The excursion at Depth 1 is 0.5 ms, the plate's.
- Line i runs at Rate × r_i, with r_i spread from 0.7 to 1.3, and starts at phase i/16, so no two lines move together.
- The read is linearly interpolated. With Depth at 0 the lines read whole samples and the network is exactly unmodulated.

### Description

```cpp
inline constexpr std::size_t fdnLines = 16;

struct FdnDescription {
    std::array<EarlyTap, moorerEarlyTaps> early;
    std::array<units::Seconds, fdnLines> delays;
    units::Seconds excursion;              // at Modulation depth 1
    std::array<double, fdnLines> rateRatios;
};

inline constexpr FdnDescription fdnHall { /* moorerHall's taps, the delays above, 0.5 ms, 0.7..1.3 */ };
```

### Checks on the description

`isValid (const FdnDescription&)`, enforced by `static_assert`:

- the early taps pass the Moorer's checks;
- every delay is at least 10 ms at the smallest Size, the delays rise, and no two are equal;
- the excursion is positive and smaller than the shortest delay at the smallest Size;
- every rate ratio is positive;
- the longest delay at the largest Size, plus the excursion, fits the buffers.

## Switching

The switching of [moorer.md](moorer.md), "Switching", with one change. The Moorer and FDN algorithms have the same early reflections, including the tap at 0 ms, which is the input itself. Across a fade between them those parts are one signal, and an equal-power fade would raise them by up to 3 dB halfway through. So each algorithm returns its early reflections apart from its late reverb (`WetParts`), and the fade mixes the early parts linearly (gains summing to 1) and the late parts with equal power. The plate has no separate early part; its output is all late.

## The page

- The Algorithm selector lists Plate, Moorer and FDN.
- The Modulation group shows in Plate and FDN (`data-algorithms="plate fdn"`).
- The group that holds Early and Width shows in Moorer and FDN, and is renamed from "Moorer" to "Space", since it no longer belongs to one algorithm.

The page has changed since: each algorithm now has a panel of its own. See [ui.md](ui.md).

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Hadamard | the fast transform equals the matrix product; applying it twice gives the input back; it keeps a vector's energy to 1e−6 |
| FDN | with no absorption (every g_i = 1) and no input after an impulse, the network's energy stays within 1e−4 of its start over 1 s |
| Absorption filter | for lines of 30 ms and 100 ms and decay times of 1 and 5 s: the gain is g_i at DC and g_i² at f_h, within 1e−4, both from the formula and measured with a sine |
| FDN | the broadband decay time (Schroeder backward integration, −5 to −35 dB) is within 10% of Decay at 1, 2 and 5 s, Damping off, Depth 0 |
| FDN | with Damping at 2 kHz, the decay time in a third-octave band around 2 kHz is within 20% of half of Decay, and in the third-octave around 250 Hz within 20% of Decay. The band is a band-pass run three times: with a single two-pole band-pass, the slower bass outside the band takes over the end of the tail and the measure reads long |
| Algorithm crossfade | across a fade the linear gains sum to 1 and the equal-power gains keep power; early reflections that are the same in both algorithms pass through unchanged |
| FDN | at Size 1, Early 0, the first late echo arrives at the last tap time |
| FDN | Width 0 gives the same left and right; Width 1 gives a tail whose left–right correlation is below 0.3 |
| FDN | with Depth 0, two runs with different Rates give the same output |
| FDN | no NaN, no denormal and no growth across the full parameter range; silent within the decay time plus 1 s at 1 s decay |

`render`:

- Switching between any two of the three algorithms while noise plays gives no step larger than the signal's own largest step.
- With Mix at 1, the FDN tail's RMS at the defaults is within 6 dB of the plate's.
- The tail length is the FDN's when it is active.

`bindings`: 23 parameters; `algorithm` has three choices, the last "FDN".

Page: switching to FDN shows the Modulation and Space groups and hides Bandwidth and Diffusion; the Space group's legend says "Space".

## Changes to other docs

- [domain-model.md](domain-model.md): the glossary rows above; "Out of scope" moves the FDN into scope and points here.
- [moorer.md](moorer.md): the algorithm table notes that Early, Width and Modulation are shared with the FDN, pointing here.
- AGENTS.md: `Source/dsp/` holds the FDN; a link to this document.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- In the Standalone app's test player, all three algorithms play, and switching between any two while playing doesn't click.
- The FDN's CPU time per second of audio, and the plate's, are measured over 10 s of noise and given in the build report. This is a measure, not a pass or fail check: timing varies between runs and machines.
