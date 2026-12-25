# Ambient: a reverb that blooms and shimmers

## Goal

An eighth algorithm for soundscapes. A note swells in slowly, circulates in a wide tank that never quite sits still, and climbs in octaves as it fades.

The other seven algorithms start at once, keep the pitch they are given and stop at 30 s. They also share one Decay whose default is 2 s, so switching to any of them first sounds like a room. This algorithm has its own Decay and Tone, so it sounds like itself as soon as it is chosen.

### In scope

- **Bloom**: the sound swells in over up to 4 s.
- **Shimmer**: part of the tail is shifted up (or down) on every pass round the tank.
- **Motion**: deep, slow modulation of every delay line, with its Rate and Depth.
- **Hold**: the tail stops fading, and nothing new gets in.
- Decay up to 60 s. Stereo input.
- Its page: cards, colours, graph, caption.

### Out of scope

- Changes to the other algorithms, the grains or Mix. Mix stays at its 30 % default: turn it up for a wash.
- Presets.
- Following the level of the input (ducking, or a swell on each note). Bloom is a fixed response, the same for every sound.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Bloom | How long the reverb takes to swell to its loudest | s | attack, swell, reverse envelope |
| Shimmer | How much of the tail changes pitch on each pass | 0 to 1 | pitch-shifted feedback |
| Interval | How far Shimmer shifts | semitones | — |
| Rate | The average speed of the delay lines' movement | Hz | modulation rate |
| Depth | How far the delay lines move | 0 to 1 | modulation depth, chorus |
| Hold | The tank loses nothing and hears nothing | — | freeze, infinite |

## Signal flow

```mermaid
flowchart LR
  input["Input, left and right"] --> pre["Predelay, Low cut"]
  pre --> diffuse["Diffuser<br/>four allpasses a side"]
  diffuse --> bloom["Bloom<br/>48 taps a side, rising"]
  bloom --> tank["Tank<br/>16 drifting lines"]
  tank --> absorb["Decay and Tone"]
  absorb --> matrix["Hadamard matrix"]
  matrix --> shimmer["Shimmer<br/>two pitch shifters"]
  shimmer --> tank
  absorb --> width["Width"]
  width --> output["Output"]
```

### Bloom

A delay line a side, read by 48 taps spread over Bloom seconds. Their gains rise in a straight line from the first to the last, their signs are random and their times are jittered, from a fixed seed. The gains' squares add to 1, so Bloom doesn't change the level.

- The four allpasses before the taps, 13 to 60 ms, smear each tap into the next, so 48 taps over 4 s (83 ms apart) sound like one swell and not like echoes.
- At Bloom 0 there is one tap, and the reverb starts at once.
- The diffuser and the lines add about 0.3 s of their own, so the taps span √(Bloom² + 0.3²) − 0.3 s: nearly that much less for a long Bloom, and less for a short one.
- A new Bloom crossfades from the old taps to the new over 100 ms, so turning it doesn't sweep the pitch. A change during a fade waits for its end.

I first considered feeding one tank into another, which needs no taps. Its swell peaks at about a fourteenth of the decay time, under 1 s at 12 s of Decay, so it can't bloom slowly.

### Tank

The FDN's structure ([fdn.md](fdn.md)): 16 lines, a Hadamard matrix and an absorption filter a line, which gives the exact Decay and a half-decay frequency (Tone).

- **Longer lines**, 60 to 230 ms against the FDN's 30 to 100, prime at 48 kHz: a wider, slower space.
- **Rate and Depth** move every line on its own slow sine, by up to 8 ms. Rate is the average speed of the sixteen, and Depth how far they go, held back where a line would bend the pitch by more than 2 % on one pass ([lfos.md](lfos.md), "Rate and Depth in Ambient and Expanse"). They replaced one knob, Drift, which set both. The reads are six-point Lagrange, which never gain at any frequency. Over 30 s of Hold they lose about 0.4 dB at 5 kHz, where cubic ones would lose 4.
- **Stereo**: left enters by the even lines and right by the odd, and each comes out 6 dB louder from its own lines, so a sound starts on its own side. The matrix then spreads it.
- **Level**: a steady sound piles up more in a longer tail. The input makes up for half of that, in decibels: 5 dB up at 1 s, 3.5 dB down at 60 s. It acts on the input, so turning Decay doesn't move the tail's level.
- Every setting moves with a 50 ms time constant, and Size glides, bending the pitch a little.
- No early reflections: they would give the swell a hard start.

### Shimmer

After the matrix, the 16 signals are a vector v. Two fixed directions u, one a side, each carry a sixteenth of its energy. On each pass, each direction is partly replaced by its own shifted copy:

```
p  = u · v
v ← v + u · (cos θ · p + sin θ · shift (p) − p),   θ = Shimmer · 90°
```

- It acts as a rotation for a shifted copy unrelated to what stays, which a tail's is: what goes up in pitch is taken from what stays, so **Shimmer doesn't lengthen the tail or run away**. Measured, it shortens it a little at every setting. At 1 about an eighth of the tail moves each pass, so most of it has climbed after a second or so.
- **The shifter** is two heads half a window apart, crossfaded with weights that add to 1, as in the grains' taps, with a 120 ms window. It becomes a type of its own, `PitchShifter`. Such heads can only make tones a whole number of 1 / 0.12 s from the input's, so a shifted tone lands within 4.2 Hz of its pitch: a slight chorus, more on low notes.
- **A low-pass** at 5 kHz, two poles, before each shifter, so repeated octaves stay soft and don't alias. A high-pass at 30 Hz after it stops Octave down from piling up below hearing.
- **A soft limit** on the tank (knee 0.7, ceiling 1.5) as a guard. The tests check that ordinary use doesn't reach it.
- **Interval**: Octave up, Fifth up, Oct + fifth (one a side), Octave down. Fifths stack on each pass (C, G, D, A), which drifts away from the key on long tails; the octaves never do.

