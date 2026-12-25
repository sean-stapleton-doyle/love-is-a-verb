# The page: grains above, reverb below

The plugin's page is a neobrutalist panel in the order the sound flows: the
grains in one band, the reverb in the other. Each algorithm and each grain engine
keeps its own groups, labels and graph, so a control is named for what it does
in that algorithm rather than shared across all of them.
[clouds-rings-beads.md](clouds-rings-beads.md), "The page", says why it is
laid out this way.

## Goal

- One fixed-proportion panel, 1040 × 852 design pixels, that scales with the window.
- The controls every algorithm shares (Mix, Bypass, the grains, Order, Algorithm, Predelay) stay in the same place in every algorithm.
- The rest of the reverb's band is the algorithm's own: its groups, its labels, its colours and a graph.

## Look

- Ground: one bright flat colour per algorithm. Cards: off-white `#FFFDF5`. Ink: `#111111` for text, outlines, shadows and pointers.
- Every card, button and select has a 3 px ink outline, 8 to 12 px corners and a hard ink shadow offset 3 to 5 px down and right, with no blur.
- A pressed button (Bypass, On, Freeze, an engine, an Order) turns ink with off-white text, loses its shadow and moves 3 px down and right. On the grains' ink band it turns yellow instead.
- Group names are ink stickers with off-white capitals, each tilted a little (−2°, 1.5°, −1°, 2°).
- Type: Archivo 900 for the title and the hero label, Archivo 700 in capitals for the labels, Archivo 500 for running text, Space Mono 700 for values.
- Text is ink on light colours throughout, so every pair passes 4.5:1.

| Algorithm | Ground | Colours, in order (hero, groups 1 to 4; Mix and Predelay use the last) |
| --- | --- | --- |
| Plate | `#FFD84D` | `#FF6B9A` `#3DDC97` `#5EA8FF` `#B98AFF` `#FF9147` |
| Moorer | `#7FE3B8` | `#FF9147` `#FFD84D` `#FF6B9A` `#5EA8FF` `#B98AFF` |
| FDN | `#8FB8FF` | `#FFD84D` `#3DDC97` `#FF6B9A` `#FF9147` `#B98AFF` |
| Gerzon | `#FF9E8F` | `#5EA8FF` `#FFD84D` `#3DDC97` `#B98AFF` `#FF9147` |
| Tape echo | `#C9B3FF` | `#FF9147` `#FFD84D` `#3DDC97` `#FF6B9A` `#5EA8FF` |
| Spectral | `#FFA6DC` | `#B98AFF` `#FFD84D` `#3DDC97` `#5EA8FF` `#FF9147` |
| Resonator | `#C6EC6A` | `#5EA8FF` `#FF6B9A` `#FFD84D` `#B98AFF` `#FF9147` |
| Ambient | `#8DE8F2` | `#FF6B9A` `#FFD84D` `#B98AFF` `#3DDC97` `#FF9147` |
| Expanse | `#FFBE6B` | `#5EA8FF` `#FF6B9A` `#FFD84D` `#3DDC97` `#B98AFF` |

The grains' band has colours of its own, on ink, with the algorithm's ground as the cards' shadow.

