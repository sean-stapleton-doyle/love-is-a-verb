# Algorithms, families and styles

## Goal

The reverb menu has nine entries and will get more. Before release, give it a structure that can grow, and give Expanse its first set of characters.

1. **Mode becomes Algorithm**, and the menu is grouped into three families.
2. **Expanse gets a Style menu** with six styles: today's sound and five new ones.

### In scope

- The rename, in the parameter, the code, the page and the docs.
- The families, as headings in the page's menu.
- The styles Wide, Gather, Cluster, Swell, Twins and Halo.
- Room in both menus for later additions, so that they don't disturb recorded automation.

### Out of scope

- Styles for the other algorithms.
- Presets. A style doesn't move any knob.
- Delays locked to the host's tempo, ducking and sparkles.
- Any change to how the nine algorithms sound today.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Literature also says |
| --- | --- | --- |
| Algorithm | One reverb: its code and its knobs. It was called a mode | mode, type, program |
| Family | A heading in the Algorithm menu. It has no code of its own | category, bank |
| Style | A set of numbers inside one algorithm that changes its character and leaves its knobs alone | mode, variation |

"Mode" leaves the glossary as a name for a reverb.

## How it fits together

```mermaid
flowchart LR
  menu["Algorithm menu<br/>three families"] --> algorithm["Algorithm<br/>nine reverbs"]
  algorithm --> expanse["Expanse"]
  styles["Style menu<br/>six styles"] --> numbers["Style<br/>numbers only"]
  numbers --> entry["Entry<br/>smear, swell or twin"]
  numbers --> lines["16 lines<br/>lengths, halves, send"]
  expanse --> entry
  entry --> lines
```

## Families

| Family | Algorithms |
| --- | --- |
| Rooms | Plate, Moorer, FDN, Gerzon |
| Echoes | Tape echo, Expanse |
| Textures | Ambient, Spectral, Resonator |

- The page's menu shows the families as headings. Hosts can't show headings, so their lists are flat.
- The list's order changes to the order in this table, so a host's flat list keeps each family together too.
- A family isn't a parameter, and the code never asks which one an algorithm belongs to. The table lives on the page.

## Room to grow

A host records a menu choice as a fraction of the list's length. If a released plugin goes from nine entries to ten, recorded automation points at the wrong entries.

So both lists have a fixed length from the start: **32 algorithms and 16 styles**. The unused places are named "Spare 10", "Spare 11" and so on. Adding an algorithm later renames a spare and moves nothing.

- The page never shows the spares.
- A host's own list does show them. A spare sounds like Plate, or like Wide.
- An algorithm added later goes at the end of a host's list, but under its family on the page.

## Styles

A style changes how echoes start, multiply and settle. Decay, Delay, Warp, Density, Tone, Low cut, Rate and Depth keep their values and work in every style.

| Style | What you hear | What makes it |
| --- | --- | --- |
| **Wide** | today's Expanse, and the default | today's numbers, unchanged |
| **Gather** | separate echoes at first, which multiply into a wash | no smear at the entry |
| **Cluster** | a thick, close reverb with a slower echo inside it | much shorter lines beside the main one |
| **Swell** | no attack: the sound rises over a few Delays, then falls | Ambient's Bloom at the entry, 2.5 Delays long, 4 s at most |
| **Twins** | every echo comes as a pair | the input enters twice, the second time 3/8 of a Delay later and 2 dB quieter |
| **Halo** | clean, even echoes, each with a reverb around it | half the lines are an echo, half are a reverb that the echo feeds |

The characters come from the notes on Valhalla Supermassive's modes: slow attack (Andromeda, Leo, Sagittarius, Triangulum) for Swell, double echoes (Hydra) for Twins, delay with reverb (Aquarius, Pisces) for Halo, sparse echoes that build up (Orion, Cassiopeia) for Gather, and dense with short echoes (Pleiades, Sirius) for Cluster. The notes describe sounds, not insides, so these designs are our own and won't sound identical.

"Filtered decay", in several of the notes, is what Tone already does. "Very long echoes" is Delay.

### Halo

In the other styles Density mixes all the lines, so more reverb means blurrier echoes. Halo keeps them apart:

- **Echo half**: one line a side, never mixed. The echoes stay exact at any Density.
- **Reverb half**: eight short lines, fully mixed. Each echo is smeared and sent in, and nothing comes back.
- **Density is the reverb's level**: none at 0, about level with the echo at 0.5, louder than it at 1. The knob reads "Reverb" in this style. The parameter is the same, and so is the LFO's target.
- **The reverb fades in a quarter of Decay.** If both faded at the same speed, the reverb would keep growing against the echoes, by 9 dB over eight of them. This way the balance holds to within 1.5 dB.
- **Warp** sets the size of the reverb. At 0 all the lines are as long as Delay, so the reverb falls on the echoes and disappears into them.

### Changing style

The tail keeps ringing and takes on the new character:

1. The input to the lines closes over 20 ms.
2. The entry stage is cleared and switched.
3. The input opens over 20 ms, while the lines crossfade to their new lengths over 100 ms, as for a new Delay.

The send into Halo's reverb opens only once the halves are fully apart. While they still mix, the send would be feedback, and the sound could grow.

A change during a change waits for its end.

### Level and length

- Each style has an output level of its own, set so that all are within 3 dB of Wide at the defaults.
- The tail length reported to the host grows by the swell, or by the twin's gap.

## Parameters

| Parameter | ID | Choices | Default |
| --- | --- | --- | --- |
| Algorithm | `algorithm` (replaces `mode`) | the nine above, in that order, then 23 spares | Plate |
| Style | `expanseStyle` (new) | Wide, Gather, Cluster, Swell, Twins, Halo, then 10 spares | Wide |

