# Grains: on and off, order, and an atmospheric cloud

## Goal

Turn the granular pre-diffuser into a granular delay that you can switch on and off, place before, after or beside the mode, and push into long, layered, atmospheric textures.

Today the grains always feed the mode, are heard only through it, reach back at most 2 s, last at most 200 ms, and never feed back. Grain amount 0 is the only way to turn them off.

### In scope

- An **On** switch for the grains, separate from Grain amount, so the setting survives switching off.
- An **Order** choice: Pre (grains feed the mode, as now), Post (grains read the mode's output) and Parallel (grains beside the mode, heard directly).
- **Feedback**: the cloud is written back into its own history, through a soft limit, so grains of grains build into a wash.
- **Longer grains and reach**: grains up to 2 s; Position up to 6 s and its spray up to 2 s, so the cloud reaches up to 8 s back.
- **Reverse**: the chance that each grain plays backwards.
- **Freeze**: stops recording into the history, so the grains keep playing what was there.
- New defaults that sound like a granular delay when you switch the grains on.
- The class and its description renamed from pre-diffuser to granulator, since it no longer always comes first.
- The page: the On switch and the Order select in the bottom bar; Feedback, Reverse and Freeze in the Grains view.

### Out of scope for now

- Tempo sync of density or position.
- A graph for the Grains view.
- Making Bypass more visible on the page (offered separately).

A stereo history, a tone control on the feedback, a diffuser and a send into the mode while frozen came next: [grain-wash.md](grain-wash.md) describes them, and replaces what this document says about a mono history and mono feedback.

## Glossary

New rows for [domain-model.md](domain-model.md), "Granular":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Granulator | The history, emitter and cloud together, wherever they sit in the chain | — | granular delay, granular processor |
| Order | Where the granulator sits relative to the mode: Pre, Post or Parallel | — | routing, placement |
| Grain feedback | How much of the cloud is written back into the history with the source | 0 to 1 | regeneration |
| Reverse | The chance that a grain reads backwards | 0 to 1 | reverse probability |
| Freeze | Recording into the history stops; grains read what it holds | — | hold, capture |
| Reach | The furthest back a grain can start: Position plus its spray | s | — |

## Signal flow

Grain amount a is the share of the cloud in what follows the granulator, in every order. The cloud c is the grains' sum, after the DC blocker and the fill-factor gain, as now.

```
Pre:       history ← in
           to mode = (1 − a)·in + a·c          out = Mix (in, mode)

Post:      wet = mode (in)
           history ← wet
           wet′ = (1 − a)·wet + a·c            out = Mix (in, wet′)

Parallel:  history ← in
           wet = mode (in)
           wet′ = (1 − a)·wet + a·c            out = Mix (in, wet′)
```

With feedback f, the history records the source plus the limited cloud:

```
history ← source + SoftLimit (f · (c_L + c_R) / 2)
```

where the source is `in` (Pre, Parallel) or `wet` (Post), summed to mono. (Now each side is recorded and fed back on its own, through Tone: [grain-wash.md](grain-wash.md), "Signal flow".) The soft limit is the tape echo's `SoftLimiter` (knee 0.5, ceiling 1, release 0.2 s), so feedback at 1 sustains without running away.

- **Pre** is today's behaviour, and the default, so an old patch with the grains on sounds as it did, apart from the new defaults of new parameters (Feedback 0, Reverse 0, Freeze off).
- **Post** granulates the reverb or echo: the tail becomes grains. The wet's stereo image is summed to mono into the history; at Amount 1 the stereo comes from the pan spray alone.
- **Parallel** puts the grains beside the mode, so you hear them on their own, not smeared by the tail. At Amount 1 the wet side is grains only.
- In every order, the modes' crossfade, Mix and the dry path are as now.

## On and off

- **On** (`grainOn`, default off) switches the granulator. Grain amount no longer means off at 0, though 0 still gives no grains.
- Switching On fades the grains' share between 0 and Amount over the Amount smoother's time (as Amount itself fades now), so it doesn't click.
- While off, the emitter births no grains, the live grains finish, and the history keeps recording the source, so switching on has material at once. Feedback is not written while off.
- With On off, the output is bit-identical to the mode alone, in every order (today's test, kept and widened).

## Order changes

Changing Order fades the grains' share to 0 over 20 ms, switches, then fades it back to Amount over 20 ms. While the share is 0 the three orders give the same output (the mode alone), so the switch itself makes no step. The history is not cleared: in Post it holds the old source until it is overwritten.

## The cloud

### Ranges and defaults

| Parameter | ID | Range | Default (now) | Default (new) | Shown |
| --- | --- | --- | --- | --- | --- |
| On | `grainOn` (new) | off, on | — | off | toggle |
| Order | `grainOrder` (new) | Pre, Post, Parallel | — | Pre | select |
| Grain amount | `grainAmount` | 0 to 1 | 0 | 0.5 | % |
| Density | `grainDensity` | 1 to 200 grains/s | 50 | 12 | /s |
| Duration | `grainDuration` | 5 ms to 2 s (was 200 ms), skewed, centre 200 ms | 40 ms | 300 ms | ms, s |
| Position | `grainPosition` | 0 to 6 s (was 1 s), skewed, centre 500 ms | 50 ms | 400 ms | ms, s |
| Position spray | `grainPositionSpray` | 0 to 2 s (was 1 s), skewed, centre 200 ms | 20 ms | 300 ms | ms, s |
| Pitch | `grainPitch` | −12 to +12 st | 0 | 0 | st |
| Pitch spray | `grainPitchSpray` | 0 to 12 st | 0 | 0 | st |
| Envelope | `grainEnvelope` | Gaussian, Tukey, expodec, rexpodec | Tukey | Gaussian | select |
| Pan spray | `grainPanSpray` | 0 to 1 | 0.5 | 0.7 | % |
| Feedback | `grainFeedback` (new) | 0 to 1 | — | 0.3 | % |
| Reverse | `grainReverse` (new) | 0 to 1 | — | 0.25 | % |
| Freeze | `grainFreeze` (new) | off, on | — | off | toggle |

The plugin isn't released, so changing ranges and defaults is allowed (AGENTS.md). The new IDs become fixed once it is released. The new defaults are starting points, to tune by ear.

### Longer grains and reach

- The history grows from 2.5 s to 12 s: the furthest Position (6 s), plus its spray (2 s), plus a 2 s grain read backwards at the original pitch, which falls 2 × 2 s further behind as it plays. At 192 kHz that is 9.2 MB of floats, allocated in `prepare`.
- A grain whose rate and length can't fit at the drawn position is moved closer, as now; one that can't fit anywhere is refused and counted. Long grains at four times speed, forwards or backwards, are the ones moved.
- The cloud's capacity stays 128 grains. Long grains at high density fill it (2 s at 200/s is a fill factor of 400); then new grains are dropped and counted, as now. The fill-factor gain uses min (fill factor, 128), so the level doesn't fall when the cloud is full.
- `isValid (const GranulatorDescription&)` checks the history against the new limits.

### Reverse

Each grain is reversed with probability Reverse: its rate is −r instead of r. A reversed grain's read moves away from the write head by 1 + r samples a sample, so it starts nearer the head and ends further back. The read invariants (`readsInside`) already hold for negative rates; the emitter's bounds use the same travel, length × (1 − rate).

### Feedback

- The cloud's mono sum times Feedback goes through the soft limit and is added to the source as the history records it.
- The DC blocker sits inside the loop already (it is on the cloud's output), so feedback can't build up DC.
- At Feedback 1 with pitch 0, a steady cloud sustains near its own level; the soft limit holds it under 1. With Pitch at +12 st the repeats climb an octave each pass, the shimmer effect.
- Feedback is smoothed per block, as the other knobs.

### Freeze

- On: the history stops recording, and its write head stops, so every position is measured from the moment of freezing. Grains keep being born and read what the history holds.
- The recording fades out over 10 ms before the head stops, and fades in over 10 ms when Freeze goes off, so neither end clicks. During the fade-in the history mixes the new source with what it held.
- Feedback isn't written while frozen. It sends the cloud into the mode instead ([grain-wash.md](grain-wash.md), "Freeze send").
- With Freeze on, the tail is infinite.

## Tail length

The tail is the mode's tail plus the granulator's, when On is on:

- The granulator's reach: Position + spray + Duration (now as before, with the new ranges).
- With feedback f > 0, the reach times the passes to fall 60 dB, 3 / −log₁₀ f, capped at 60 s.
- Freeze on, or f = 1: infinite.
- Pre: the granulator's tail is added before the mode's. Post: after it. Parallel: the larger of the two.

## Processor

- `PreDiffuser` becomes `Granulator` (`Source/dsp/Granulator.h`), with `GranulatorDescription` and `liv::modes::granulator` (`Source/modes/Granulators.h`). The member order in `PluginEditor.h` is unchanged.
- The processor runs the granulator once a sample, in the place its Order says, with no allocation, lock or wait. In Post and Parallel it runs after the modes' crossfade.
- The Gerzon mode's stereo input in Pre is kept: each channel gets the cloud's own side.
- Bypass resets the granulator, as now.
- A render's copy gives the same samples, as now: the emitter's seed is fixed.

## The page

- **Bottom bar**: Mode, the Grains button, then an **On** toggle and the **Order** select, then the summary, then Bypass. The summary reads "off" when On is off; otherwise the order and three values, for example "Post · 50 % · 12 /s · 300 ms".
- **Grains view**: five groups.
  - Cloud: Amount, Density, Duration, Timing.
  - Source: Position, Spray, Freeze.
  - Pitch: Pitch, Spray, Reverse.
  - Shape: Envelope, Pan spray.
  - Feedback: Feedback.
  The cards share the width; any card with three controls uses the compact knobs (`.group.three`), as the tape echo's Levels card does.
- Duration, Position and Spray show seconds from 1 s up ("1.20 s"), milliseconds below.
- The new toggles use the pressed style in [ui.md](ui.md).

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Description | `isValid (granulator)` holds; a history too short for 6 s + 2 s + a reversed 2 s grain fails |
| Emitter | Reverse 0 births no reversed grain; Reverse 1 births only reversed ones; Reverse 0.25 reverses 25% within 2 points over 10,000 grains; no grain breaks the read invariants |
| Emitter | at Duration 2 s, Position 6 s and spray 2 s, forwards and reversed at ±24 st, no grain breaks the read invariants |
| Cloud | at 200 grains/s and 2 s the cloud holds 128 grains and counts the drops; the output level stays within 3 dB of the level at 64 grains |
| Feedback | at Feedback 0 the history holds only the source, sample for sample; at Feedback 1 a burst sustains for 10 s and the peak stays under the soft limit's ceiling plus the source |
| Feedback | at Feedback 0.5 a burst's level falls over time |
| Freeze | after Freeze, the history doesn't change; grains still play; the output before and after the 10 ms fades has no step larger than the signal's own |
| Order | with On off, each order gives the mode's output exactly |
| Order | Pre at Amount 1 gives the mode fed by the cloud; Post at Amount 1 gives the cloud of the mode's output; Parallel at Amount 1 gives the cloud of the input |
| Order | changing Order while noise plays gives no step larger than the signal's own |
| On | switching On while noise plays gives no step larger than the signal's own |
| Granulator | no NaN, no denormal and no growth across the parameter range, Feedback up to 1 |
| CPU | 128 live grains of 2 s, with feedback, at 48 kHz in Release; recorded in "Measurements" |

`render`:

- The tail length with the grains on: Pre and Post add the granulator's tail; Freeze gives infinite.
- The five new parameters are saved and restored.
- Two renders with the grains on, feedback and reverse are sample-identical.

`bindings`: 40 parameters; `grainOrder` has three choices.

Page: the On toggle sets `aria-pressed` and the summary reads "off" when it's off; the Order select lists Pre, Post, Parallel; the Grains view has five groups with the new controls; Duration shows "1.20 s" at 1200 ms.

## Changes to other docs

- [domain-model.md](domain-model.md): the glossary rows above; "The granular pre-diffuser" becomes "The granulator", pointing here for the orders, feedback, reverse and freeze; the parameter table takes the new ranges.
- [gerzon.md](gerzon.md), [moorer.md](moorer.md), [audition.md](audition.md): "pre-diffuser" becomes "granulator" where they name it.
- [ui.md](ui.md): the bottom bar's On and Order, the five grain groups, the summary.
- AGENTS.md: the dsp row names the granulator; a link to this document.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- 128 live grains with feedback cost under 5% of one core at 48 kHz in Release; the measurement is recorded here.
- In the Standalone app's test player, with Bypass off: the On switch turns the grains on and off without a click; each Order sounds different (Post granulates the tail, Parallel is heard dry of the tail); Feedback builds a wash and stays bounded at 1; Reverse and Freeze do what they say.

## Build notes

Where the build differs from the plan above, and why.

- **Feedback is up to 1.5 a pass.** The cloud's level varies with the envelope and the pan spray, so the fed-back cloud is first scaled by 1 / (the envelope's RMS × √(the pan spray's power)); Feedback then sets the mean gain per pass, 1.5 × Feedback. At a mean gain of 1 a random, sparse cloud still drifts down, and gaps in a sparse cloud let it die out, so a gain of 1 doesn't sustain. With 1.5 at the top, the cloud sustains from about Feedback 2/3, and the soft limit holds the history under 1. The tail length follows: infinite once 1.5 × Feedback reaches 1, and 3 / −log₁₀ (1.5 × Feedback) passes below that.
- **Freeze fades from silence.** The recording fades out over 10 ms, then the head stops; when Freeze goes off, the head moves again and the recording fades in from silence over 10 ms. It doesn't mix the new source with the held content: the held content is behind the head by then, so there is nothing at the head to mix with.
- **Frozen grains still move.** While the head is stopped, each grain's read moves through the held content at its own rate, as it does with the head running. Without that, a grain at the original pitch read one sample over and over, and the DC blocker removed it.
- **An Order change also mutes the recording.** The 20 ms fade of the share alone left a step in the history where Post or Parallel switched its source, and the cloud played that step back as a click (0.17 and 0.30 against a tone whose own largest step is under 0.06). The history's recording now fades out with the share and back in after the switch, so the seam is silent.
- **The cloud's output isn't limited**, only the fed-back part. With long Tukey grains at Feedback 1 its peak reached about 2.4 in the tests; the mode's own levels and Mix follow it.
- **The processor exposes its grain settings** (`currentGrainSettings`) so the render tests can build a granulator of their own and compare it sample for sample with each order.

## Measurements

These are from before the stereo history; [grain-wash.md](grain-wash.md), "Measurements", has the later ones.

From the tests in `tests/GranularTests.cpp` and `tests/RenderTests.cpp`:

| What | Result |
| --- | --- |
| Feedback 1, the new defaults, after a 0.5 s noise burst | cloud RMS 0.101 over the second from 1 s, 0.051 over the second from 9 s; history peak 1.000 |
| Feedback 0.5 | the burst dies away |
| 2 s grains: a full cloud (128 live, at 200/s) against 64 live (at 32/s) | −0.28 dB; −5.22 dB without the cap on the fill-factor gain |
| Freezing and thawing a tone | no step above the tone's own; 0.0457 against a limit of 0.0384 without the 10 ms fades |
| Switching On and changing Order on a tone | no step above 1.5 × the tone's own, in every order |
| Pre, Post and Parallel at Amount 1 and Mix 1 | sample-identical to a granulator and a mode run by hand |

CPU time per second of audio at 48 kHz, in a Release build on an Apple M5 Pro, over 10 s of noise (the test "CPU time per second of audio" in `tests/GranularTests.cpp`):

| Granulator | Live grains | ms per second of audio | Share of one core |
| --- | --- | --- | --- |
| Full cloud: 2 s grains at 200/s, Feedback 0.6, Reverse 0.25, Pitch spray 3 st | 128 | 14.8 | 1.5% |
| The new defaults, Feedback 0.3 | 3 | 0.6 | 0.06% |
| Plate, for comparison | — | 1.2 | 0.1% |

This is a measure, not a pass or fail check: timing varies between runs and machines.
