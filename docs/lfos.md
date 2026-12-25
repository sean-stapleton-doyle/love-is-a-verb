# LFOs: slow movement you can steer

## Goal

Long, sustained sounds should keep changing without a hand on a knob. Two additions:

1. **Rate and Depth** replace Drift in Ambient and Expanse, so the speed and the amount of the delay lines' movement are separate.
2. **Two LFOs** that each move one other control, very slowly if you like: up to 100 s a cycle.

### In scope

- `ambientRate`, `ambientDepth`, `expanseRate` and `expanseDepth`, in place of `ambientDrift` and `expanseDrift`.
- LFO 1 and LFO 2, each with Rate, Shape, Amount and Target.
- A Motion band on the page that shows them moving.

### Out of scope

- LFOs locked to the host's tempo. They came later: [buffer-and-sync.md](buffer-and-sync.md), "LFOs", and "Synced to the song" here.
- An LFO on Expanse's Delay or Warp. Each change of those crossfades for 100 ms, so an LFO would step instead of glide. Depth moves the delay times smoothly.
- An LFO on Decay, on a switch or on a menu.
- More than one target for each LFO, one LFO moving another, and envelopes or level followers.
- Rate and Depth in the other algorithms. Plate and the FDN have them already.
- New characters for Expanse, such as a slow attack or double echoes.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| LFO | A slow, repeating or random curve that moves a control | — | low-frequency oscillator |
| Rate (LFO) | Cycles a second | Hz | speed, frequency |
| Amount | How far an LFO moves its target, and which way first | −100 to 100 % | depth, intensity |
| Target | The control that an LFO moves | — | destination |
| Travel | A knob's whole turn, from its smallest value to its largest | — | normalised range |

"Drift" leaves the glossary. "Rate" and "Depth" keep the meanings they have in the plate and the FDN.

## How it fits together

```mermaid
flowchart LR
  lfos["LFO 1 and LFO 2"] --> targets["Targets<br/>the knob's value plus the LFO's push"]
  params["Parameters<br/>the knobs"] --> targets
  targets --> grains["Grains<br/>Position, Pitch, Density"]
  targets --> algorithms["The active algorithm<br/>Tone, Low cut, Width, Density, Shimmer"]
  targets --> mix["Mix"]
  lfos -->|30 times a second| page["Motion band<br/>and the moving mark on the knob"]
  motion["Rate and Depth"] --> lines["Ambient's and Expanse's delay lines"]
```

Rate and Depth stay inside the two reverbs. The LFOs are outside them, in the processor, so a reverb never knows whether a setting came from a knob or an LFO.

## Rate and Depth in Ambient and Expanse

Drift already moves each of the sixteen lines on a sine of its own. One knob sets both things: at Drift d the lines move by d × 4 ms, at (0.5 + 0.5 d) of their full speeds.

Now:

- **Rate** is the average speed of the sixteen sines. Each line keeps its own ratio to that average, from 0.22 to 1.8, so no two lines move together.
- **Depth** is how far they move, up to 8 ms, twice as far as Drift went.
- **A limit on speed.** Moving a delay bends the pitch, and by more the faster it moves. At Depth 1 a line moves by 8 ms, or by as much as bends the pitch by 2 % (35 cents) on one pass, if that is less. Fast settings therefore turn into a chorus instead of a siren. Drift reached 1 % at most.
- In Expanse a line still never moves by more than a tenth of its length.
- At Depth 0 nothing moves.

The defaults are today's movement, worked out from Drift's:

| | Drift today | Rate | Depth |
| --- | --- | --- | --- |
| Ambient | 0.5 | 0.167 Hz | 0.25 |
| Expanse | 0.4 | 0.156 Hz | 0.20 |

## The LFOs

### Rate

0.01 to 2 Hz: from 100 s a cycle to two cycles a second. The settings that the LFOs move are smoothed over 50 ms so that knobs don't click. At 2 Hz that takes 15 % off an LFO's swing, and at 4 Hz it would take 38 %, so the range stops at 2.

### Shape

| Shape | What it does |
| --- | --- |
| Sine | rounds off at each end |
| Triangle | moves at one speed and turns at the ends |
| Random | glides to a new random value every cycle, without a corner |

Random's values come from a fixed seed for each LFO, so two renders of a project are the same.

### Amount

The LFO moves its target around where the knob is set. At ±100 % it swings by half of the knob's travel each way, so a knob at the middle sweeps its whole range. A negative Amount starts downwards.

- It works on the knob's travel, not its units. An even swing in Tone is then even to the ear.
- The result stops at the ends of the range. With Tone fully open, only the darker half of the swing is heard.
- The default is 25 %. For grain Pitch that is ±3 semitones.

### Target

The list is the same in every algorithm. A target means the control that does that job in the algorithm you're in:

