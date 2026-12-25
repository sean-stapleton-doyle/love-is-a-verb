# Grains first: a new page, spectral and resonator algorithms, and the Beads grains

## Goal

Lay the page out in the order the sound flows, grains and then reverb, and add four things from Émilie Gillet's Mutable Instruments modules (MIT licence, <https://github.com/pichenettes/eurorack>):

| Feature | From | Becomes |
| --- | --- | --- |
| Spectral cloud | Clouds, `clouds/dsp/pvoc/` | the sixth algorithm, "Spectral" |
| Resonator | Rings, `rings/dsp/resonator.cc` | the seventh algorithm, "Resonator" |
| Grain controls | Beads, `beads/dsp/grain_envelope.h` | Shape, a Width that follows density, and grains locked to the host's tempo |
| Multitap delay | Beads, `beads/dsp/multitap_delay.h`, `tap.h` | a second grains engine, "Taps" |

The code is written afresh from those designs. Comments name the file, the author and the licence where a formula or a constant is taken over.

### In scope

1. The page, layout A of the mock-up canvas "Love Is A Verb: grains first": the grains in an ink band above, the reverb below, Mix and the meter in the header.
2. The four features in the table, with their parameters, page controls, graphs and tests.
3. The host's tempo and position, read once a block.

### Out of scope

- Clouds' Position across stored spectra, its magnitude quantiser and its glitch algorithms.
- Rings' other two models (sympathetic strings and FM), its internal exciter and its polyphony.
- Beads' uneven second tap (0.77 of the time), tap tempo, clock input, and slices while frozen.
- Swing, and tempo sync of anything but grain onsets and tap times. The other times came later: [buffer-and-sync.md](buffer-and-sync.md).
- Changing any other algorithm's sound.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Frame | One windowed stretch of input, transformed at once | samples | window, block |
| Hop | The distance between two frames, a quarter of a frame | samples | step |
| Smear | How long a bin's magnitude takes to fall 60 dB (Decay, in the spectral algorithm) | s | spectral blur |
| Warp | How far the spectrum is bent, keeping its two ends in place | −1 to 1 | — |
| Refresh | The share of bins that hear the input in each frame; at 0 the spectrum is held | 0 to 1 | — |
| Partial | One band-pass filter of the resonator | — | mode |
| Structure | How the partials are spaced: squeezed, harmonic or stretched | 0 to 1 | stiffness, inharmonicity |
| Engine | What reads the grains' history: Cloud or Taps | — | — |
| Shape | The grain's envelope, as one number | 0 to 1 | window |
| Note length | A time as a fraction of a bar in the host's tempo | — | division |

## Signal flow

Orders, the Mix and the Freeze send are unchanged ([grains.md](grains.md), [grain-wash.md](grain-wash.md)). Inside the granulator, the engine makes the raw cloud:

```
engine     x = DcBlock (cloudGain · grains)     Cloud
           x = Filter (tapGain · taps)          Taps
cloud      c = Diffuse (x)
history    ← source + SoftLimit (f · feedbackScale · Tone (c))
```

So Amount, Feedback, Tone, Diffusion, Freeze, On and Order work the same for both engines.

## The page

The panel is 1040 × 756 design pixels, and 896 with the test player. From top to bottom:

1. **Header**, 68 px, on the algorithm's ground: the title, then on the right Mix (a 50 px knob with its label and value beside it), the output meter (two horizontal bars) and Bypass.
2. **Grains**, 320 px, an ink band: the heading, On, the engine buttons Cloud and Taps, and Freeze on the right; under them the engine's cards.
3. **Order strip**, 52 px, off-white: three buttons, "Grains → Reverb" (Pre), "Reverb → Grains" (Post) and "Side by side" (Parallel), and a line that says what it means.
4. **Reverb**, 316 px, on the algorithm's ground: the heading, the Algorithm menu and the algorithm's one-line description; under them the big knob, the graph with its caption and Predelay (50 px) under it, and the algorithm's cards.

