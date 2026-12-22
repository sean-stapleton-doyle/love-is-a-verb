# The page: one panel per mode

The plugin's page becomes the neobrutalist panel from the mock-up canvas
("Love Is A Verb: per-mode UI mock-up"). Each mode keeps its own groups,
labels, colours and graph, so a control is named for what it does in that
algorithm rather than shared across all of them.

## Goal

- One fixed-proportion panel, 1040 × 540 design pixels, that scales with the window.
- The controls every mode shares (Mix, Predelay, Decay, Mode, Grains, On, Order, Bypass) stay in the same place in every mode.
- The rest of the panel is the mode's own: its groups, its labels, its colours and a graph of what Decay does in it.
- No parameter, ID, range or default changes. Only the page, its tests, the window size and the docs change.

## Scope

In:

- `ui/index.html`, `ui/src/style.css`, `ui/src/main.ts`, `ui/src/modes.ts`, and new `ui/src/plot.ts` and `ui/src/panel.ts`.
- A small change to `ui/src/params.ts`: a knob keeps an `aria-label` the markup gives it.
- The fonts Archivo and Space Mono, bundled.
- The output meter, in the Mix card.
- The Standalone app's test player, restyled as a card under the panel, with the same controls and functions.
- `defaultWidth`, `defaultHeight` and `auditionHeight` in `Source/PluginEditor.h`.
- Page tests and docs.

Out:

- New parameters (high-shelf or bass decay, Attack, EQ, presets). They would be DSP work of their own.
- Any change to the relays, native functions or events.
- `ui/src/juce/`.

## Look

- Ground: one bright flat colour per mode. Cards: off-white `#FFFDF5`. Ink: `#111111` for text, outlines, shadows and pointers.
- Every card, button and select has a 3 px ink outline, 8 to 12 px corners and a hard ink shadow offset 3 to 5 px down and right, with no blur.
- A pressed button (Bypass on, Grains open, On on, Freeze on) turns ink with off-white text, loses its shadow and moves 3 px down and right.
- Group names are ink stickers with off-white capitals, each tilted a little (−2°, 1.5°, −1°, 2°). The mode's name is a sticker beside the title.
- Type: Archivo 900 for the title and the hero label, Archivo 700 in capitals for the labels, Archivo 500 for running text, Space Mono 700 for values.
- Text is ink on light colours throughout, so every pair passes 4.5:1.

| Mode | Ground | Colours, in order (hero, group 1, 2, 3; the Mix card uses the last) |
| --- | --- | --- |
| Plate | `#FFD84D` | `#FF6B9A` `#3DDC97` `#5EA8FF` `#B98AFF` `#FF9147` |
| Moorer | `#7FE3B8` | `#FF9147` `#FFD84D` `#FF6B9A` `#5EA8FF` `#B98AFF` |
| FDN | `#8FB8FF` | `#FFD84D` `#3DDC97` `#FF6B9A` `#FF9147` `#B98AFF` |
| Gerzon | `#FF9E8F` | `#5EA8FF` `#FFD84D` `#3DDC97` `#B98AFF` `#FF9147` |
| Tape echo | `#C9B3FF` | `#FF9147` `#FFD84D` `#3DDC97` `#FF6B9A` `#5EA8FF` |

