# Gerzon's two-stage network

## Goal

Add a fourth algorithm, Michael Gerzon's two-stage unitary network (Studio Sound, January 1972, fig. 5): a short-delay unit and a long-delay unit in series, each wrapped in a feedback loop, with a third loop around both. It is a true stereo reverb: the left and right inputs feed the network's two channels. **Spread** sets how fast the reverberation moves from the input's side across the image, and **Balance** sets how much dry sound the network passes, with little change in decay time.

The research is in [Reverb_Design_Research.md](Reverb_Design_Research.md), "Gerzon: orthogonal matrix feedback and unitary networks". The figure and the numbers below were read from the article's page images (`docs/Studio-Sound-1972-01.pdf`, pages 24 to 26). The terms, layers and rules are those of [domain-model.md](domain-model.md), [moorer.md](moorer.md) and [fdn.md](fdn.md); this document adds to them and doesn't repeat them.

### In scope

- **Gerzon**, a fourth choice of `algorithm` (index 3), switched with the same crossfade.
- Stereo input for this algorithm, with the grains added to each channel at their own pan.
- The network of fig. 5 in its simplest stereo form: two channels, four delay lines.
- Two new controls, Spread and Balance; Width shared with the Moorer and FDN.
- The page: the Gerzon choice and a group for its controls.

### Out of scope for now

- Gerzon's bass step filter (a longer decay in the bass on the long lines). Damping gives one corner, as in the FDN.
- Modulation. Gerzon's tape units had wow and flutter, which he says smears the treble's position. It could come later as era colour.
- More than two channels or four lines (his quadraphonic versions).
- Stereo input for the other algorithms. They keep their mono sum.
- Tempo sync and tuning by ear, as in [moorer.md](moorer.md).

## Glossary

Added to [domain-model.md](domain-model.md), "Glossary":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Unitary circuit | An N-channel circuit that keeps the energy of every input: the N-channel version of an allpass | — | unitary network, lossless, colourless |
| Feedback modification | A unitary circuit U wrapped in a loop of gain g: output −g·input + (1 − g²)·U's output. The result is unitary | — | Schroeder–Logan allpass, generalised allpass |
| Unit | One feedback modification around delay lines and a matrix: Gerzon's boxes 2 and 4 | — | colourless reverb unit |
| Spread | The angle of the short unit's rotation matrix: how fast echoes leave their input channel | 0 to 1, as 0° to 45° | θ, cross-coupling |
| Balance | The share of reverberation in the network's output, from Gerzon's 36% to 100% | 0 to 1 | direct-to-reverberant ratio, h |

## The algorithm parameter

`algorithm` gains a fourth choice: **Gerzon** (index 3).

| Control | ID | Algorithms |
| --- | --- | --- |
| Predelay, Decay, Damping, Size, Mix, Grains | as before | all |
| Width | `width` | Moorer, FDN, Gerzon |
| Spread | `spread` (new) | Gerzon |
| Balance | `balance` (new) | Gerzon |

The parameter count goes from 23 to 25.

## Stereo input

- The other algorithms keep their mono sum, exactly as now.
- The Gerzon algorithm takes the left and right inputs. The granulator gets a stereo call: its history records each side ([grain-wash.md](grain-wash.md), "Stereo history"), and its cloud's left and right outputs (with their pan spray) are mixed into each channel at Grain amount. A DC blocker per channel replaces the one on the sum.
- Each sample the granulator runs once. The mono algorithms get the average of its left and right outputs.
- The predelay is one per channel.

## The network

### Signal flow (Gerzon's fig. 5, two channels)

```
in L, R → (granulator in Pre, stereo) → Predelay ×2
  → Box 5: feedback modification, gain h, around
       Box 2: feedback modification, gain f, around
           Box 1: two short delays (U), then the rotation V(Spread)
       → Box 4: feedback modification, gain g, around
           Box 3: two long delays (W), then the rotation X (45°)
  → Width → out L, R
→ Mix with the dry input
```

Each box is unitary, so the whole network is: its output has the input's energy, with a flat frequency response. The reverberation comes from the loops; Balance sets how much of the input passes straight through.

### Feedback modification

Gerzon's form (fig. 4a), for an N-channel unitary circuit U and a loop gain g: w = x + g·U(w), y = −g·x + (1 − g²)·U(w).