- **Post swaps the bands**: the reverb moves above the strip and the grains below it. The elements move in the document, so the Tab order follows what is seen. A focused control keeps its focus.
- The line reads "The reverb hears the grains", "The grains hear the reverb" or "Both hear the input".
- **Grains off**: the grain cards lose their shadows and their knobs turn grey, but stay readable and usable. The page no longer has a separate Grains view, a "Back to" button or a summary.
- Freeze moves from the Source card to the band's heading, as a button that stays pressed.
- Knobs in the cards are 54 px. Text sizes and colours, and the look of cards and stickers, stay as [ui.md](ui.md) gives them.

### Grain cards

| Engine | Cards |
| --- | --- |
| Cloud | Cloud (Amount, Density, Duration, Timing) · Source (Position, Spray) · Pitch (Pitch, Spray) · Shape (Shape, Reverse, Width, Diffusion) · Feedback (Feedback, Tone) |
| Taps | Taps (Amount, Time, Taps, Sync) · Voice (Pitch, Filter) · Space (Width, Diffusion) · Feedback (Feedback, Tone) |

- Density is greyed while Timing is a note length, and Time while Sync is one, since the tempo then sets them. They keep their values.
- Shape reads "Square", "Decay", "Bell" or "Reverse" within 0.02 of 0, 1/3, 0.5 and 1, else a percentage.

### New algorithms

| Algorithm | Big knob | Cards | Ground; colours |
| --- | --- | --- | --- |
| Spectral | Smear | Spectrum (Warp, Shift) · Blur (Phase, Refresh) · Tail (Damping, Width) | `#FFA6DC`; `#B98AFF #FFD84D #3DDC97 #5EA8FF #FF9147` |
| Resonator | Decay | Tuning (Pitch, Structure) · Tone (Brightness, Position) · Stereo (Width) | `#C6EC6A`; `#5EA8FF #FF6B9A #FFD84D #B98AFF #FF9147` |

| Algorithm | Graph | Caption |
| --- | --- | --- |
| Spectral | 24 bars falling from left to right, moved by Warp and Shift | "Every bin fades on its own · 85 ms behind", or "Held: nothing new gets in" at Refresh 0 |
| Resonator | a stem for each partial below 20 kHz on a log frequency axis, as high as Position and Brightness make it | "64 partials on C3", with the count and note as they are |

### The window

- `defaultWidth` stays 1040, `defaultHeight` becomes 756, `auditionHeight` stays 140. The resize limits stay at half to three times.
- 896 px is too tall for a 900 px laptop screen, so the editor opens at the largest scale up to 1 that fits 85 % of the screen's usable height. The page zooms to fit, as it does now.

## Spectral algorithm

A stereo phase vocoder, one a side.

- **Frames**: N is the power of two nearest above 0.08 s: 4096 at 44.1 and 48 kHz, 8192 at 96, 16384 at 192. Hop N/4, a sine window before and after, so the overlapped frames add to a constant.
- **Latency**: the wet sound comes N samples late, 85 ms at 48 kHz, plus Predelay. It isn't reported to the host: the dry sound isn't late, and a wet delay is a predelay. The caption says it.
- **FFT**: a radix-2 real transform of our own in `Source/dsp/Fft.h`. `Source/dsp` is plain C++, without JUCE. Tables are made in `prepare`.
- **Magnitudes**: in each frame, a bin that is refreshed takes M ← max (|X|, g · M), with g = 10^(−3 · hop / (T · sampleRate)). T is Decay, shortened above Damping's frequency f_d to T · f_d / f. A bin that isn't refreshed keeps M.
- **Refresh**: each bin is refreshed with probability Refresh in each frame, from the seeded `Random`. At 0 every bin is held: that is the algorithm's freeze, and its tail never ends. Between, the Smear is longer by 1 / Refresh.
- **Warp and Shift**: output bin k reads its magnitude at input frequency m(k), between bins:
  - Shift: m = k / 2^(shift/12), ±12 semitones.
  - Warp: with u the frequency over half the sample rate, u → u^(2^(warp/2)). At 0 it changes nothing.