| Target | Moves |
| --- | --- |
| Off | nothing; the default |
| Mix | Mix |
| Tone | Tone in Ambient and Expanse; Damping, or Half decay, in Plate, Moorer, FDN, Gerzon and Spectral; Brightness in Resonator; Treble in Tape echo |
| Low cut | Low cut in Ambient and Expanse |
| Width | Width, in the algorithms that have it |
| Echo density | Density in Expanse |
| Shimmer | Shimmer's Amount in Ambient |
| Grain position | the grains' Position, in the Cloud engine |
| Grain density | the grains' Density, in the Cloud engine |
| Grain pitch | the grains' Pitch, in both engines |

- Where the algorithm or the engine doesn't have the control, the LFO does nothing, and the page says so.
- **Two LFOs on one target** add up, and the sum stops at the ends of the range.
- **A new Target or Shape** fades the LFO out over 20 ms, changes, and fades it back in, as Order does.
- Each grain takes the position and pitch of the moment it starts, and keeps them. A cloud therefore spreads across the swing instead of sliding with it.

### Timing

- The LFOs move the settings every 64 samples, counted across the host's blocks. The sound doesn't depend on the block size.
- They run freely and start from 0 when playback is prepared. Changing the algorithm doesn't restart them. Bypass pauses them.
- While two algorithms crossfade, both follow the LFOs.
- They don't write to the parameters. The knob stays where you put it, the host records no automation, and automating the knob moves the centre of the swing.
- With both targets Off the present code path runs, and the output is the same as without LFOs.

### Synced to the song

Click the value under Rate to pick a note length ([buffer-and-sync.md](buffer-and-sync.md)). A cycle then lasts the note, halved or doubled until it is between 0.5 and 100 s.

- While the host plays, the LFO's place is the song's position divided by the note, so a bar sounds the same every time: after a jump, in a loop and in a render.
- Random's value for each cycle comes from the cycle's number and the LFO's seed.
- A jump of more than two steps of 64 samples, a new note, and a change to or from Free fade the LFO out over 20 ms, move it and fade it back in.
- When the host stops, the LFO runs on from where it is, at the last tempo. When the host starts again, it fades to the song's place.

## Parameters

| Parameter | ID | Range | Default | Shown |
| --- | --- | --- | --- | --- |
| Rate (Ambient) | `ambientRate` (new) | 0.02 to 5 Hz, skewed, centre 0.3 | 0.167 Hz | Hz |
| Depth (Ambient) | `ambientDepth` (new) | 0 to 1 | 0.25 | % |
| Rate (Expanse) | `expanseRate` (new) | 0.02 to 5 Hz, skewed, centre 0.3 | 0.156 Hz | Hz |
| Depth (Expanse) | `expanseDepth` (new) | 0 to 1 | 0.20 | % |
| LFO Rate | `lfo1Rate`, `lfo2Rate` (new) | 0.01 to 2 Hz, skewed, centre 0.1 | 0.05, 0.03 Hz | s a cycle below 1 Hz, else Hz |
| LFO Shape | `lfo1Shape`, `lfo2Shape` (new) | Sine, Triangle, Random | Sine, Random | |
| LFO Amount | `lfo1Amount`, `lfo2Amount` (new) | −1 to 1 | 0.25 | % |
| LFO Target | `lfo1Target`, `lfo2Target` (new) | the list in "Target" | Off | |

`ambientDrift` and `expanseDrift` go. That makes 71 − 2 + 4 + 8 = 81 parameters.

The plugin isn't released, so the two IDs can go. A project saved before this opens with the new defaults for Rate and Depth, whatever its Drift was.

## The page

- **Ambient and Expanse**: the Space card becomes **Motion** (Rate, Depth), as in Plate and the FDN. Width joins the Tail card in Ambient (Tone, Low cut, Width) and the Spread card in Expanse (Density, Width).
- **Motion band**: a new band under the other two, 96 px high, with LFO 1 on the left and LFO 2 on the right. Each has its Target menu, Shape menu, Rate and Amount, and a small mark that shows where it is in its swing.
- **On the target's knob**, a mark on the ring moves with the LFO. The knob itself doesn't turn.
- Where a target does nothing, the LFO's half of the band greys and says why: "Not in this reverb", "Not in Taps", "Grains are off", "Set by Timing" or "Held". Controls that do nothing are now grey over the whole page: [ui.md](ui.md), "Greyed controls".
- The panel grows from 756 to 852 px, and from 896 to 992 px with the test player. It still opens at the largest size that fits the screen, so on a laptop everything is a little smaller.
- The positions reach the page with the output meter's event, 30 times a second.

The band is the part most likely to change once seen, so stage 4 starts with a picture of it.

## Stages

Each stage leaves a plugin that builds, passes every check and could be merged alone.

