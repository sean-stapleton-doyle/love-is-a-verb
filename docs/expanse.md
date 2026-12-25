# Expanse: a network of very long delays, and playing over a hold

## Goal

Two additions for soundscapes that share one new part, a mixing matrix that can be turned like a knob.

1. **Expanse**, a ninth algorithm. Sixteen delays of up to 2 s feed each other. At one end it is a clean, repeating echo; at the other, a vast wash that takes seconds to gather. Ambient swells and climbs; Expanse repeats, scatters and dissolves.
2. **Play over**, in the Ambient algorithm. Hold keeps the chord in one half of the tank, and what you play next gets a live reverb of its own in the other half. Today Hold lets nothing in.

Valhalla Supermassive is the best-known reverb of the first kind. Its insides aren't published, so this is a design of our own with the same kinds of control, and it won't sound identical.

### In scope

- The Expanse algorithm: Decay, Delay, Warp, Density, Rate, Depth, Tone, Low cut, and its page.
- Play over: one new button beside Hold.
- The turning matrix, shared by both.

### Out of scope

- Delay locked to the host's tempo. It came later: [buffer-and-sync.md](buffer-and-sync.md).
- Hold in Expanse. Its Decay goes up to 120 s instead.
- Sparkles (single notes picked from the tail and shifted up). A later spec.
- Changes to the other algorithms, the grains or Mix.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Delay (Expanse) | The longest line's length, and the time between clean echoes | s | delay time |
| Warp | How far the other lines are shortened from Delay | 0 to 1 | — |
| Density | How much the lines feed each other | 0 to 1 | diffusion, mixing |
| Turn | The angle of one 2 × 2 kernel of the matrix: 0° keeps two groups of lines apart, 45° mixes them fully | degrees | kernel angle |
| Play over | While held, half the tank stays live | on or off | selective freeze |

## The turning matrix

The Hadamard matrix that the FDN and Ambient use is four steps of 2 × 2 mixes, one for each bit of a line's number. Each step is this kernel at 45°:

```
cos θ   sin θ
sin θ  −cos θ
```

The new version gives each step an angle of its own. It loses and adds no energy at any angle, so an angle can move while sound is going round. This is the matrix family in Coppola, "Fast Parametric Matrices for Lossless Feedback Delay Networks" (DAFx 2026), written afresh.

The FDN keeps its fixed matrix, so its output doesn't change.

## Expanse

```mermaid
flowchart LR
  input["Input, left and right"] --> pre["Predelay, Low cut"]
  pre --> smear["Smear<br/>four allpasses a side, by Density"]
  smear --> lines["16 lines, 8 a side<br/>up to 2 s, drifting"]
  lines --> absorb["Decay and Tone"]
  absorb --> matrix["Turning matrix<br/>by Density"]
  matrix --> swap["Swap sides"]
  swap --> limit["Soft limit"]
  limit --> lines
  absorb --> width["Width"]
  width --> output["Output"]
```

### Lines: Delay and Warp

Each side has eight lines. The first is always Delay long. The others are Delay × rᵂᵃʳᵖ, with ratios r from 0.93 down to 0.31 that differ between the sides.

- At **Warp 0** all sixteen are equal: one clean echo every Delay.
- As Warp rises the others arrive earlier and earlier, scattered around the main echo and differently on each side, which widens the sound.
- A new Delay or Warp crossfades from the old lengths to the new over 100 ms, so turning a knob doesn't sweep the pitch. A change during a fade waits for its end, as in Bloom.

### Density

Density turns three of the matrix's four steps from 0° to 45°. The fourth always swaps left and right, so an echo from one side answers from the other.