- **Phases**: each output bin keeps a running phase. It advances by the measured frequency of the bin it reads, taken through the inverse of m, so a shifted tone stays one tone. A held bin keeps its last measured frequency.
- **Phase**: adds a random angle of up to ±π · Phase² to each bin in each frame, at the output only. It turns tones into noise and blurs attacks. The level it loses, because the frames no longer line up, is made up by a gain measured in the build.
- **Width**: 0 is the mean of the two sides, 1 the two sides.
- Both sides' transforms fall on the same sample, once a hop. The build measures that block; if it is too long, the work is spread over the hop, at the cost of a hop more latency.

## Resonator algorithm

A bank of 64 band-pass filters in parallel, struck by the input.

- **Input**: the mean of the sides, through Predelay.
- **Pitch**: the fundamental f₀, from C1 to C7 (MIDI notes 24 to 96), smoothed over 50 ms.
- **Structure** sets the spacing, with Rings' curve: below 0.25 the partials squeeze together, from 0.25 to 0.3 they are harmonic, above they stretch as in a bar or a bell. The gap between partials grows by the stiffness each time, times 0.93 (squeezed) or 0.98 (stretched). A partial above 0.45 of the sample rate is off.
- **Decay** is the time the fundamental takes to fall 60 dB. A partial i at frequency f with decay T_i has Q = π · f · T_i / ln 1000.
- **Brightness** sets how fast the higher partials fade: T_i = T · b^(i−1), with b from 0.85 at 0 to 1 at 1.
- **Position**: where it is struck. Partial i is scaled by cos (2π · i · (0.5 · Position)), so some partials vanish, as in Rings.
- **Outputs**: the odd partials go left, the even right. Width 0 puts both in both sides, 1 keeps them apart.
- **Level**: a long decay answers noise more quietly and its own pitch more loudly. The input gain is set from the measurement so that pink noise comes out between −12 and 0 dB of the input for every Decay, and a `SoftLimiter` (knee 0.5, ceiling 1) holds a tone at the pitch.
- **Filters**: the trapezoidal state-variable filter, stable while its settings move. Its coefficients are worked out once every 32 samples, and only for partials that are on.

## Beads grain controls

### Shape

One number replaces the Envelope menu; `grainEnvelope` goes, which is allowed because the plugin isn't released. The curves are Beads', but there the bell sits at 2/3; here the stretch between decay and bell is squeezed, so that the bell is the middle:

| Shape | 0 | 1/3 | 0.5 | 1 |
| --- | --- | --- | --- | --- |
| Envelope | square | decay | bell | reverse |

- The attack is at least 0.5 ms (2 ms for the square) and the release at least 10 ms, each at most a quarter of the grain. Every envelope starts and ends at 0.
- A grain works its envelope out from its phase, so the four tables and the old shapes (Gaussian, Tukey, expodec, rexpodec) go.
- `feedbackScale` needs the envelope's RMS: it is summed over 64 points when Shape or Duration changes.
- Default 0.5. A bell is close to today's Gaussian but a little wider, so the default sound changes slightly.

### Width

`grainPanSpray` keeps its ID and becomes Width on the page. Sparse grains stay near the centre and a dense cloud spreads:

```
spray = Width · (0.25 + 0.75 · min (1, density · duration / 4))
```

The defaults (12 grains a second of 300 ms) give 0.93 of Width. The feedback gain uses the resulting spray.

### Timing

`grainTiming` becomes: Random, Even, 1/2, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32. Default Random.

- With a note length, a grain is born at each multiple of it, counted from the host's position, so grains land on the beat after a jump or a loop.
- While the host is stopped, or gives no position, grains keep the last tempo and run freely. Without a tempo it is 120.
- `liv::dsp` gets a plain `Transport` (tempo, bar, position in quarter notes, playing); the processor fills it from the host once a block.
- A tempo or position change never cuts a live grain.

## Taps

A multitap delay on the grains' history, in place of the grains.