### Hold

A button in the reverb's heading. Over 50 ms the lines' gains go to 1, Tone and Shimmer switch off and the input closes, on both sides of the bloom, so what is played over a hold isn't heard after it either. The lines go on moving, so the held sound does too. Off again, the tail falls at Decay.

That is Hold with **Play over** off. With it on, the default, only half of the tank holds and the other half stays live: see [expanse.md](expanse.md), "Play over".

## Parameters

| Parameter | ID | Range | Default | Shown |
| --- | --- | --- | --- | --- |
| Algorithm | `algorithm` | adds Ambient | Plate | |
| Decay | `ambientDecay` (new) | 1 to 60 s, skewed, centre 10 | 12 s | s |
| Bloom | `ambientBloom` (new) | 0 to 4 s, skewed, centre 1 | 0.8 s | "at once", ms, s; a note length when synced (`ambientBloomSync`, [buffer-and-sync.md](buffer-and-sync.md)) |
| Shimmer | `ambientShimmer` (new) | 0 to 1 | 0.25 | % |
| Interval | `ambientInterval` (new) | the four choices above | Octave up | |
| Tone | `ambientTone` (new) | 1 to 20 kHz, skewed | 5 kHz | Hz, "open" |
| Low cut | `ambientLowCut` (new) | 20 to 500 Hz, skewed | 100 Hz | Hz, "off" at 20, where it still keeps DC out |
| Rate | `ambientRate` | 0.02 to 5 Hz, skewed, centre 0.3 | 0.167 Hz | Hz |
| Depth | `ambientDepth` | 0 to 1 | 0.25 | % |
| Hold | `ambientHold` (new) | off, on | off | button |

Play over came later ([expanse.md](expanse.md), "Parameters"), and Rate and Depth in place of Drift after it ([lfos.md](lfos.md)). Predelay, Size and Width are the shared ones.

The tail length is Predelay + Bloom + Decay, and infinite while Hold is on.

## The page

| | |
| --- | --- |
| Big knob | Decay (`ambientDecay`) |
| Cards | Swell (Bloom, Size) · Shimmer (Amount, Interval menu) · Tail (Tone, Low cut, Width) · Motion (Rate, Depth) |
| Ground; colours | `#8DE8F2`; `#FF6B9A #FFD84D #B98AFF #3DDC97 #FF9147` |
| Description | "A slow swell into a wide, drifting tank. Shimmer sends the tail climbing." |
| Graph | the level rising over Bloom and falling over Decay, filled; dashed, the shifted part growing under it |
| Caption | "Swells for 0.80 s, then fades over 12.0 s", or "Held: nothing new gets in" |

Hold and Play over sit beside the Algorithm menu and show in this algorithm only. Held with Play over on, the caption reads "Held: play over it".

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| PitchShifter | ±12 and +7 move a tone to within 4.5 Hz (the window's limit, see Shimmer); its output never passes the largest input |
| Bloom | the reverb's energy peaks within 25 % of Bloom, at 0.5, 1, 2 and 4 s; the level is within 1 dB at every Bloom; no gap in the swell is more than 10 dB deep; a change makes no step above the signal's own |
| Every control | moving it leaves nothing above 3 kHz in a 220 Hz tone louder than −60 dB |
| Tank | the tail falls 60 dB in Decay within 10 %, from 1 to 60 s, at Shimmer 0; Tone halves it at its frequency |
| Shimmer | a 220 Hz tone gives 440, then 880 Hz; at any Shimmer and Interval the tail is no longer than at 0, plus 10 %; noise at full level for 60 s at Decay 60 stays bounded; the soft limit isn't reached at the defaults |
| Hold | the level stays within 3 dB for 30 s; nothing new gets in |
| Stereo | Width 0 gives both sides the same; a left-only input starts louder on the left |
| All | no NaN, denormal or growth over the ranges, at 44.1, 48, 96 and 192 kHz |

`render`: the new parameters are saved and restored; two renders are identical; switching to and from every other algorithm doesn't click; the tail lengths; the level at the defaults is within 6 dB of the plate's. `bindings`: every parameter.

Page: the cards, the big knob, Hold, the value formats, the graph and both captions.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- Under 5 % of one core at 48 kHz in Release.
- The page is looked at in a rendered picture, at full size and at half.
- You listen: a single note swells and hangs, a chord turns into a pad, Shimmer climbs without turning harsh, and Hold makes a drone you can play over. The defaults above are a first guess; they are set by ear before the merge.
- The other docs follow: [ui.md](ui.md), [domain-model.md](domain-model.md), AGENTS.md.

## Built: what was measured

At 48 kHz, in Release, on the machine it was built on:

| | Measured | Limit |
| --- | --- | --- |
| CPU | 0.7 % of one core; 3 % at 192 kHz | 5 % |
| Time to fall 60 dB at Decay 1, 3, 12 and 60 s | 1.03 to 1.06, 3.0, 11.9 to 12.0, 58.3 to 60.1 s | within 10 % |
| The loudest moment at Bloom 0.5, 1, 2 and 4 s | 0.62, 1.07, 2.08, 4.03 s | within 25 % |
| A 20 s tail at Shimmer 1 | 15 to 16 s, whatever the Interval | 22 s |
| Hold, after 30 s | −0.1 to −0.2 dB | 3 dB |
| The tank under loud pink noise at the defaults | 0.14 | the soft limit's knee, 0.7 |
| Level against the plate, both at their defaults | −3.9 dB after an impulse, −2.2 dB under steady noise | 6 dB |