The panel carries `data-algorithm="<algorithm>"`, set by `algorithms.ts` with the hidden flags (an algorithm's name is its choice in lower case, with hyphens for spaces: `tape-echo`), and the stylesheet turns it into custom properties (`--ground`, `--c0` to `--c4`). A group takes its colour from its place in the row.

## Layout

From top to bottom:

1. **Header**, 68 px, on the algorithm's ground: the title, then Mix, the output meter and Bypass.
2. **Grains**, 320 px, an ink band: the heading, On, the engine buttons Cloud and Taps, and on the right Buffer (a 40 px knob, Cloud only) and Freeze; under them the engine's cards.
3. **Order strip**, 52 px, off-white: "Grains → Reverb" (Pre), "Reverb → Grains" (Post), "Side by side" (Parallel), and a line that says what the choice means.
4. **Reverb**, 316 px, on the algorithm's ground: the heading, the Algorithm menu, grouped by family, Expanse's Style menu, and the algorithm's one-line description; under them the big knob (170 px, its value inside the disc), the graph (252 × 100) with its caption and Predelay under it, and the algorithm's cards.
5. **LFOs**, 96 px, off-white: LFO 1 on the left and LFO 2 on the right, each with its curve, its Target and Shape menus, Rate and Amount.

Post swaps the two bands; the LFOs stay at the bottom, since they move controls in both. `panel.ts` moves the elements in the document, so the Tab order follows what is seen; a focused control keeps its focus, and while a pointer is down the bands wait, so a drag can end.

In the Standalone app the test player is a card under the panel, the full width, in the same style.

### Each algorithm's groups

| Algorithm | Hero label | Groups (knobs) |
| --- | --- | --- |
| Plate | Decay | Input (Bandwidth, Diffusion) · Tank (Damping, Size) · Motion (Rate, Depth) |
| Moorer | Decay | Reflections (Early) · Combs (Damping, Size) · Stereo (Width) |
| FDN | Decay | Reflections (Early) · Lines (Half decay, Size) · Motion (Rate, Depth) · Stereo (Width) |
| Gerzon | Late tail | Short unit (Spread) · Outer loop (Balance) · Tail (Damping, Size) · Stereo (Width) |
| Tape echo | Repeat rate | Heads (Heads menu, Intensity) · Tape (Wow, Tape drive) · Tone (Bass, Treble) · Levels (Input, Echo, Spring) |
| Spectral | Smear | Spectrum (Warp, Shift) · Blur (Phase, Refresh) · Tail (Damping, Width) |
| Resonator | Decay | Tuning (Pitch, Structure) · Tone (Brightness, Position) · Stereo (Width) |
| Ambient | Decay | Swell (Bloom, Size) · Shimmer (Amount, Interval menu) · Tail (Tone, Low cut, Width) · Motion (Rate, Depth) |
| Expanse | Decay | Echo (Delay, Warp) · Spread (Density, Width) · Tail (Tone, Low cut) · Motion (Rate, Depth) |

- "Half decay" is the `damping` parameter in the FDN (docs/fdn.md, "Damping"); "Late tail" is `decayTime` in Gerzon (docs/gerzon.md, "Decay"), and "Smear" is `decayTime` in Spectral. Ambient's Decay is a parameter of its own, `ambientDecay`, and its Hold and Play over buttons sit beside the Algorithm menu, in this algorithm only (docs/ambient.md, "Parameters"; docs/expanse.md, "Play over"). Expanse's Decay is its own too, `expanseDecay`.
- Expanse's Style menu sits beside the Algorithm menu. `styles.ts` writes the line that describes each style, and names its Density knob "Reverb" in Halo (docs/algorithms-and-styles.md, "Styles").
- The menus never show the spare places a host's list has (docs/algorithms-and-styles.md, "Room to grow").
- A card of three or four controls is twice as wide and carries the class `two`, which gives it two columns.
- "Wow" is Wow and flutter, whose full name doesn't fit its card; its `aria-label` is the full name.
- The tape echo has no Decay: its big knob is `repeatRate`, which reads as head 1's delay, 177 ms at 0 to 69 ms at 1 (docs/tape-echo.md, "Speeds and heads"). The Decay knob hides in this algorithm.
- A parameter that shows in several algorithms (Damping, Size, Width and the rest) has one knob in each algorithm's markup, each marked `data-algorithms`. Every copy is bound, and every copy follows the same value.
- A knob's visible label is the algorithm's word. Its `aria-label` is the same word, written in the markup; `bindKnob` sets the parameter's name only when the markup gives none.
- Balance reads "% wet" instead of "% reverb", so it fits a 116 px card. The value is the same: 1 − D², D = 0.8 (1 − Balance).

### Grains

| Engine | Groups |
| --- | --- |
| Cloud | Cloud (Amount, Density, Duration, Timing) · Source (Position, Spray) · Pitch (Pitch, Spray) · Shape (Shape, Reverse, Width, Diffusion) · Feedback (Feedback, Tone) |
| Taps | Taps (Amount, Time, Taps, Sync) · Voice (Pitch, Filter) · Space (Width, Diffusion) · Feedback (Feedback, Tone) |

- A card marked `data-engines` shows for that engine only; `panel.ts` hides the rest.
- While On is off, the cards lose their shadows and grey ("Greyed controls").
- Shape reads "Square", "Decay", "Bell" or "Reverse" within 0.02 of 0, 1/3, 0.5 and 1, else a percentage. Filter reads its cutoff ("LP 2.4 kHz", "HP 300 Hz") or "off".
- Times from 1 s read in seconds ("1.20 s", and from 10 s "15.0 s"); below that in whole milliseconds.

### LFOs

`lfos.ts` draws them from the plugin's own positions, which come with the meter event 30 times a second ([lfos.md](lfos.md), "The page").

- The curve is one cycle of the shape, with a dot where the LFO is. For Random it is the glide from the last value to the next.
- A ring on the target's knob shows where the LFO has moved it. The knob itself stays where you put it. Two LFOs on one knob share one ring.
- Rate reads as the length of a cycle ("20 s") up to 1 Hz, then in Hz. Amount reads with its sign.
- An LFO that moves nothing greys, all but its Target menu, and says why in the curve's place: "Not in this reverb", "Not in Taps", "Grains are off", "Set by Timing" or "Held".

### Note lengths

`sync.ts` puts a menu on the value of each knob that can follow the tempo: Buffer, Position, Duration, Predelay, Delay (Expanse), Bloom, Repeat rate and the LFOs' Rate ([buffer-and-sync.md](buffer-and-sync.md)).

- A small note after the value marks it, faint while the menu is at Free. Click the value for the menu, or reach it with Tab. It is named after its control: "Predelay sync".
- A synced value reads as its note: "1/8D", "16 bars". When the note was made to fit, it shows both: "1/4D → 1/8D". On the big knob that takes two lines.
- Position still chooses the place, so it reads as a multiple, "3 × 1/8", or "now" at 0.
- The tempo and the bar come with the meter event, and the graphs use the synced times.

## Greyed controls

Whatever does nothing just now is grey and faint. `idle.ts` decides, for the whole page. A greyed control still turns and keeps its value, so it can be set before what it waits for is switched on.

| Greyed | While |
| --- | --- |
| Everything but Bypass, the title and the meter | Bypass is on |
| The grains' cards, and Order | the grains are off |
| Density (Cloud) | Timing is a note length, which sets it |
| Time (Taps) | Sync is a note length, which sets it |
| Buffer, Duration, Predelay, Delay (Expanse), Bloom, Repeat rate and an LFO's Rate: the knob, not its value | their note length sets them |
| Rate, in Plate, FDN, Ambient and Expanse | Depth is 0 |
| Interval | Shimmer is 0, and no LFO moves it |
| Play over | Hold is off |
| Decay, Bloom, Shimmer, Interval, Tone, Low cut and Predelay, in Ambient | Hold is on without Play over: nothing new gets in, and the tail doesn't fade |
| An LFO's Rate, Shape and Amount | its Target is Off, or does nothing here |
| An LFO's Rate and Shape | its Amount is 0 |

Freeze stays bright while the grains are off, because it holds what was played, ready for when they come on.

A new control that can be made useless by another belongs in this table and in `idle.ts`.

## Knobs

- The drawing is CSS on the existing `.knob` element, driven by the `--value` custom property that `params.ts` already sets: a 270° ring (track at 15% ink, value in ink, from −135°), a coloured disc with a 3 px ink outline, an ink copy of the disc offset as its shadow, and an ink pointer rotated to −135° + 270° × value.
- Handling is unchanged: drag up and down, Shift for ten times finer, double-click for the default, arrow keys, Home and End.
- Knobs in the cards are 54 px, Mix and Predelay 50 px, Buffer 40 px; the hero is 170 px with its value inside the disc and a short tick at the rim for a pointer.
- A focused knob shows a 3 px ink outline around its control.

## The graph and caption

`plot.ts` draws the graph as SVG paths from the parameters' current values, listening to their slider states, on a 0 to −60 dB scale against time; Spectral and Resonator draw a spectrum instead. The curves illustrate the algorithm; they aren't measurements.

| Algorithm | Graph | Caption |
| --- | --- | --- |
| Plate | the decay line from Predelay to Predelay + Decay, with a wobble of 3 dB × Depth at Rate, filled | "The wobble is the tank's modulation" |
| Moorer | left: the 19 early taps of `moorerHall` as stems, height gain × Early, over the first Predelay + 100 ms; right: the comb tail | "19 early taps × Early, then the combs' tail" |
| FDN | left: the 16 × 16 Hadamard signs as ink squares; right: the decay of the lows (Decay) and, dashed, of the highs at the Damping frequency (Decay / 2), unless Damping is off | "Highs at 6.0 kHz fade in 1.00 s", or "Damping off: every frequency fades alike" |
| Gerzon | the two slopes: the first 10 dB at the early slope, then the late tail; a stem for the dry part at Balance below 1 (D in dB); a dial for Spread, 0° to 45° | "Below this Balance's floor: the tail is 0.92 s" when Decay is under the floor, else "Fixed start, then the late tail · dial: Spread" |
| Tape echo | the first 2 s of the echo train: a stem for each repeat, at Echo × its level, from a 1 ms simulation of the loop; the springs as a faint fill from Spring's level, falling 60 dB over 2 s | "Heads 1+3 · each repeat −6.9 dB" (20 log₁₀ of the gain per pass), "Heads 1 · one repeat each" at Intensity 0, or "Past the threshold: the loop sustains itself" |
| Spectral | 24 bars falling from left to right, each moved to where Warp and Shift take it | "Every bin fades on its own · 85 ms behind", or "Held: nothing new gets in" at Refresh 0 |
| Resonator | a stem for each partial below 20 kHz, on a log frequency axis from 20 Hz, as high as Position and Brightness make it | "64 partials on C3", with the count and note as they are |
| Ambient | the level rising over Bloom, with the cube of the time, and falling over Decay, filled; dashed, the part Shimmer has moved | "Swells for 0.80 s, then fades over 12.0 s", "Starts at once, then fades over 12.0 s" at Bloom 0; held, "Held: play over it", or "Held: nothing new gets in" with Play over off |
| Expanse | a click's first echoes over four Delays, as stems, from a small copy of the network; over them, the line of the decay | "An echo every 600 ms, fading over 20.0 s" at Warp or Density 0, otherwise "Echoes at 296 to 600 ms, gone in 20.0 s"; in Swell, over six Delays, "Loudest after 2.0 s, gone in 20.0 s"; in Twins "Pairs 225 ms apart, every 600 ms"; in Halo "An echo every 600 ms, each in a reverb" |

Gerzon's numbers in the page:

- The floor is 3 × 0.1225 s × Size / −log₁₀ D, D = 0.8 (1 − Balance); none at Balance 1. This is the formula `docs/gerzon.md` gives, so the caption is right.
- The late tail is the larger of Decay and the floor.
- The early slope is drawn from the measured 4.2, 1.5 and 1.0 s at Balance 0, 0.5 and 1, joined by straight lines and scaled by Size. It is for the drawing only; the caption gives no number for it.

## The window

- The panel is laid out at 1040 × 852 design pixels, 992 with the test player card. `panel.ts` scales it by the smaller of window width / 1040 and window height / design height, on load and on every resize, so it keeps its proportions; the spare space shows the algorithm's ground.
- The scale is a CSS `transform`. With CSS `zoom`, WebKit draws no text under 9 px, so in a small window the labels outgrew their cards.
- `defaultWidth` is 1040, `defaultHeight` 852 and `auditionHeight` 140. The resize limits are half to three times.
- 992 px is too tall for many laptop screens, so the editor opens at the largest scale up to 1 that fits 85 % of the screen's usable height (`openingScale` in `Source/PluginEditor.h`).

## Fonts

- `@fontsource/archivo` (500, 700, 900) and `@fontsource/space-mono` (400, 700), added with pnpm, imported in `main.ts`, Latin subset only. Vite copies the `.woff2` files into `ui/dist`, flat, and the resource provider already serves `font/woff2`.
- Both are under the SIL Open Font License 1.1. Its text goes in `ui/fonts-OFL.txt`, which is named in the README's licence section.

## Tests

Page (Vitest), with the stand-in backend:

- Each algorithm shows exactly its groups from the table above, in order, and hides the others' groups.
- The hero label reads "Late tail" in Gerzon, "Smear" in Spectral and "Decay" in the others; the FDN's Damping knob reads "Half decay".
- The tape echo shows Repeat rate in place of Decay, reading head 1's delay (111 ms at 0.5); its graph has one stem per chosen head at Intensity 0, and its caption says when the loop sustains itself.
- Every copy of a parameter's knob shows the same value text, and moving one moves the others.
- The panel's `data-algorithm` follows the Algorithm parameter.
- Grains: each engine shows its own cards; the Order buttons press and send; Post moves the reverb above the grains in the document and keeps the focus; the bands wait for a drag; the band is marked off until On; each value format.
- LFOs: the menus, the value formats, the dot on its curve, the rings on the knobs, and each reason for moving nothing.
- Greyed controls: every row of the table above.
- Bypass shows `aria-pressed`.
- `plot.ts`, as plain functions of the values:
  - every decay line reaches −60 dB at Predelay + its decay time;
  - Moorer draws 19 stems, and none at Early 0;
  - the FDN draws the dashed line only when Damping is under its maximum;
  - Gerzon's floor is 3.79 s at Balance 0, 0.92 s at 0.5 and none at 1 (Size 1), and 1.385 s at Balance 0.5 and Size 1.5;
  - the tape echo's head delays run from 177 to 69 ms; one head's repeats fall by the gain per pass; the springs draw only when Spring is up; the tail ends after 60 dB of the longest head's repeats, and is infinite past the threshold;
  - Spectral draws 24 bars, fewer once Shift moves some past the top; the resonator a stem for each partial below 20 kHz;
  - Expanse has one even echo a Delay at Warp 0, whatever the Density, and more stems as Warp and Density rise;
  - Ambient rises to the top at Predelay + Bloom and ends a Decay later; the dashed part is gone at Shimmer 0; held, it stays at the top;
  - each caption case reads as the table says.
- `panel.ts`: the zoom for a window of 2080 × 1704 is 2, of 520 × 852 is 0.5, of 1040 × 992 with the test player is 1.
- The test player's controls are all present inside its card (the existing audition tests pass unchanged).

C++: the existing tests pass; nothing they check changes.

## Done means

AGENTS.md's list, and also:

- `pnpm build` puts the font files in `ui/dist` with flat names.
- The Standalone app opens, runs for 6 s and is closed by its PID.
- The docs that describe the old page (`docs/agents/parameters-and-page.md`, "Bind a control" and "The window"; `docs/moorer.md`, "The page"; the page sections of `docs/fdn.md` and `docs/gerzon.md`; AGENTS.md's table) point here instead.