- **Engine** (`grainEngine`): Cloud or Taps. On a change the taps fade over 20 ms; a cloud that is left gives no new grains and lets the live ones finish.
- **Taps**: 1 to 8, at 1, 2, 3 … times the time. Each is 2 dB quieter than the one before, and their gains add to 1 for the feedback, whose `feedbackScale` counts that. Heard, they are scaled to a constant power. A tap further back than the history (66 s, less the pitch window) is silent.
- **Sync**: Free, 1/2, 1/4D, 1/4, 1/4T, 1/8D, 1/8, 1/8T, 1/16. Default 1/8D. Free uses Time, 20 to 1500 ms.
- **A new time** crossfades from the old delay to the new over 50 ms, so it doesn't sweep the pitch. A change during a fade waits for its end.
- **Pitch** is the grains' Pitch, ±12 semitones. Each tap reads with two heads half a 60 ms window apart, crossfaded, as in Beads; within 1 % of the original speed it fades to one plain read. The feedback goes round through the shifter, so each repeat climbs or falls again. Pitch spray and Reverse don't apply.
- **Filter**: −1 to 1. Below 0 a low-pass falls from 20 kHz to 200 Hz, above 0 a high-pass rises from 20 Hz to 5 kHz, 12 dB an octave. At 0 it is bypassed exactly.
- **Width** sends the taps left and right in turn, by the grains' pan law, without the density factor. The first tap goes left.
- **Freeze**: the write head stops, so a fixed delay would read one sample for ever. Instead the taps read round a loop of the last (taps × time), with a 10 ms crossfade at the join.
- **Tail**: the reach in [grains.md](grains.md), "Tail length" is taps × time.

## Parameters

| Parameter | ID | Range | Default | Shown |
| --- | --- | --- | --- | --- |
| Algorithm | `algorithm` | adds Spectral and Resonator | Plate | |
| Engine | `grainEngine` (new) | Cloud, Taps | Cloud | |
| Shape | `grainShape` (new) | 0 to 1 | 0.5 | name or % |
| Timing | `grainTiming` | the ten choices above | Random | |
| Time | `tapTime` (new) | 20 to 1500 ms, skewed, centre 300 | 300 ms | ms |
| Sync | `tapSync` (new) | the nine choices above | 1/8D | |
| Taps | `tapCount` (new) | 1 to 8, whole | 3 | |
| Filter | `tapFilter` (new) | −1 to 1 | 0 | "LP 2.4 kHz", "off", "HP 300 Hz" |
| Warp | `spectralWarp` (new) | −1 to 1 | 0 | % |
| Shift | `spectralShift` (new) | −12 to 12 st | 0 | st |
| Phase | `spectralPhase` (new) | 0 to 1 | 0.5 | % |
| Refresh | `spectralRefresh` (new) | 0 to 1 | 1 | %, "held" at 0 |
| Pitch | `resonatorPitch` (new) | 24 to 96, in hundredths | 48 | "C3", "C3 +20" |
| Structure | `resonatorStructure` (new) | 0 to 1 | 0.28 | % |
| Brightness | `resonatorBrightness` (new) | 0 to 1 | 0.5 | % |
| Position | `resonatorPosition` (new) | 0 to 1 | 0.3 | % |

`grainEnvelope` goes. That makes 42 − 1 + 14 = 55 parameters. The two new algorithms also use Predelay, Decay and Width, and Spectral uses Damping.

A session saved by an earlier build opens with Shape at its default, and its stored Timing index now names a different choice (0 was Synchronous and is now Random). That is accepted, as nothing is released.

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Fft | forward then inverse returns the input within 1e-5; a sine at bin k has its energy in bin k; all sizes from 4096 to 16384 |
| Spectral | an impulse comes out N samples later; Shift 12 moves a 440 Hz tone to 880 within 2 Hz; Warp 0 leaves it in place; an input tone that stops falls 60 dB in Decay within 15 %; Refresh 0 holds the level within 1 dB for 10 s; noise comes out within 3 dB of its input over the range of Phase |
| Resonator | an impulse rings at f₀ within 1 cent; the fundamental falls 60 dB in Decay within 5 %; Structure 0.28 puts the partials at whole multiples; Width 1 puts the odd ones left only; a tone at the pitch stays under the ceiling at Decay 30 s |
| Shape | every shape starts and ends at 0, for 5 ms and 2 s grains; 0.5 is symmetric; 1 peaks at the end, less its release |
| Width | one grain at a time stays within a quarter of Width; a fill of 4 uses all of it |
| Transport | at 120, 1/8 onsets fall on whole multiples of 0.25 s within a sample, in blocks of 1, 64 and 480; after a jump the next onset is on the new grid; stopped, they carry on at the last tempo |
| Taps | an impulse comes out at each multiple of the time, with the gains above; Filter 0 is bit-identical to no filter; a time change makes no step above the signal's own; Pitch 12 doubles a tone's frequency; Freeze repeats the loop with no step at the join; Feedback 1 stays under the ceiling for 10 s |
| Engine | switching either way, with Feedback up, gives no step above the signal's own |
| Every new part | no NaN, denormal or growth over its range, at 44.1, 48, 96 and 192 kHz |