The panel carries `data-mode="<mode>"`, set by `modes.ts` with the hidden flags (a mode's name is its choice in lower case, with hyphens for spaces: `tape-echo`), and the stylesheet turns it into custom properties (`--ground`, `--c0` to `--c4`). A group takes its colour from its place in the row.

## Layout

From top to bottom, inside 20 px by 24 px of padding:

1. **Header**, 56 px: the title "LOVE IS A VERB", the mode's name as a sticker, and on the right the mode's one-line description, 12 px, two lines at most.
2. **Main row**, the rest of the height:
   - **Mix card**, 112 px wide: the Mix and Predelay knobs, and the output meter as two thin ink-outlined bars beside them.
   - **Hero column**, 252 px wide: the Decay knob, 180 px, with its value inside the disc; under it the mode's graph (252 × 100) and a caption of one or two lines.
   - **Groups**: the mode's groups as cards in a row, sharing the width. In the Grains view, the grain groups take their place.
3. **Bottom bar**, 48 px, under a 3 px ink rule: the Mode select, the Grains button, the grains' On toggle and Order select, and a summary of the grains, then Bypass on the right.

In the Standalone app the test player is a card under the panel, the full width, in the same style.

### Each mode's groups

| Mode | Hero label | Groups (knobs) |
| --- | --- | --- |
| Plate | Decay | Input (Bandwidth, Diffusion) · Tank (Damping, Size) · Motion (Rate, Depth) |
| Moorer | Decay | Reflections (Early) · Combs (Damping, Size) · Stereo (Width) |
| FDN | Decay | Reflections (Early) · Lines (Half decay, Size) · Motion (Rate, Depth) · Stereo (Width) |
| Gerzon | Late tail | Short unit (Spread) · Outer loop (Balance) · Tail (Damping, Size) · Stereo (Width) |
| Tape echo | Repeat rate | Heads (Heads menu, Intensity) · Tape (Wow and flutter, Tape drive) · Tone (Bass, Treble) · Levels (Input, Echo, Spring) |

- "Half decay" is the `damping` parameter in the FDN (docs/fdn.md, "Damping"); "Late tail" is `decayTime` in Gerzon (docs/gerzon.md, "Decay").
- A group of three knobs in one column (the tape echo's Levels) carries the class `three`, which shrinks its knobs to 52 px so the third stays inside the card.
- The tape echo has no Decay: its big knob is `repeatRate`, which reads as head 1's delay, 177 ms at 0 to 69 ms at 1 (docs/tape-echo.md, "Speeds and heads"). The Decay knob hides in this mode.
- A parameter that shows in several modes (Damping, Size, Width and the rest) has one knob in each mode's markup, each marked `data-modes`. Every copy is bound, and every copy follows the same value.
- A knob's visible label is the mode's word. Its `aria-label` is the same word, written in the markup; `bindKnob` sets the parameter's name only when the markup gives none.
- Balance reads "% wet" instead of "% reverb", so it fits a 116 px card. The value is the same: 1 − D², D = 0.8 (1 − Balance).

### Grains

- The Grains button (`aria-expanded`) swaps the mode's groups for five grain groups: Cloud (Amount, Density, Duration, Timing), Source (Position, Spray, Freeze), Pitch (Pitch, Spray, Reverse), Shape (Envelope, Pan spray, Diffusion) and Feedback (Feedback, Tone). Cloud is two columns wide; Source, Pitch and Shape use the smaller knobs of a three-control group. Feedback takes the Decay knob's colour.
- On (`grainOn`) and Order (`grainOrder`: Pre, Post, Parallel) sit in the bottom bar, so you can switch the grains and move them without opening the view ([grains.md](grains.md)).
- Times from 1 s read in seconds ("1.20 s"); below that in whole milliseconds.
- The button reads "Grains" when closed and "Back to <mode>" when open. Changing Mode closes it.
- The summary reads "off" while On is off, else the order, Amount, Density and Duration ("Pre · 50 % · 12 /s · 300 ms").
- Open or closed is the page's own state. It isn't a parameter and isn't saved.

## Knobs

- The drawing is CSS on the existing `.knob` element, driven by the `--value` custom property that `params.ts` already sets: a 270° ring (track at 15% ink, value in ink, from −135°), a coloured disc with a 3 px ink outline, an ink copy of the disc offset as its shadow, and an ink pointer rotated to −135° + 270° × value.
- Handling is unchanged: drag up and down, Shift for ten times finer, double-click for the default, arrow keys, Home and End.
- Normal knobs are 80 px; the hero is 180 px with its value inside the disc.
- A focused knob shows a 3 px ink outline around its control.

## The graph and caption

`plot.ts` draws the graph as SVG paths from the parameters' current values, listening to their slider states, on a 0 to −60 dB scale against time. The curves illustrate the mode; they aren't measurements.

| Mode | Graph | Caption |
| --- | --- | --- |
| Plate | the decay line from Predelay to Predelay + Decay, with a wobble of 3 dB × Depth at Rate, filled | "The wobble is the tank's modulation" |
| Moorer | left: the 19 early taps of `moorerHall` as stems, height gain × Early, over the first Predelay + 100 ms; right: the comb tail | "19 early taps × Early, then the combs' tail" |
| FDN | left: the 16 × 16 Hadamard signs as ink squares; right: the decay of the lows (Decay) and, dashed, of the highs at the Damping frequency (Decay / 2), unless Damping is off | "Highs at 6.0 kHz fade in 1.00 s", or "Damping off: every frequency fades alike" |
| Gerzon | the two slopes: the first 10 dB at the early slope, then the late tail; a stem for the dry part at Balance below 1 (D in dB); a dial for Spread, 0° to 45° | "Below this Balance's floor: the tail is 0.92 s" when Decay is under the floor, else "Fixed start, then the late tail · dial: Spread" |
| Tape echo | the first 2 s of the echo train: a stem for each repeat, at Echo × its level, from a 1 ms simulation of the loop; the springs as a faint fill from Spring's level, falling 60 dB over 2 s | "Heads 1+3 · each repeat −6.9 dB" (20 log₁₀ of the gain per pass), "Heads 1 · one repeat each" at Intensity 0, or "Past the threshold: the loop sustains itself" |

Gerzon's numbers in the page:

- The floor is 3 × 0.1225 s × Size / −log₁₀ D, D = 0.8 (1 − Balance); none at Balance 1. This is the formula `docs/gerzon.md` gives, so the caption is right.
- The late tail is the larger of Decay and the floor.
- The early slope is drawn from the measured 4.2, 1.5 and 1.0 s at Balance 0, 0.5 and 1, joined by straight lines and scaled by Size. It is for the drawing only; the caption gives no number for it.

## The window

- The panel is laid out at 1040 × 540 design pixels, 680 with the test player card. `panel.ts` sets the page's `zoom` to the smaller of window width / 1040 and window height / design height, on load and on every resize, so the panel keeps its proportions; the spare space shows the mode's ground.
- `defaultWidth` becomes 1040, `defaultHeight` 540 and `auditionHeight` 140. The resize limits stay at half to three times.

## Fonts

- `@fontsource/archivo` (500, 700, 900) and `@fontsource/space-mono` (400, 700), added with pnpm, imported in `main.ts`, Latin subset only. Vite copies the `.woff2` files into `ui/dist`, flat, and the resource provider already serves `font/woff2`.
- Both are under the SIL Open Font License 1.1. Its text goes in `ui/fonts-OFL.txt`, which is named in the README's licence section.

## Tests

Page (Vitest), with the stand-in backend:

- Each mode shows exactly its groups from the table above, in order, and hides the others' groups.
- The hero label reads "Late tail" in Gerzon and "Decay" in the others; the FDN's Damping knob reads "Half decay".
- The tape echo shows Repeat rate in place of Decay, reading head 1's delay (111 ms at 0.5); its graph has one stem per chosen head at Intensity 0, and its caption says when the loop sustains itself.
- Every copy of a parameter's knob shows the same value text, and moving one moves the others.
- The panel's `data-mode` follows the Mode parameter.
- Grains: the button opens the grain groups and hides the mode's, sets `aria-expanded`, reads "Back to <mode>", and closes when Mode changes; the summary reads "off" while On is off and the order and three values otherwise; the Order menu lists Pre, Post and Parallel; times from 1 s read in seconds.
- Bypass shows `aria-pressed`.
- `plot.ts`, as plain functions of the values:
  - every decay line reaches −60 dB at Predelay + its decay time;
  - Moorer draws 19 stems, and none at Early 0;
  - the FDN draws the dashed line only when Damping is under its maximum;
  - Gerzon's floor is 3.79 s at Balance 0, 0.92 s at 0.5 and none at 1 (Size 1), and 1.385 s at Balance 0.5 and Size 1.5;
  - the tape echo's head delays run from 177 to 69 ms; one head's repeats fall by the gain per pass; the springs draw only when Spring is up; the tail ends after 60 dB of the longest head's repeats, and is infinite past the threshold;
  - each caption case reads as the table says.
- `panel.ts`: the zoom for a window of 2080 × 1080 is 2, of 520 × 540 is 0.5, of 1040 × 680 with the test player is 1.
- The test player's controls are all present inside its card (the existing audition tests pass unchanged).

C++: the existing tests pass; nothing they check changes.

## Done means

AGENTS.md's list, and also:

- `pnpm build` puts the font files in `ui/dist` with flat names.
- The Standalone app opens at 1040 × 680, runs for 6 s and is closed by its PID.
- The docs that describe the old page (`docs/agents/parameters-and-page.md`, "Bind a control" and "The window"; `docs/moorer.md`, "The page"; the page sections of `docs/fdn.md` and `docs/gerzon.md`; AGENTS.md's table) point here instead.