- At **Density 0** one line a side is in use: a plain echo that crosses sides, whatever the Warp.
- At **1** every line feeds all eight of the other side: the echoes multiply on each pass and dissolve into a wash.
- **The input and output follow the angle.** The sound enters along the one direction that the matrix leaves alone, (cos θ/2, sin θ/2) for each step. With a plain Hadamard matrix and equal lines, some echoes would vanish.
- **The output also listens across that direction**, by an amount that grows with Density. At Warp 0 this adds nothing. Otherwise it lifts the wash by 4 to 6 dB against the main echo and makes the sides differ.
- **Smear**: Density also crossfades the input into four allpasses, as in Ambient, so that a drum hit thickens instead of rattling. At Density 0 it is off and the echoes are exact.

### The rest

- **Decay** is a time, as in the other algorithms, not a feedback amount: each line's gain is worked out from its length, so changing Delay or Warp doesn't change how long the tail lasts.
- **Tone** halves the decay at its frequency, with Ambient's absorption filter.
- **Rate and Depth** move each line on its own slow sine, by up to 8 ms, or a tenth of the line if that is less, as in Ambient. They replaced one knob, Drift ([lfos.md](lfos.md)). Even at Warp 0 the echoes then come slowly apart, more so on every pass.
- **Level**: a longer Decay or a shorter Delay piles up more sound. The input makes up for half of that, in decibels, as in Ambient.
- **A soft limit** guards the loop, as in Ambient.
- **Moving lines** cost the top octave a little on every pass, so at the longest Decay the very highest sounds fade sooner.
- **Memory**: sixteen lines of 2 s take about 8 MB at 48 kHz and 34 MB at 192 kHz, allocated when the plugin is prepared, whatever the algorithm. Clearing that much on the audio thread would take too long, so a reset only marks where the new sound starts, and nothing older is read.

## Styles

Expanse has six styles, set by its **Style** menu: Wide, Gather, Cluster, Swell, Twins and Halo. [algorithms-and-styles.md](algorithms-and-styles.md) says what each one is. Everything on this page describes **Wide**, the default. The others differ in this:

- **Entry**: Smear is off in Gather. Swell has Ambient's Bloom in its place, and Twins sends the input in twice.
- **Lines**: Cluster and Halo have shorter ones, so Warp reaches further down.
- **Matrix**: in Halo, half the lines are an echo that doesn't mix and half are a reverb, and Density is the reverb's level.
- **Tail length**: Swell adds its rise to it, and Twins the gap between its pair.

Measured at the defaults, at 48 kHz in Release, on the machine it was built on:

| | Wide | Gather | Cluster | Swell | Twins | Halo |
| --- | --- | --- | --- | --- | --- | --- |
| Density of a click's tail at 0.4 s, against noise | 0.15 | 0.03 | 0.50 | 0.23 | 0.15 | 0.00 |
| at 0.7 s | 0.23 | 0.05 | 0.26 | 0.52 | 0.29 | 0.25 |
| at 2 s | 0.95 | 0.55 | 0.98 | 0.61 | 0.92 | 0.84 |
| Steady level against Wide | — | −0.3 dB | 0.0 dB | −0.4 dB | 0.0 dB | −0.1 dB |
| CPU at 48 kHz | 0.5 % | 0.5 % | 0.5 % | 0.6 % | 0.6 % | 0.5 % |
| CPU at 192 kHz | 2.3 % | 2.3 % | 2.3 % | 2.7 % | 2.5 % | 2.4 % |

- **Wide** is the Expanse from before the styles, bit for bit.
- **Swell** is loudest 1.05, 2.05 and 4.05 s after a click, for Delays of 0.3, 0.6 and 1.2 s. The first Delay is at least 43 dB quieter.
- **Halo's reverb against its echo**, from the first echo to the eighth: −5.7 to −3.5 dB at Density 0.25, −0.4 to 1.8 dB at 0.5, 2.6 to 4.8 dB at 1.
- **Decay** is within 8 % of its time in every style.
- **Changing style** leaves nothing above 3 kHz in a 220 Hz tone louder than −77 dB.

## Play over