`render`: every new parameter is saved and restored; two renders of each new algorithm and engine are sample-identical; switching between every pair of algorithms doesn't click; the wet Spectral sound is N samples late and the dry isn't.

`bindings`: 55 parameters.

Page: each band's cards for both engines and all seven algorithms; Post moves the reverb above the grains, in the document as well, and keeps the focus; Mix, the meter and Bypass are in the header; the greyed knobs; each new value format; the graphs and captions of the two algorithms; the zoom for 1040 × 756 and 1040 × 896.

## Changes to other docs

- [ui.md](ui.md): the layout, the grain cards, the two algorithms, the window. The Grains view goes.
- [domain-model.md](domain-model.md): the glossary rows, the envelopes, the emitter's timing, the engine, the parameter table.
- [grains.md](grains.md): Envelope, Timing and "Out of scope" (tempo sync); the page section points to ui.md.
- [grain-wash.md](grain-wash.md): the signal flow points here for the engine.
- AGENTS.md: the new files and a link here. README.md: a credit for Mutable Instruments, with its licence text.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- At 48 kHz in Release, each new algorithm costs under 5 % of one core, and so do the taps with eight shifted taps. In the spectral algorithm no block of 64 samples takes more than half its time.
- The page is looked at in a rendered picture, at full size and at half, for every algorithm and both engines: no cut-off text, no overlap.
- In the Standalone app: the page reads grains then reverb, and swaps for Post; the spectral algorithm blurs and holds a chord; the resonator rings a drum loop at its pitch; Shape goes from clicks to swells; the taps repeat in time, and climb with Pitch at 12.

## Built: what changed, and what was measured

Changes from the plan:

- **Level of the resonator**: the gain is worked out from the bank itself, not a table: the power that pink noise leaves in the partials, with each pair's overlap counted, since wide neighbours cancel. It is redone only while a setting moves.
- **Level of the spectral algorithm**: random phases keep 3/8 of the power, which Phase's gain makes up. Holding each bin's loudest moment also lifts noise, more the longer the Smear, so half of that rise is taken off.
- **Shift** leaves a tone 2 to 4 dB quieter than unshifted, because a moved peak is wider or narrower than the window made it. It isn't made up.
- **Taps**: the feedback gain counts the taps' pans as well as their gains.
- **Switching algorithms**: with seven algorithms the test allows a step of √(a² + b²), the most that an equal-power fade of two sounds can add up to, rather than the larger of the two.

Measured at 48 kHz in Release, on an Apple silicon Mac:

| What | Result | Limit |
| --- | --- | --- |
| Spectral | 0.4 % of a core | 5 % |
| Spectral, a block of 64 samples that holds a frame | 6 % of its time; 19 % at worst | 50 % |
| Resonator, 64 partials | 0.1 %; 0.5 % while Pitch moves | 5 % |
| Eight shifted, filtered taps | 0.5 % | 5 % |
| White noise through Spectral, Smear 0.2 to 30 s, any Phase | −2.6 to +0.5 dB | ±3 dB |
| Pink noise through the resonator, Decay 0.2 to 30 s | −9.5 to −5.7 dB | −12 to 0 dB |

At 192 kHz a frame takes most of a 64-sample block, and sometimes more than all of it, so blocks that small can drop out in the spectral algorithm there. Spreading the frame's work over the hop would fix it, at the cost of a hop more latency. At 96 kHz it takes under half.