That makes 82 parameters.

The plugin isn't released, so `mode` can go. **A project saved before this opens on Plate**, whatever its mode was. Pick the algorithm again; every knob keeps its value.

## The page

- The menu beside "Reverb" is grouped by family.
- In Expanse, a **Style** menu sits beside it, where Ambient has Hold.
- The one-line description follows the style.
- The graph draws the style's own echoes: pairs in Twins, a rise in Swell, echoes with a reverb between them in Halo.
- The caption adds what the knobs don't show: "loudest after 2.1 s" in Swell, "in pairs, 225 ms apart" in Twins.
- The panel's size doesn't change.

## The code

- `Mode` becomes `Algorithm` in names, comments and markup: `params::Algorithm`, `AlgorithmCrossfade`, `Source/algorithms/`, `data-algorithms`. That is about 700 places, done in one commit of its own with no change to the sound.
- `ExpanseDescription` keeps what all styles share. A new `ExpanseStyle` holds the numbers that differ, and `Source/algorithms/Expanses.h` lists the six.
- `ExpanseReverb` never asks which style it has. It reads the numbers: a swell of 0 is no swell, and a send of 0 is no halo.

## Stages

Each stage leaves a plugin that builds, passes every check and could be merged alone.

| Stage | What it adds | Done when | What you can do then |
| --- | --- | --- | --- |
| 1. Algorithm | the rename, the new order, the families and the spares | all nine sound exactly as before | see the grouped menu; **merge** it |
| 2. Style menu | the menu, the change of style, Wide, Gather and Cluster | Wide matches today's Expanse; no clicks | hear three styles |
| 3. Swell and Twins | the two new entries, with their graphs | the rise and the pairs are where this spec says | hear five |
| 4. Halo | the two halves and the send | the echoes stay exact, the balance holds, nothing grows | hear all six |
| 5. Finish | CPU, levels, the other docs, clips, the website's page | you have listened | **merge** it |

## Tests

`dsp`:

| Part | Test |
| --- | --- |
| Wide | matches today's Expanse within −100 dB (compared once, while building) |
| Every style | Expanse's present tests for Decay, growth, NaN and denormals, at 44.1, 48, 96 and 192 kHz; within 3 dB of Wide |
| Gather | less than half as dense as Wide 0.7 s after a click, and as dense as noise within 5 s |
| Cluster | at least twice as dense as Wide 0.4 s after a click |
| Swell | loudest between 2.5 and 4 Delays after a click, for Delays from 0.3 to 1.2 s; at least 20 dB quieter in the first Delay |
| Twins | at Density 0, pairs 3/8 of a Delay apart within 1 ms, the second 2 dB down within 0.5 dB |
| Halo | the echoes are the same at every Density; no reverb at 0; the balance moves by less than 3 dB from the first echo to the eighth |
| Changing style | every style to every other in a 220 Hz tone leaves nothing above 3 kHz louder than −60 dB; loud noise while styles change for 60 s doesn't grow |

`render`: each algorithm matches its output before the rename (compared once); a spare sounds like the default; the new parameters are saved and restored; changing algorithm doesn't click. `bindings`: 82 parameters.

Page: the families hold every algorithm once; no spare is shown; the Style menu shows in Expanse alone; the graph and caption for each style.

## Tried first

A prototype outside the plugin, at 48 kHz and Expanse's defaults (Delay 0.6 s, Warp 0.6, Density 0.8), except where noted. Density is of a click's tail, where 1 is as dense as noise:

| Style | at 0.4 s | 0.7 s | 1.3 s | 2 s | 3 s | Loudest at | Steady level against Wide |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Wide | 0.14 | 0.21 | 0.53 | 0.96 | 0.96 | 0.6 s | — |
| Gather | 0.04 | 0.04 | 0.26 | 0.58 | 0.93 | 0.6 s | −0.3 dB |
| Cluster | 0.50 | 0.23 | 0.69 | 1.00 | 0.98 | 0.6 s | +1.5 dB |
| Swell | 0.17 | 0.40 | 0.50 | 0.62 | 0.97 | 2.1 s | 0.0 dB |
| Twins | 0.14 | 0.26 | 0.67 | 0.91 | 0.99 | 0.6 s | 0.0 dB |
| Halo | 0.00 | 0.07 | 0.54 | 0.53 | 0.18 | 0.6 s | +12.5 dB, not yet set |

- **Swell** is loudest after 1.1, 2.1 and 3.9 s for Delays of 0.3, 0.6 and 1.2 s.
- **Twins** gives clean pairs at Density 0. At 0.4 the first pair still stands 15 dB or more above the wash.
- **Halo's reverb against its echo** is −6 dB at Density 0.25, −0.6 dB at 0.5 and +2.4 dB at 1, by the third echo. Its low figures are where an echo, or the fade of its short reverb, stands out in the window measured.

The prototype didn't change style while running.

## Risks

- **Halo is the thinnest.** Its reverb has eight lines, not sixteen. Shorter lines raised its density just after an echo from 0.47 to 0.69. The final lengths are chosen by ear.
- **CPU and memory.** Swell's Bloom reads 48 taps a side and holds 4 s, about 1.5 MB at 48 kHz and 6 MB at 192 kHz.
- **The rename touches almost every file.** Doing it first, alone, keeps it easy to check.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- Every style uses under 5 % of one core at 48 kHz in Release.
- The page is looked at in a rendered picture, at full size and at half.
- You listen, with the test player's electric piano: each style can be told from the others without looking.
- The other docs follow: [expanse.md](expanse.md), [ui.md](ui.md), [domain-model.md](domain-model.md), AGENTS.md.