| Stage | What it adds | Done when | What you can do then |
| --- | --- | --- | --- |
| 1. Rate and Depth | The four new parameters in place of Drift, in both reverbs and on their cards | the defaults match the old Drift within −100 dB; the pitch limit holds | hear and **merge** it |
| 2. The LFO | `Source/dsp/Lfo.h`: three shapes, on its own, with its tests | rate, range, smoothness and repeatability pass | nothing to hear yet |
| 3. Targets | Eight parameters, the target table, and the 64-sample updates in the processor | every target moves its control in every algorithm; Off changes nothing; no clicks | use it through the host's own controls |
| 4. The Motion band | A picture first, for your yes; then the band and the moving marks | page tests and pictures, at full size and at half | use it on the page |
| 5. Finish | CPU in Release, the other docs, clips, the defaults set by ear | you have listened | **merge** it |

## Tests

`dsp`:

| Part | Test |
| --- | --- |
| Rate and Depth | at the defaults, against the old Drift, within −100 dB (compared once, while building); a 1 kHz tone bends by no more than the limit on one pass at any Rate; nothing moves at Depth 0 |
| Decay and level | Ambient's and Expanse's present tests pass at the ends of Rate and Depth |
| Shapes | each stays within ±1; Sine and Triangle repeat at Rate within 0.1 %; Random never jumps, averages near 0 and repeats with its seed |
| All | no NaN, denormal or growth at 44.1, 48, 96 and 192 kHz |

`render`:

| Part | Test |
| --- | --- |
| Off | with both targets Off, the output is identical to that without the LFOs, whatever the other LFO settings |
| Every target | in every algorithm that has it, the setting swings as far as Amount says; elsewhere the output is unchanged |
| Block size | blocks of 32, 64, 441 and 2048 samples give the same LFO positions at the same sample |
| Clicks | each target at 2 Hz and 100 %, and changes of Target and Shape leave nothing above 3 kHz in a 220 Hz tone louder than −60 dB, or than 3 dB over what the algorithm makes by itself; for Tape echo, by itself with Treble at its top |
| Parameters | the LFOs leave every parameter's value alone; the new ones are saved and restored |

The 220 Hz test doesn't suit grain Position, Density and Pitch, whose grains change the tone by design. They are checked for jumps between samples instead.

`bindings`: 81 parameters. Page: the band, the menus, the value formats, "Not in this reverb", and the moving marks.

## Risks

- **CPU.** Today an algorithm's settings are worked out once a block. With an LFO on, the active algorithm's are worked out every 64 samples. Stage 3 measures it before the page is built.
- **Block size.** Some settings in the older algorithms are smoothed once a block, by an amount that depends on its size. The LFO's push has to go in after that smoothing.
- **Tap pitch.** The taps take a new pitch at once. The test for clicks may show that it needs smoothing.
- **Space.** 96 px more panel makes everything smaller on a small screen.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- The LFOs add less than 1 % of one core at 48 kHz in Release, in every algorithm.
- The page is looked at in a rendered picture, at full size and at half.
- You listen, with the test player's electric piano: a held Ambient chord and an Expanse wash both keep moving for a minute, with no clicks and no seasickness.
- The other docs follow: [ambient.md](ambient.md), [expanse.md](expanse.md), [ui.md](ui.md), [domain-model.md](domain-model.md), AGENTS.md.

## Built: what was measured

At 48 kHz, in Release, on the machine it was built on:

| | Measured | Limit |
| --- | --- | --- |
| CPU that both LFOs add | 0.02 % of one core; 0.34 % in Resonator | 1 % |
| Rate and Depth against the old Drift, at Drift's exact speeds | −134.8 dB in Ambient, −108.7 dB in Expanse | −100 dB |
| The largest bend on one pass, at Depth 1 | 0.2 % at 0.02 Hz, 1.5 % at 0.167 Hz, 2.0 % at 1 and 5 Hz | 2 % |
| The same while Rate jumps | 2.8 % | — |
| Target Mix at Amount 100 %, from the middle | 0.014 to 0.986 | 0 to 1 |
| A new Target, until it changes | 21 ms | 20 ms, in steps of 64 samples |
| Above 3 kHz in a 220 Hz tone, any target at 2 Hz and 100 % | −64 dB or less; −56 dB for Tone in Tape echo, which makes −55 dB by itself with Treble at its top | −60 dB, or 3 dB over the algorithm's own |

- The defaults, 0.167 and 0.156 Hz, are Drift's 0.166875 and 0.15575 Hz rounded. The movement sounds the same, but a long render won't match the old one sample for sample.
- On the page, Random's curve is the glide it is on now, from its last value to its next, since what comes after isn't known yet.
- An LFO on Grain density does nothing while Timing is a note length, as the knob does.