This build uses its normalised form: w = s·x + g·U(w), y = −g·x + s·U(w), with s = √(1 − g²). For one gain shared by every channel the two have the same input and output (the inside is scaled by s). The normalised form stays unitary when each channel has its own gain, because the junction [[−G, S], [S, G]] is orthogonal for any diagonal G with |g_i| < 1. That is what lets each line take its own gain for equal decay, as in the FDN. This step is derived here, not stated by Gerzon.

### Delay lines and matrices

| Unit | Lines, samples at 48 kHz | ms | Matrix |
| --- | --- | --- | --- |
| Short (box 1) | 977, 1187 | 20.35, 24.73 (average 22.5) | V: rotation by θ = 45° × Spread |
| Long (box 3) | 4283, 5323 | 89.23, 110.90 (average 100) | X: rotation by 45° |

- Gerzon gives the averages, about 20 ms and 100 ms, and says the simplest stereo version is two channels with four incommensurable lines. The lengths are derived here: near those averages, unequal and prime in samples at 48 kHz. Size scales them.
- The short lines average 22.5 ms rather than 20, so that both stay at least 10 ms at Size 0.5, the floor every loop in the plugin keeps.
- Spread at 0 makes V the identity: the short unit is two separate mono units. Gerzon: 1° to 2° sounds like two rooms joined by a doorway; below about 20° the echoes stay near the input's side before spreading, like early reflections near the source; 45° spreads fastest.
- X stays at 45°, so the long unit always mixes the channels.

### Decay

**Decay sets the late tail.** The network's decay has two slopes, and only the late one follows the controls.

What the build found (the measurements are in `love-is-a-verb-logs/gerzon-decay-map.log` and `gerzon-decay-grid.log`):

- With every line's gain set by Jot's rule from one inner time T′ (f_i = 10^(−3·m_i/T′) on the short lines, g_i the same on the long), each unit's own loop falls at T′. The outer loop sends the output back through both units and draws the network's resonances closer to the unit circle, so the late tail is longer than T′, by up to (1 + |h|)/(1 − |h|).
- The first 10 dB falls at a rate fixed by the structure, whatever T′ is: about 1 s at Balance 1, 1.5 s at Balance 0.5 and 4 s at Balance 0, all at Size 1 and scaled by Size. This early slope is the algorithm's character.
- Below Balance 1 the late tail has a **floor**: the outer loop alone rings like a comb of gain D around the units' 122.5 ms average loop, so the tail can't be shorter than 3 × 0.1225 s / −log₁₀ D, at Size 1. That is 3.8 s at Balance 0, 1.7 s at 0.25, 0.9 s at 0.5 and 0.5 s at 0.75. Below it, Decay gives the floor.
- The tail also has a top: about 25 s at Balance 0.75 and above, longer at lower Balance. At Balance 1, Decay settings above 25 s give 25 s.

So the inner time is found from a **measured table** of the late tail (−35 to −55 dB, as an RT60) against T′ and Balance, at Size 1 and 48 kHz, written in `Source/algorithms/Gerzons.h` beside the delays it was measured with. Each block, the network inverts it for the Decay and Balance set. Size scales every time, so the table at Size 1 serves every Size: at Size k the inner time is k times the one found for Decay / k. The estimate the network gives the host is the late tail it can really reach.

Gerzon sets the decay instead by trading f against g with their product fixed (fg = 0.5 gave about 1.5 s to 3 s). Per-line gains are used here so that every line, and Damping, behaves as in the FDN.

### Damping

Each line's loop gain is the FDN's absorption filter: a one-pole lowpass then g_i, solved so that the decay time at the Damping frequency is half of Decay. The −g·x and s terms use the DC gain.

This leaves the units slightly coloured at high frequencies, because the loop gain is no longer a constant. Gerzon accepts the same for his step filter: a minimum-phase filter with "slight colour" rather than the phase compensation unitarity would need.

### Balance

The network's direct gain is D = (a − h)/(1 − a·h) on each channel, where a = f_i·g_i is the two units' direct gains multiplied. Balance sets D; h is solved from it for each channel: h = (a − D)/(1 − a·D).

- D = 0.8 × (1 − Balance). Balance 1, the default, gives D = 0: the network passes no dry sound. Balance 0 gives D = 0.8, so 1 − D² = 36% of the output's energy is reverberation, which is the lower end of Gerzon's example (h from 0.5 to −0.5 with f = g = 0.71).
- The page shows Balance as that share: "36 % reverb" to "100 % reverb". Spread shows as its angle, 0° to 45°.
- Balance moves the late tail's floor (see [Decay](#decay)): lower Balance, longer minimum tail.
- The dry sound inside the network is separate from Mix, which still blends the plugin's dry input.