When Hold is pressed with Play over on, over 50 ms:

1. One step of the matrix turns from 45° to 0°, which splits the tank into two halves of eight lines. Each half has left and right lines and the full spread of lengths.
2. The held half stops fading, with Tone off. The other half goes on fading at Decay.
3. The input, which Hold normally closes, turns towards the live half only. So does Shimmer, so the held chord stays at its pitch while what you play over it climbs.
4. The soft limit no longer acts on the held half, so loud playing can't press it down.
5. The held half comes out 3 dB louder, because it kept half of the sound. The hold is as loud as the tail it caught.

Releasing Hold turns everything back: the halves mix again, and it all fades at Decay.

- **Adding to the pad**: turn Play over off during a hold. Both halves then hold, so what is still ringing joins the pad. Each time this is done, the pad ends up 3 dB quieter than the two parts together.
- **With Play over off**, Hold works as it does now.
- The live half has eight lines instead of sixteen, so it is a little thinner. Bloom still smears everything before it.

## Parameters

| Parameter | ID | Range | Default | Shown |
| --- | --- | --- | --- | --- |
| Algorithm | `algorithm` | adds Expanse | Plate | |
| Style | `expanseStyle` | Wide, Gather, Cluster, Swell, Twins, Halo | Wide | menu |
| Decay | `expanseDecay` (new) | 1 to 120 s, skewed, centre 15 | 20 s | s |
| Delay | `expanseDelay` (new) | 0.05 to 2 s, skewed, centre 0.5 | 0.6 s | ms, s; a note length when synced (`expanseDelaySync`, [buffer-and-sync.md](buffer-and-sync.md)) |
| Warp | `expanseWarp` (new) | 0 to 1 | 0.6 | % |
| Density | `expanseDensity` (new) | 0 to 1 | 0.8 | % |
| Rate | `expanseRate` | 0.02 to 5 Hz, skewed, centre 0.3 | 0.156 Hz | Hz |
| Depth | `expanseDepth` | 0 to 1 | 0.20 | % |
| Tone | `expanseTone` (new) | 1 to 20 kHz, skewed | 6 kHz | Hz, "open" |
| Low cut | `expanseLowCut` (new) | 20 to 500 Hz, skewed | 100 Hz | Hz, "off" at 20 |
| Play over | `ambientPlayOver` (new) | off, on | **on** | button |

Predelay and Width are the shared ones. Size isn't used: Delay does its work.

Play over is on by default, so **Hold behaves differently from today** until it is turned off, in saved projects too. The plugin isn't released, so nobody else's projects are affected.

Expanse's tail length is Predelay + Decay.

## The page

| | |
| --- | --- |
| Big knob | Decay (`expanseDecay`) |
| Cards | Echo (Delay, Warp) · Spread (Density, Width) · Tail (Tone, Low cut) · Motion (Rate, Depth) |
| Ground; colours | `#FFBE6B`; `#5EA8FF #FF6B9A #FFD84D #3DDC97 #B98AFF` |
| Description | "Sixteen long delays that feed each other. From one clean echo to a vast, slow wash." |
| Graph | the first echoes as stems, at the times and levels that Delay, Warp and Density give them, under the line of the decay |
| Caption | "An echo every 600 ms, fading over 20.0 s" at Warp or Density 0; otherwise "Echoes at 296 to 600 ms, gone in 20.0 s" |

In Ambient, a **Play over** button sits beside Hold. While held with it on, the caption reads "Held: play over it".

## Tests

`dsp`:

