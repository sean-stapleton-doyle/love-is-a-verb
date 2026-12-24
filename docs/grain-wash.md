# Grain wash: tone, diffusion, stereo history and Freeze send

## Goal

Make the grains' feedback build a wash rather than a pile of distinct grains, as Clouds and Beads do. Their source is in Émilie Gillet's eurorack repository (MIT licence): `clouds/dsp/granular_processor.cc` and `beads/dsp/granular_processor.h`.

Today the granulator ([grains.md](grains.md)) feeds back the cloud at full bandwidth, unsmeared and summed to mono. So each repeat is as bright and as grainy as the first, and the stereo image collapses. Freeze turns the Feedback knob off.

### In scope

1. **Tone**: a low-pass filter in the feedback path, so each repeat is darker than the one before (Beads' "media" settings do this).
2. **Diffusion**: four allpass filters a side on the cloud's output, which smear the grains' edges, as Clouds' Texture does above 75 %. Because the feedback taps the cloud after them, every pass is smeared again.
3. **Stereo history**: the history records left and right; grains read both, and the feedback stays in stereo.
4. **Freeze send**: while frozen, Feedback sends the cloud into the algorithm as well, so the frozen texture gets the algorithm's tail (Clouds turns its reverb up when frozen).

### Out of scope

- Saturation in the feedback path beyond the soft limit that is there. Beads soft-clips each pass; the soft limit already holds the level, and saturation can follow by ear.
- A high-pass that rises with Feedback (Clouds): the DC blocker stays the only high-pass.
- Lower sample rates, bit reduction or wow and flutter, as in Beads' media settings.
- Changing an algorithm's decay when frozen.

## Glossary

New rows for [domain-model.md](domain-model.md), "Granular":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Tone | The cutoff of the low-pass in the feedback path | Hz | feedback filter, damping |
| Diffusion | How much of the cloud passes through the allpass diffuser | 0 to 1 | texture, smear |
| Freeze send | While frozen, the share of the cloud sent into the algorithm as well | 0 to 1 | — |

## Signal flow

The cloud c is now stereo at every stage. The changes are in bold:

```
cloud      c = Diffuse (cloudGain · DcBlock (grains), d)
history_L ← src_L + SoftLimit (f · feedbackScale · Tone (c_L))
history_R ← src_R + SoftLimit (f · feedbackScale · Tone (c_R))
```

- **src** is the input (Pre, Parallel) or the wet (Post), left and right. It is no longer summed to mono.
- **Diffuse (x, d)** = x + d · (allpasses (x) − x), on each side.
- **Tone** is a one-pole low-pass on each side, in the feedback path only: the cloud that is heard isn't filtered, the repeats are.
- **SoftLimit** is linked: one level follower on the louder side, one gain for both, so the image doesn't move when it limits.

Grain amount, On, Order and the fades in [grains.md](grains.md) are unchanged. The Taps engine takes the place of the grains in this flow: [clouds-rings-beads.md](clouds-rings-beads.md), "Taps".

## Tone

- `grainTone`: 1 kHz to 20 kHz, skewed, centre 5 kHz, default 6 kHz. Shown in kHz ("6.0 kHz").
- At 20 kHz the filter passes the signal unchanged (the `OnePoleLowpass` bypass), so Tone at its top gives today's feedback.
- A one-pole low-pass, 6 dB an octave, so each pass takes a little more of the top: after n passes it is n poles.
- It is set once a block; a one-pole low-pass doesn't click when its cutoff moves.

## Diffusion

- `grainDiffusion`: 0 to 1, default 0.5. Shown in %.
- Four Schroeder allpasses in series on each side, coefficient 0.625, with Clouds' delays scaled from its 32 kHz to seconds:
  - Left: 3.94, 5.63, 8.41, 13.88 ms.
  - Right: 4.72, 6.41, 7.66, 12.66 ms.

  The two sides differ, so the diffuser also widens a centred grain. The comment in the code credits Clouds.
- It uses the `Allpass` stage in `Stages.h`, allocated in `prepare`.
- At 0 the cloud is bit-identical to today's (with the same stereo history).
- It sits before both the blend and the feedback tap, as in Clouds. The feedback is smeared again on every pass.
- Its 14 ms are left out of the tail length.

## Stereo history

- Two histories of 12 s, one a side: 18.4 MB of floats at 192 kHz, allocated in `prepare`.
- A grain reads both sides at the same position and rate. Its pan, p from −1 to 1, with s = sin (|p| · π/2) and k = cos (|p| · π/2):
  - Panned left: out_L = x_L + s · x_R, out_R = k · x_R.
  - Panned right: out_R = x_R + s · x_L, out_L = k · x_L.
  - Centred, each side reads its own channel.

  This keeps the power of uncorrelated sides; for a mono source (x_L = x_R) a hard-panned grain is 3 dB up on a centred one. Clouds pans stereo grains the same way, with linear gains.
- The fill-factor gain loses its √2: `cloudGain = 1 / √min (fill, 128)`. A centred grain of a mono source is then as loud as today.
- `feedbackScale` loses the pan term, since nothing is summed to mono: 1.5 / the envelope's RMS. The sustain point should stay near Feedback 2/3; the build measures it.
- The mono algorithms still take the average of the granulator's two outputs in Pre ([gerzon.md](gerzon.md), "Stereo input").

## Freeze send

- While frozen, the algorithm's input also gets s · c, where s = Feedback × the freeze level. The freeze level fades from 0 to 1 over the same 10 ms as the recording fades out, and back when Freeze goes off. So the send doesn't click.
- In every order:
  - Pre: algorithm in = (1 − a) · in + a · c + s · c.
  - Parallel: algorithm in = in + s · c.
  - Post: algorithm in = in + s · c, using the cloud of the sample before, since Post's cloud is made after the algorithm.
- An Order change doesn't trigger the send: the freeze level follows Freeze only, not the mute around an Order change.
- During the fades in Post the history still records part of the algorithm's output, which now holds the send. Since the recording level r and the freeze level are complementary, the loop gain is at most f · r · (1 − r) ≤ 0.25, so it can't run away.
- When frozen, Feedback no longer writes into the history (as now); it sets the send instead. The tail is infinite when frozen, as now.

## Parameters

| Parameter | ID | Range | Default | Shown |
| --- | --- | --- | --- | --- |
| Tone | `grainTone` (new) | 1 to 20 kHz, skewed, centre 5 kHz | 6 kHz | kHz |
| Diffusion | `grainDiffusion` (new) | 0 to 1 | 0.5 | % |

That gives 42 parameters. The new IDs become fixed once the plugin is released.

## The page

- Feedback card: Feedback and Tone.
- Shape card (now as [ui.md](ui.md) gives it): Envelope, Pan spray and Diffusion. With three controls it uses the compact knobs (`.group.three`).
- Tone shows "6.0 kHz"; below 1 kHz it would show Hz, though the range starts at 1 kHz.

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Tone | at 20 kHz the feedback is bit-identical to the filter-less path; at 2 kHz, after a burst with Feedback 0.8, the energy above 4 kHz falls faster pass by pass than the energy below 1 kHz |
| Diffusion | at 0 the cloud is bit-identical to the undiffused cloud; at 1 a steady noise cloud keeps its RMS within 1 dB; an impulse grain comes out spread over more than 10 ms |
| Stereo | a left-only input with pan spray 0 gives a cloud with nothing on the right (diffusion 0); a mono input centred gives the same level as before the change within 0.1 dB |
| Stereo | with Feedback 0.8, a left-only burst stays left: the right side's history stays below −60 dB of the left's (pan spray 0, diffusion 0) |
| Feedback | at Feedback 1 a burst sustains for 10 s and the history stays under the ceiling; at 0.5 it dies away (as now, with the stereo history) |
| Freeze send | with Freeze on, Feedback 0 sends nothing; Feedback f sends f · c once the 10 ms fade is over, in each order, compared sample for sample with a granulator and an algorithm run by hand |
| Freeze send | freezing and thawing a tone with Feedback 1 gives no step above the tone's own, in each order |
| Order | changing Order while frozen doesn't change the send |
| Granulator | no NaN, no denormal, no growth across the range, Tone and Diffusion at both ends |
| CPU | the full cloud of grains.md with the stereo history and diffusion 1, in Release; recorded in "Measurements" |

`render`: the two new parameters are saved and restored; two renders with Tone, Diffusion and Freeze set are sample-identical.

`bindings`: 42 parameters.

Page: the Feedback card has Tone; the Shape card has Diffusion and is compact; Tone shows "6.0 kHz".

## Changes to other docs

- [grains.md](grains.md): "Out of scope" no longer lists a stereo history or a tone control; the signal-flow formulas point here; "Freeze" mentions the send.
- [domain-model.md](domain-model.md): the glossary rows; the granulator section's history is stereo; the parameter table.
- [gerzon.md](gerzon.md): the history records the two sides, not their mono sum.
- [ui.md](ui.md): the Feedback and Shape cards.
- AGENTS.md: a link to this document.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- The full cloud with the stereo history and diffusion costs under 5 % of one core at 48 kHz in Release.
- In the Standalone app, with Bypass off: lowering Tone darkens the repeats more on each pass; Diffusion smears the grains into a wash; a stereo source keeps its image through the feedback; and freezing with Feedback up gives the frozen texture the algorithm's tail, without a click.

## Build notes

Where the build differs from the plan above, and why.

- **The feedback gain still counts the pan.** The plan dropped the pan term because nothing is summed to mono. But the crossfeed adds correlated power on every pass: at a pan spray of 0.7 the loop settles to 1.34 times the power a pass (+1.3 dB), whether the source was mono or wide. `feedbackScale` therefore also divides by the square root of that power, the larger eigenvalue of the pan's effect on the two sides' power and correlation (`Granulator::panPowerPerPass`). Without it, Feedback would sustain sooner as the pan spray went up.
- **Feedback sustains later with Diffusion between its ends.** The blend x + d · (allpasses (x) − x) partly cancels: noise falls 2.4 dB at Diffusion 0.5, in the output and on each pass. At 0 and 1 nothing is lost. Making up the loss would push some frequencies past the loop's gain, since the blend isn't flat, and they would ring; so it stays as Clouds has it. Tone takes level from each pass too. See "Measurements" for where each setting sustains.
- **The tail length is unchanged**: it still counts 1.5 × Feedback a pass, and is infinite from Feedback 2/3. Tone and Diffusion only shorten the real tail, so the reported one is never too short on their account.
- **Diffusion and the send's Feedback are ramped each sample**, over up to 20 ms, so moving either doesn't step.
- **The test runner takes a test's name** as a second argument, so the slow `dsp` tests can run side by side: `PluginTests dsp "Granulator"`.

## Measurements

From the tests in `tests/GranularTests.cpp` and `tests/RenderTests.cpp`, at 48 kHz:

| What | Result |
| --- | --- |
| A mean gain of 1 a pass, over 2 s, at pan spray 0, 0.7 and 1, for a mono and a wide source | the level moves by 0.3 to 0.6 dB |
| Tone 2 kHz: energy above 4 kHz against below 1 kHz, on passes 1, 2 and 3 | 8.5, −2.1, −8.4 dB |
| Diffusion against none, on noise | 0.00 dB at 1, −2.39 dB at 0.5 |
| Freezing, thawing and changing Order while frozen, with Feedback 1 on a tone | no step above 1.5 × the tone's own, in every order |
| The Freeze send in each order, at Feedback 0 and 0.6 | sample-identical to a granulator and an algorithm run by hand |

Where Feedback sustains: the cloud's level 29 s after a 0.5 s noise burst, less its level at 1 s. Other settings at their defaults; the mean of six seeds, measured outside the test suite.

| Diffusion | Tone | Feedback 0.6 | 0.67 | 0.75 | 0.85 | 1 |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 20 kHz | −85 dB | −30 dB | −3 dB | −1 dB | −1 dB |
| 0.5 | 6 kHz (the defaults) | −136 dB | −81 dB | −23 dB | +6 dB | +8 dB |
| 1 | 6 kHz | −110 dB | −53 dB | +2 dB | +5 dB | +4 dB |

CPU time per second of audio, in a Release build on an Apple M5 Pro, with Tone at 6 kHz and Diffusion 1, over three runs:

| Granulator | Live grains | ms per second of audio | Share of one core |
| --- | --- | --- | --- |
| The full cloud of [grains.md](grains.md) | 128 | 23.0 to 25.3 | 2.3 to 2.5% |
| The new defaults, Feedback 0.3 | 3 | 1.2 | 0.12% |

This is a measure, not a pass or fail check: timing varies between runs and machines.
