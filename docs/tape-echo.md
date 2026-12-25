# The tape echo

## Goal

Add a fifth algorithm, a three-head tape echo with a spring reverb beside it. The tape's speed sets every delay, so turning **Repeat rate** bends the pitch of what is already on the tape. Each repeat goes back through the tape curve and the playback losses, so it comes back darker and softer than the last, and past the threshold of **Intensity** the loop sustains itself.

The research is in [Space_Echo_Design_Research.md](Space_Echo_Design_Research.md): the transport, flutter, tape curve, losses, feedback loop, spring and tone stack, each with its maths and sources. This document picks from it what the first version builds and fixes the numbers. The terms, layers and rules are those of [domain-model.md](domain-model.md) and the earlier algorithms ([moorer.md](moorer.md), [fdn.md](fdn.md), [gerzon.md](gerzon.md)); this document adds to them and doesn't repeat them. The page follows [ui.md](ui.md).

The research models a Roland RE-201. The plugin names the algorithm **Tape echo** and uses no Roland name or mark on the page.

### In scope

- **Tape echo**, a fifth choice of `algorithm` (index 4), switched with the same crossfade.
- The tape path of the research's "Implementation" section: the motor, wow and flutter, the tape delay with three heads, the tape curve (the research's Level 1, a static curve), the record band-pass, the playback loss that follows speed, the tone shelves, the preamp and the feedback loop with its self-oscillation.
- A head selector of seven combinations.
- The spring reverb: two parametric springs, one per channel, beside the echo.
- Ten new parameters; Mix, Predelay and the grains are shared with the other algorithms.
- The page: the Tape echo choice and a panel of its own, as [ui.md](ui.md) sets out for every algorithm.

### Out of scope for now