### Solving the outer loop

The outer loop has no delay of its own: the units' direct paths (−f, then −g) pass straight through. Each sample, every unit's delayed part is read first, then the loop is solved: w₅ = (s_h·x + h·e)/(1 − h·a), with e the delayed part of the two units' output. Then the units' inputs and lines are written. This is the same read-then-write order as the other algorithms, with no extra delay added.

### Description

```cpp
struct GerzonDescription {
    std::array<units::Seconds, 2> shortDelays;   // box 1
    std::array<units::Seconds, 2> longDelays;    // box 3
    double longAngleDegrees;                     // X: 45
    double largestSpreadDegrees;                 // V at Spread 1: 45
    float smallestBalanceDirect;                 // D at Balance 0: 0.8
};

inline constexpr GerzonDescription gerzonStereo { /* the table above */ };
```

### Checks on the description

`isValid (const GerzonDescription&)`, enforced by `static_assert`:

- every delay is at least 10 ms at the smallest Size, and fits the buffers at the largest (the check that moved the short lines to 22.5 ms);
- within a unit, the two delays differ;
- every long delay is longer than every short delay;
- the angles lie in [0°, 90°]; the direct gain at Balance 0 lies in [0, 1).

## Width

As in the Moorer and FDN algorithms: left = a·L + b·R, right = a·R + b·L, with a = (1 + width)/2 and b = (1 − width)/2.

## The page

- The Algorithm selector lists Plate, Moorer, FDN and Gerzon.
- A new **Gerzon** group holds Spread and Balance, shown in the Gerzon algorithm only.
- Width moves to where it shows in Moorer, FDN and Gerzon. Early stays in Moorer and FDN.

The page has changed since: each algorithm now has a panel of its own. See [ui.md](ui.md).

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Feedback modification | with one gain shared by both channels, the normalised form's output equals Gerzon's form's, sample for sample within 1e−6 |
| Feedback modification | with a different gain per channel and damping off, an impulse's output energy equals its input energy within 1e−3 after the tail has gone |
| Gerzon network | with Damping off, the whole network keeps energy: a burst's output energy equals its input energy within 1e−3, at Spread 0, 0.5 and 1 and Balance 0 and 1 |
| Gerzon network | Balance 1: the output at the input's own sample is 0. Balance 0: it is 0.8 × the input |
| Gerzon network | the late tail (−35 to −55 dB) is within 15% of Decay wherever Decay is above the floor: Decay 1, 2, 5 and 10 s at Balance 1; 2 and 5 s at 0.5; 5 s at 0; 10 s at 0.25; 2 s at Sizes 0.5 and 1.5; 4 s at Balance 0.75 and Size 1.5. The early slope is reported |
| Gerzon network | below the floor (Decay 0.3 s at Balance 0 and 0.5), the late tail and the estimate are the comb formula's floor, within 15% |
| Gerzon network | Spread 0, Width 1, an impulse into the left only: for the first 50 ms the right output is below the left by at least 20 dB. At Spread 1 the gap is smaller |
| Gerzon network | Width 0 gives the same left and right |
| Gerzon network | no NaN, no denormal and no growth across the full parameter range; silent within the decay time plus 1 s at 1 s decay |
| Granulator | with centred grains, the stereo call's average equals the mono call's output within 1e-5 |

`render`:

- Switching between Gerzon and each other algorithm while noise plays gives no step larger than either algorithm's own.
- With Mix at 1, the Gerzon tail's RMS at the defaults is within 6 dB of the plate's.
- A left-only input in the Gerzon algorithm reaches the right channel; in the plate it is the mono sum, as before.
- `spread` and `balance` are saved and restored.

`bindings`: 25 parameters; `algorithm` has four choices, the last "Gerzon".

Page: switching to Gerzon shows Spread, Balance and Width and hides Early, Modulation, Bandwidth and Diffusion.

## Changes to other docs

- [domain-model.md](domain-model.md): the glossary rows above; "Out of scope" drops Gerzon's network; the extension check's Gerzon line points here.
- [moorer.md](moorer.md) and [fdn.md](fdn.md): Width is shared with the Gerzon algorithm.
- [Reverb_Design_Research.md](Reverb_Design_Research.md), "Items to confirm": fig. 5 was read from the page image; note what it confirmed.
- AGENTS.md: `Source/dsp/` holds Gerzon's network; a link to this document.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- In the Standalone app's test player, the Gerzon algorithm plays, a panned source stays on its side at Spread 0 and spreads at Spread 1, and switching to and from it doesn't click.