| Part | Test |
| --- | --- |
| Turning matrix | at 45° it matches the Hadamard matrix; energy is kept at every angle, and while the angles move; at 0° two halves don't leak into each other |
| Clean echo | at Warp 0 and Depth 0, echoes 1 to 8 fall in equal steps, within 0.1 dB at Density 0 and 0.4 dB above it, where Smear runs one into the next; at Density 0 a left-only input alternates sides |
| Decay | 60 dB in Decay within 10 %, from 1 to 120 s, at three Delays and Warps; Tone halves it at its frequency |
| Wash | at Density 1 the tail is as dense as noise within 5 s at the defaults for the rest; the sides' correlation is under 0.5 |
| Level | within 12 dB from the shortest Delay to the longest, under steady noise, at the default Decay |
| Every control | moving it leaves nothing above 3 kHz in a 220 Hz tone louder than −60 dB |
| Play over | the held half stays within 3 dB for 30 s; once what was played over it has faded, nothing of it is left; the held sound doesn't climb; the hold is within 1.5 dB of the tail it caught; turned off during a hold, what rings joins the pad |
| Hold alone | with Play over off, Hold passes its present tests unchanged |
| Ambient unchanged | with Hold off, and with Hold alone, the output matches the version before Play over within −100 dB (compared once, while building) |
| All | no NaN, denormal or growth over the ranges, at 44.1, 48, 96 and 192 kHz, with loud noise for 60 s at the longest Decay |

`render`: the new parameters are saved and restored; two renders are identical; switching to and from every other algorithm doesn't click; the tail length; the level at the defaults is within 6 dB of the plate's. `bindings`: every parameter.

Page: the cards, the big knob, Play over, the value formats, the graph and the captions.

## Tried first

A prototype outside the plugin, without Tone, moving lines or Smear, at 48 kHz:

| | Measured |
| --- | --- |
| Echoes 1 to 8 at Warp 0, Decay 10 s, Delay 0.5 s | exactly 3 dB apart, at Density 0, 0.25, 0.5, 0.75 and 1 |
| Time to fall 60 dB at Decay 20 s, Delay 0.6 s | 19.9 to 20.0 s, over the Warps and Densities tried |
| When the tail gets about as dense as noise, Warp 0.6, Density 1 | about 5 s |
| Steady level, Delay 0.05 s against 2 s, before making up for it | 18 dB apart |
| The held half after 30 s of loud playing over it | unchanged, within 0.1 dB |

The 5 s is why Smear was added.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- Under 5 % of one core at 48 kHz in Release for each algorithm.
- The page is looked at in a rendered picture, at full size and at half.
- You listen, with the test player's electric piano: Expanse goes from a clean echo to a wash as Warp and Density rise, and a held chord stays put in Ambient while you play over it. The defaults are a first guess, set by ear before the merge.
- The other docs follow: [ambient.md](ambient.md), "Hold", [ui.md](ui.md), [domain-model.md](domain-model.md), AGENTS.md.

## Built: what was measured

At 48 kHz, in Release, on the machine it was built on:

| | Measured | Limit |
| --- | --- | --- |
| CPU, Expanse | 0.7 % of one core; 3.0 % at 192 kHz | 5 % |
| Time to fall 60 dB, Decay 1 to 120 s, several Delays and Warps, still and moving | within 8 % | within 10 % |
| How dense a click's tail is at Density 1, against noise, at 0.6, 1.2, 2 and 3 s | 0.32, 0.65, 0.91, 0.99 | 0.85 at 4.5 s |
| The sides' correlation | 0.01 | 0.5 |
| Steady level, Delay 0.05 s against 2 s, Decay 20 s | 10 dB apart (13.5 at Decay 10 s) | 12 dB at Decay 20 s |
| The lines under loud pink noise at the defaults | 0.15 | the soft limit's knee, 0.7 |
| Expanse's level against the plate, both at their defaults | −3.8 dB after an impulse, −1.0 dB under steady noise | 6 dB |
| The held half, 32 s later | −0.4 dB | 3 dB |
| What is left in it of 25 s played over it | nothing | 60 dB down |
| The hold against the tail it caught | −0.6 dB | 1.5 dB |
| Ambient against the version before, Hold off and Hold alone | 127 and 113 dB down | 100 dB down |