- The research's Level 2: Jiles-Atherton hysteresis and explicit bias. Its equation is unchecked, and it needs 8 to 16 times oversampling.
- Tape splices, dropouts, hiss, scrape flutter and per-head flutter.
- A measured loss filter (the FIR from the three loss terms). The first version uses the research's cheap form, a lowpass whose cutoff follows speed.
- Tempo sync, and tuning by ear against a real unit (the research's "Measurements to take").
- Stereo input. Like the plate, the Moorer and the FDN, the algorithm takes the mono sum.

## Glossary

Added to [domain-model.md](domain-model.md), "Glossary":

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Tape speed | How fast the tape passes the heads. The only thing that sets the delays | m/s | tape velocity |
| Head | A playback head at a fixed distance from the record head. Its delay is that distance over the tape speed | m | playback head, tap |
| Repeat rate | The control for the motor's target speed, from slowest to fastest | 0 to 1 | speed, rate |
| Motor | The lag between the target speed and the tape speed: faster up than down | s | transport |
| Wow and flutter | Small, quick changes of tape speed: sinusoids from the capstan and pinch roller, and a slow drift | fraction of speed | speed deviation |
| Tape curve | The static saturation the tape applies when it records | — | anhysteretic curve, tape saturation |
| Playback loss | The high-frequency loss at playback. Its cutoff is proportional to tape speed | Hz per m/s | spacing, thickness and gap loss |
| Intensity | The loop gain from the heads back to the record head | 0 to 1 | feedback, regeneration |
| Threshold | The Intensity at which the loop sustains itself | — | self-oscillation point |
| Spring | A parametric spring reverb: two loops of stretched allpass chains | — | spring tank |
| Stretched allpass | A first-order allpass whose unit delay is k samples long | — | dispersion filter |
| Transition frequency | The spring's frequency where its echoes are most delayed, and where its chirps turn | Hz | F_C |

## The algorithm parameter

`algorithm` gains a fifth choice: **Tape echo** (index 4).

| Control | ID | Range | Default | Shown as |
| --- | --- | --- | --- | --- |
| Predelay, Mix, Grains | as before | | | |
| Heads | `tapeHeads` (new, choice) | 1, 2, 3, 1+2, 2+3, 1+3, 1+2+3 | 1 | the choice |
| Repeat rate | `repeatRate` (new) | 0 to 1 | 0.5 | head 1's delay at the target speed, "110 ms" |
| Repeat rate sync | `tapeSync` | Free, or a note length | Free | "1/8D" |
| Intensity | `intensity` (new) | 0 to 1 | 0.3 | % |
| Echo | `echoLevel` (new) | 0 to 1 | 0.5 | % |
| Spring | `springLevel` (new) | 0 to 1 | 0.3 | % |
| Bass | `bass` (new) | −10 to +10 dB | 0 | dB |
| Treble | `treble` (new) | −10 to +10 dB | 0 | dB |
| Input | `inputDrive` (new) | −12 to +24 dB | 0 | dB |
| Wow and flutter | `wowFlutter` (new) | 0 to 1 | 0.3 | % |
| Tape drive | `tapeDrive` (new) | −12 to +12 dB | 0 | dB |

The parameter count goes from 25 to 35. None of the plugin's parameters has been released, so the new IDs take the same AU version hint as the others.

- Decay, Damping, Size, Early, Width, Spread and Balance don't apply in this algorithm. Its panel doesn't show them.
- The research's 12-position mode selector joins the heads and the reverb in one knob. Here they are apart: **Heads** picks the heads, and **Spring** sets the reverb's level (0 is off). Echo at 0 gives the selector's reverb-only position.
- Wow and flutter and Tape drive don't exist on the hardware. The research adds them for the two quantities most likely to need tuning by ear.

## Signal flow

```
in L, R → (granulator, in Pre) → mono sum → Predelay → Preamp (Input) = u
u → Spring L, Spring R
u + feedback + noise → Record band-pass → Tape curve (Tape drive, 2× oversampled)
  → tape (signal and position buffers) → Heads (the chosen ones, summed)
  → Playback loss (cutoff ∝ speed) → Tone (Bass, Treble) → Soft limit = t
t → Echo
t × Intensity gain ÷ heads → feedback
out L = Echo × t + Spring × Spring L;  out R = Echo × t + Spring × Spring R
→ Mix with the dry input
```

Every lossy and nonlinear stage sits inside the loop, so each repeat goes through them once more. The research leaves open whether the tone controls sit inside the loop on the hardware; this build puts them inside, its default, so the tone shapes the repeats as they build up.

## The transport

### Speeds and heads

| Quantity | Value | Basis |
| --- | --- | --- |
| Head delays at the fastest speed | 69, 131, 189 ms | the research's delay ranges (plugin manual) |
| Fastest speed | 0.40 m/s | Roland service notes |
| Head distances | 27.6, 52.4, 75.6 mm | delay × fastest speed |
| Slowest speed | 0.156 m/s | so that head 1 reaches 177 ms, the top of its range |

The research notes that the plugin manual's delay ratio (2.57) and the service notes' speed ratio (3.33) can't both be exact. This build keeps the delays, since they are what the ear hears, and takes the slowest speed from them. So head 1 runs from 69 to 177 ms, head 2 from 131 to 336 ms and head 3 from 189 to 485 ms.

The target speed is v* = v_min · (v_max / v_min)^p, for Repeat rate p: 0 is the slowest speed and the longest delays, 1 the fastest. The default, 0.5, gives 0.25 m/s and 110 ms on head 1.

### Motor

A one-pole lag per sample, with a time constant of 0.5 s when speeding up and 0.9 s when slowing down (the research's starting values). Repeat rate has no other smoothing: the motor is the smoothing, and the pitch glide comes from it.

With a note length ([buffer-and-sync.md](buffer-and-sync.md)), the target speed is the one at which the last head that plays is that far behind: v* = d / t, for the head's distance d and the note's time t. The motor glides to it in the same way.

### Wow and flutter

The speed is v = v̄ · (1 + ε), where ε is the sum of:

- the capstan (radius 2 mm) and the pinch roller (radius 8 mm), each a sinusoid whose phase follows the mean speed (f = v̄ / 2πr), with harmonics 2 and 3 at −6 and −12 dB;
- a drift: white noise through a second-order lowpass at 1 Hz, scaled to its standard deviation.

At Wow and flutter 1 each part's fundamental is 0.15% of the speed and the drift's standard deviation is 0.3%; the control scales them all linearly. These are the top of the research's ranges, which are assumptions, not measurements. The phases and the noise come from a seed per instance, so two instances don't wobble in step.

### Tape position and heads

As in the research's "Discrete implementation": two buffers of one second, written each sample, hold the recorded signal and the tape position X (double precision, an offset taken off whenever it passes 1000 m). Each head keeps a fractional read index, advanced by the ratio of speeds and corrected with one Newton step so that the tape between the record head and the head is the head's distance. The correction is clamped to half a sample per sample. The signal is read with the cubic Hermite interpolator of `DelayLine.h`.

At a steady speed each head's delay is its distance over the speed, and after a change of speed its pitch is the speed now over the speed when that tape was recorded. Neither needs code of its own: both follow from reading the tape by position.

### Heads

Each choice sets a gain of 0 or 1 on each head. A change of choice fades each head's gain over 10 ms; the read indexes keep running, so a head that comes back plays what is on the tape now.

## The record and playback path

### Preamp

y = tanh(G·x + 0.1) − tanh(0.1), with G from Input. The offset adds a little second harmonic. It runs at the host rate with first-order antiderivative antialiasing. It colours both the tape and the springs, as the research says the hardware's input does; the dry signal that Mix blends is the plugin's input, untouched.

### Record band-pass

A second-order Butterworth high-pass at 80 Hz and low-pass at 8 kHz, the research's starting values for the record and playback electronics. The high-pass also stops DC and subsonic build-up in the loop.

### Tape curve

y = tanh(g·D·x) / (g·D), with D from Tape drive. g = 0.63, so that at Tape drive 0 dB a full-scale sine gives 3% third harmonic, the convention for maximum operating level that the research cites. The curve's small-signal gain is 1 at every drive, so Tape drive changes how hard the tape saturates, not how loud it is.

It is the one stage inside the loop that makes new frequencies, and its aliases would go round the loop. It runs at twice the host rate with first-order antiderivative antialiasing. The resamplers are linear-phase half-band FIRs; their latency is taken off every head's distance, so the delays stay exact.

### Playback loss

A second-order Butterworth lowpass whose cutoff is κ · v̄, with κ = 30 kHz per m/s: 12 kHz at the fastest speed and 4.7 kHz at the slowest. The cutoff follows the mean speed, updated every 32 samples. Every head sees the same speed, so one filter after the heads' sum serves all three.

κ is higher than the research's estimate before equalisation (about 8 kHz per m/s), as it suggests: the real unit's equalisers lift the top end back. What matters is that the repeats darken as Repeat rate goes down. Tune κ by ear.

### Tone

A first-order low shelf at 300 Hz and a high shelf at 2 kHz, each ±10 dB with no effect at 0 dB, from the research's shelf forms (bilinear, pre-warped at the corner).

## The loop

The heads' sum, after the playback loss and the tone, is the echo t. The feedback is β · t / n, with β = 1.5 × Intensity and n the number of heads chosen.

- With one head and the tone flat, the loop's filters peak at about 1 near 1 kHz, so the threshold is at Intensity 2/3, where the research asks for it. Boosting Bass or Treble lowers it, as on the hardware.
- Dividing by n keeps the threshold near 2/3 for every choice of heads. Without it, three heads in phase would reach the threshold at Intensity 0.22, and most of the knob would be runaway. Where the heads' delays line up, the loop still has its peaks, so the pitch it sustains at depends on the heads. This choice is made here, not taken from the research.
- Above the threshold the tape curve and the soft limit hold the level, so the sustained tone grows smoothly from silence as Intensity rises.
- White noise at −80 dBFS goes into the record input, so the loop can start from silence. The 80 Hz high-pass keeps DC out.
- The shortest delay is 69 ms, far longer than a block, so the loop needs no special order: each sample, the heads are read, then the tape is written.

### Soft limit

The echo t passes through a soft limit before it goes to the output and back to the record head. Its gain rides the echo's level, with no lookahead and no added delay:

- The level follows |t| at once on the way up and falls with a 0.2 s release on the way down.
- Up to the knee, 0.7 (−3 dBFS), the gain is 1, so ordinary echoes pass unchanged.
- Above the knee the level L is bent towards the ceiling C = 1 (0 dBFS): L(e) = k + (C − k) · tanh((e − k) / (C − k)), which meets the straight line at the knee with the same slope. No sample passes the ceiling.

The limit sits inside the loop, not after it. Above the threshold it lowers the loop's gain until the sustained tone settles just under the ceiling, instead of the loop running hot and the output being squashed. Its other job is the first repeats of a loud input, which the heads' sum and the tone shelves can take past the tape curve's ceiling.

The tape curve still shapes the oscillation. At Tape drive +12 dB its ceiling, 1/(g · D) = 0.40, is below the knee, so the tape alone holds the level, as before; at lower drive the soft limit holds it, and the tone is cleaner. Before the limit, the echo's peak reached 4.6 (+13 dBFS) with three heads at Intensity 1, and 17 (+25 dBFS) with Bass and Treble at +10 dB as well, because the shelves come after the tape curve.

The knee, the ceiling and the release are starting points to tune by ear.

## The springs

Two springs, after the research's "Fitting it to the RE-201": spring L and spring R, fed the preamp's output.

| Spring | Transition frequency | Echo period | Decay |
| --- | --- | --- | --- |
| L | 3.5 kHz | 40 ms | 2 s |
| R | 4.3 kHz | 55 ms | 2 s |

Each is the research's two-loop model:

- **Low loop**: a delay, 100 stretched allpasses (a = 0.6, k = round(f_s / 2F_C)), the loop gain, then a second-order lowpass at F_C. The stretch is a whole number of samples, so the transition frequency realised is f_s / 2k (3.43 and 4.00 kHz at 48 kHz); the research's fractional stretch is left for later. The delay is the echo period less the chain's group delay at DC, kM(1 − a)/(1 + a), so the echo period is the one in the table.
- **High loop**: a delay, 200 plain allpasses (a = −0.6), the loop gain. Its period is half the low loop's, and its output is mixed in 12 dB below the low loop's.
- Each loop's gain is g = 10^(−3·T_loop / T60), from its period and the decay.
- Each loop's delay moves slowly at random (noise through a 2 Hz lowpass, ±8 samples at 48 kHz), to smear the otherwise exact echo spacing.

The allpass coefficients, the high loop's period and level and the modulation are assumptions: the research gives the structure and the chain lengths, not these values. Tune them by ear.

The research reports about 1000 multiplications a sample for one spring in this plain form. Two springs fit the budget; the research's quarter-rate low loop is the way to halve it if needed.

## Description

```cpp
struct TapeEchoDescription {
    std::array<units::Seconds, 3> headDelaysAtFastest;   // 69, 131, 189 ms
    double fastestSpeed, slowestSpeed;                   // m/s
    units::Seconds motorUp, motorDown;                   // 0.5, 0.9 s
    double capstanRadius, pinchRollerRadius;             // m
    double largestFlutter, largestDrift;                 // fractions of speed at Wow and flutter 1
    units::Hertz driftCutoff;                            // 1 Hz
    double lossPerSpeed;                                 // κ, Hz per m/s
    units::Hertz recordLow, recordHigh;                  // 80 Hz, 8 kHz
    units::Hertz bassCorner, trebleCorner;               // 300 Hz, 2 kHz
    float curveGain;                                     // g: 0.63
    float largestLoopGain;                               // β at Intensity 1: 1.5
    float limitKnee, limitCeiling;                       // the soft limit: 0.7, 1.0
    units::Seconds limitRelease;                         // 0.2 s
    std::array<SpringDescription, 2> springs;
};

inline constexpr TapeEchoDescription tapeEcho { /* the tables above */ };
```

`SpringDescription` holds the transition frequency, echo period, decay, chain lengths, coefficients, the high loop's period and level, and the modulation.

### Checks on the description

`isValid (const TapeEchoDescription&)`, enforced by `static_assert`:

- the head delays rise from head 1 to head 3;
- the slowest speed is above 0 and below the fastest;
- the longest delay at the slowest speed, plus 2% for flutter, fits the one-second tape;
- the record band-pass's corners are in order and below 20 kHz;
- the loss cutoff at the fastest speed is below 20 kHz;
- the soft limit's knee is above 0 and below its ceiling, and its release is above 0;
- each spring's echo period is longer than its low chain's group delay at DC at 96 kHz, so the delay left over is positive;
- each spring's decay is above 0, and every allpass coefficient lies in (−1, 1).

## Tail length

The host is told how long the tail lasts after the input stops. A repeat changes by the gain β · G_tone each pass, where G_tone is the larger of the two shelves' gains (at least 1):

- below 1, the tail is the longest chosen head's delay at the target speed times 3 / −log₁₀(gain), plus the springs' 2 s;
- at 1 or above, the loop sustains itself, and the tail is infinite.

## The page

As [ui.md](ui.md) sets out, the algorithm has its own panel:

- **Header**: the sticker says "Tape echo". The line under it: "Three playback heads on a loop of tape: the speed sets every delay, and each repeat goes back through the tape, darker than the last."
- **Ground and colours**: a new ground, lilac `#C9B3FF`, with its own ramp of knob colours.
- **The big knob**: Repeat rate, showing head 1's delay. The Decay knob doesn't show in this algorithm.
- **Groups**: Heads (Heads, Intensity), Tape (Wow and flutter, Tape drive), Tone (Bass, Treble) and Levels (Input, Echo, Spring).
- **The graph**: the echo train for the first 2 s. Each chosen head's repeats are stems at their delays, falling by the loop's gain per pass; the springs are a faint fill fading over 2 s, scaled by Spring.
- **The caption**: "Heads 1+3 · each repeat −4.2 dB" below the threshold; "Past the threshold: the loop sustains itself" at or above it.

## Tests

`dsp`:

| Type | Test |
| --- | --- |
| Tape delay | at a constant speed, flutter off, an impulse comes back from each head at its distance over the speed, within 0.01 sample |
| Tape delay | after a step in speed, a 1 kHz tone's pitch through head 1 is v(t)/v(t − τ) within 0.5%, and back to 1 after one delay time |
| Motor | 86% of a step's change (two time constants) takes 1.0 s up and 1.8 s down, within 10% |
| Wow and flutter | with the capstan and pinch-roller parts on and the drift off, the delay deviation's standard deviation matches the integral formula within 10% |
| Wow and flutter | two instances give different flutter; one instance gives the same twice after reset |
| Tape curve | a full-scale 1 kHz sine at Tape drive 0 dB gives 3% third harmonic within 0.5 points; the small-signal gain is 1 within 0.1 dB at every drive |
| Tape curve | a 5 kHz sine at Tape drive +12 dB: every alias below 20 kHz at least 60 dB below the fundamental |
| Playback loss | the −3 dB point at the slowest and fastest speeds is κ times the speed within 2%, so their ratio is the speed ratio |
| Tone | flat at 0 dB; ±10 dB within 0.5 dB at 20 Hz and 20 kHz at the extremes |
| Loop | with one head and the tone flat, noise bursts die away at Intensity 0.62 and sustain at 0.72 |
| Loop | for every choice of heads, the threshold lies between Intensity 0.55 and 0.75 |
| Loop | above the threshold the output starts from silence and stays bounded for 10 s, its peak under the soft limit's ceiling |
| Soft limit | below the knee it changes nothing; the bent level only rises, never passes the ceiling, and meets the straight line at the knee with the same slope |
| Soft limit | noise bursts up to +26 dBFS never pass the ceiling; after a loud passage a quiet tone passes unchanged once the release has run |
| Soft limit | at Intensity 1, with one head and with all three, the tone flat and at +10 dB, Tape drive −12, 0 and +12 dB and Input +24 dB, from silence and after a loud tone, the echo never passes the ceiling |
| Soft limit | below the knee the echo is sample for sample the same as with the limit out of reach |
| Spring | an impulse's spectrogram has its most delayed energy at the realised transition frequency within 10% |
| Spring | the decay (Schroeder backward integration, −5 to −35 dB) is within 10% of 2 s |
| Heads | changing the choice while a tone plays gives no step larger than the signal's own largest step |
| Tape echo | no NaN, no denormal and no growth across the full parameter range at Intensity up to 0.6; bounded above it |
| Description | `isValid (tapeEcho)` holds, and a description with heads out of order, or a soft limit with its knee at its ceiling, fails |

`render`:

- Switching between the tape echo and each other algorithm while noise plays gives no step larger than either algorithm's own.
- The tail length is the tape echo's when it is active, and infinite at Intensity 1.
- The ten new parameters are saved and restored.

`bindings`: 35 parameters; `algorithm` has five choices, the last "Tape echo"; `tapeHeads` has seven.

Page: switching to Tape echo shows the Heads, Tape, Tone and Levels groups, the Repeat rate knob in place of Decay, and the sticker "Tape echo"; the graph has a stem per chosen head; the caption says when the loop sustains itself.

## Changes to other docs

- [domain-model.md](domain-model.md): the glossary rows above; "Extension check" gains a line for the tape echo, pointing here.
- [Space_Echo_Design_Research.md](Space_Echo_Design_Research.md): a note at the top that the first version is built, pointing here, and which of its "Items to confirm" this build settled by choice rather than by source.
- [Reverb_Design_Research.md](Reverb_Design_Research.md), "How the Space Echo work fits": the spring is built inside the tape echo algorithm.
- [ui.md](ui.md): the fifth algorithm's row in each per-algorithm table.
- AGENTS.md: `Source/dsp/` holds the tape echo and the springs; a link to this document.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- The tape echo algorithm costs under 5% of one core at 48 kHz in a Release build; the measurement is recorded here (see "Measurements").
- In the Standalone app's test player: the tape echo plays; turning Repeat rate bends the pitch of the repeats; Intensity past two thirds sustains and stays bounded; switching to and from it doesn't click.

## Notes from the build

- **Aliases.** The half-band filter's transition band folds the 25 kHz harmonic of a 5 kHz tone at +12 dB to 23 kHz at −38.5 dB. That is above hearing; below 20 kHz the worst alias is −106.7 dB. The alias test covers bins below 20 kHz.
- **Self-oscillation level.** The first build didn't limit the echo: the loop ran into the tape curve, whose ceiling is 1/g = 1.59 per head, and the heads' sum and the tone shelves took it past that. With all three heads at Intensity 1 the peak measured 4.6 (+13 dBFS), and 17 (+25 dBFS) with the tone at +10 dB. The soft limit (see "Soft limit") now holds it under 0 dBFS. With it, the sustained tone's RMS settles between 0.3 and 0.75, steady within 0.5 dB over 100 ms windows for one head; with three heads on the slowest tape it moves by up to 3 dB, as their three loop lengths beat.
- **Denormals in the springs.** An impulse's leading edge through 200 allpasses with a = 0.6 is 0.6²⁰⁰ ≈ 10⁻⁴⁵ of it, below single precision's normal range. Each chain's input carries a constant 10⁻¹⁸, and the chains start from its steady state, so no stage goes subnormal.
- **Seeds.** Each instance seeds its flutter, noise and springs differently, so that two instances don't wobble in step. A render's copy of the processor takes the seed of the instance it copies, so two renders with the same settings are sample-identical.
- **Page names.** The page marks the algorithm's controls `data-algorithms="tape-echo"`: a choice's name in lower case, with hyphens for spaces.

## Measurements

CPU time per second of audio at 48 kHz, in a Release build on an Apple M5 Pro, over 10 s of noise, with all three heads, Intensity 0.5, Spring 0.5 and Wow and flutter 1 (the test "CPU time per second of audio" in `tests/TapeEchoTests.cpp`):

| Algorithm | ms per second of audio | Share of one core |
| --- | --- | --- |
| Tape echo | 35.5 | 3.5% |
| FDN, for comparison | 5.0 | 0.5% |
| Plate, for comparison | 1.2 | 0.1% |

This is a measure, not a pass or fail check: timing varies between runs and machines. Most of the cost is the two springs' 600 allpass stages a sample.
