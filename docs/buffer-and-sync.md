# Grain buffer and tempo sync

## Goal

Two things that let the plugin follow the music instead of the clock:

1. **A Buffer knob** sets how far back the grains can reach, up to 60 s.
2. **Tempo sync** lets each time control be a note length at the host's tempo.

### In scope

- `grainBuffer`, 1 to 60 s, and a history long enough for it.
- Note lengths for Buffer, Position, Duration, Predelay, Expanse's Delay, Ambient's Bloom, the Tape echo and both LFOs.
- A Tempo box in the Standalone app's test player, as there is no host to give one.

### Out of scope

- **Decay.** It is the time to fall 60 dB, so nobody hears it end on a beat.
- Rate in the reverbs' Motion cards: sixteen lines each move at a speed of their own, so there is no one cycle to line up.
- Position's Spray, which is random on purpose.
- Early reflections, Size and Diffusion.
- Tap tempo, swing, and saving the buffer's sound with a project.

Grain Timing and the taps' Sync already follow the tempo. They keep their menus and their choices.

## Nothing changes until you ask

The plugin is public now, so projects saved with 0.1.0 must open and sound the same.

- No parameter ID, range, default or choice changes. Everything here is new parameters.
- Buffer's default is 6 s, which is how far Position reaches today. Every sync menu starts at Free.
- With those defaults the output is bit-identical to 0.1.0, for the settings that 0.1.0's history could hold. The exception: a long, fast, reversed grain that 0.1.0 had to move closer can now start where Position asked.

## Glossary

New rows for [domain-model.md](domain-model.md):

| Term | Meaning | Unit | Literature also says |
| --- | --- | --- | --- |
| Buffer | How far back Position reaches at the end of its travel | s | buffer size, window |
| History | The recording the grains read from. It is always as long as the longest Buffer needs | s | buffer |
| Sync | A time given as a note length at the host's tempo | — | tempo sync, division |
| Snap | Position rounded to a multiple of a note length | — | quantise, grid |

## How it fits together

```mermaid
flowchart LR
  host["Host<br/>tempo, bar, position"] --> transport["Transport"]
  menus["Sync menus<br/>nine of them"] --> times["Synced time<br/>note length, made to fit"]
  transport --> times
  times --> grains["Grains<br/>Buffer, Position, Duration"]
  times --> reverbs["Predelay, Bloom,<br/>Expanse's Delay, Tape echo"]
  times --> lfos["LFO 1 and LFO 2"]
  transport -->|position| lfos
```

The reverbs and the grains never see a note length. The processor turns it into seconds before they get their settings, as it does for the taps today.

## Buffer

Today the page can say "12 seconds", but a grain can only start 6 s back, or 8 s with Spray. The rest is room for long reversed grains. Buffer sets the part you can use.

- **Range** 1 to 60 s, default 6 s. The middle of the knob is 10 s.
- **Position becomes a place in the buffer.** Its knob goes from now to the oldest sound in the buffer, and its value reads the real time: at a Buffer of 30 s, a knob that read 3 s reads 15 s. Its parameter keeps its range, and the processor scales it by Buffer / 6 s.
- Spray and Duration stay in their own units.
- **Changing Buffer loses nothing and doesn't click.** The history always records 60 s. A larger Buffer reaches sound that is already there, and live grains keep the place they started from.
- Frozen, Buffer still works, so you can hold a minute of playing and scan through it with Position or an LFO.
- Buffer belongs to the Cloud engine. The taps go by their Time and Taps, and eight taps of 1.5 s now all fit.

### Cost

The history grows from 12 to 66 s: 60 s, 2 s of Spray and 4 s for a 2 s grain read backwards. The delay line rounds up to a power of two.

| Sample rate | Today | New |
| --- | --- | --- |
| 48 kHz | 8 MB | 34 MB |
| 96 kHz | 17 MB | 67 MB |
| 192 kHz | 34 MB | 134 MB |

- That is for each instance, taken when playback is prepared, and never on the audio thread.
- Bypass clears the history on the audio thread today. Clearing 34 MB there could drop out, so instead the history remembers how much it has recorded since it was cleared, and reads silence beyond that. Clearing then takes no time at any length.

## Sync

### The menu

Every sync menu has the same list: Free, then 1/32, 1/16T, 1/16, 1/16D, 1/8T, 1/8, 1/8D, 1/4T, 1/4, 1/4D, 1/2T, 1/2, 1/2D, 1 bar, 2, 4, 8, 16 and 32 bars. T is a triplet, D is dotted. The host's list has 32 places, so more can be added without moving any.

A bar is the host's time signature, or 4/4 if it gives none.

### A note that doesn't fit

Every control has a shortest and a longest time. A note outside them is halved or doubled until it fits, so it stays on the beat. The page shows the note that is really used.

### What each one does

| Control | Fits | Synced |
| --- | --- | --- |
| Buffer | 1 to 60 s | the buffer is that long, so Position sweeps a whole number of bars |
| Position | up to Buffer | **snaps**: the knob still chooses the place, and it lands on the nearest multiple of the note |
| Duration | 5 ms to 2 s | each grain lasts the note |
| Predelay | up to 500 ms | in every algorithm that has it |
| Expanse's Delay | 50 ms to 2 s | the longest line; the others keep their ratios to it |
| Ambient's Bloom | up to 4 s | the swell reaches its top on the beat after the note |
| Tape echo | 69 to 485 ms, by head | sets the tape speed, below |
| LFO 1, LFO 2 | 0.5 to 100 s | the length of a cycle, below |

With Timing at 1/8, Position snapped to 1/4 and Spray at 0, the grains repeat what was played exactly on the beat.

### Tape echo

The heads are fixed to the machine, and their delays aren't simple multiples of each other (69, 131 and 189 ms at full speed). Only one can land on a note, so it is the **last head that plays**, which you hear as the end of the pattern.

- The motor glides to the new speed, as it does when you turn Repeat rate, so a tempo change bends the pitch.
- Choosing other heads can change the speed too, since another head is then the last.
- The speed's range is wider than two to one, so a halved or doubled note always fits.

### LFOs

- Synced, a cycle lasts the note. While the host plays, the LFO follows the song's position, so it is at the same place in bar 9 every time, in a loop and in a render.
- Random draws each cycle's value from the cycle's number, so it also repeats with the song.
- When the host starts, stops or jumps, the LFO fades out over 20 ms, moves, and fades in, as it does for a new Target.
- While the host is stopped, it runs on at the last tempo.

### Tempo

- The tempo is read once a block. Without a host it is 120, or the test player's Tempo.
- Expanse's Delay and the taps crossfade to a new time. During a tempo ramp they therefore move in small steps, each a crossfade, rather than bending the pitch.
- Position and Duration are taken when a grain starts, so a tempo change never cuts a live grain.

## Parameters

| Parameter | ID | Range | Default |
| --- | --- | --- | --- |
| Grain buffer | `grainBuffer` | 1 to 60 s, skewed, centre 10 | 6 s |
| Grain buffer sync | `grainBufferSync` | the list above | Free |
| Grain position snap | `grainPositionSync` | the list | Free |
| Grain duration sync | `grainDurationSync` | the list | Free |
| Predelay sync | `predelaySync` | the list | Free |
| Expanse delay sync | `expanseDelaySync` | the list | Free |
| Ambient bloom sync | `ambientBloomSync` | the list | Free |
| Tape echo sync | `tapeSync` | the list | Free |
| LFO 1 and 2 sync | `lfo1Sync`, `lfo2Sync` | the list | Free |

That makes 82 + 10 = 92 parameters. The new ones carry version hint 2, so that Audio Unit hosts keep the order of the old ones.

## The page

- **Buffer** is a small knob in the grains' heading, beside Freeze, with its value. It shows for the Cloud engine only.
- **A synced control needs no extra space.** The value under a knob that can sync has a small note mark. Click the value for the menu. The value then reads "1/8D", or "1/8 → 1/16" when the note was halved to fit.
- A knob whose time comes from a note is grey, as Density and the taps' Time are now. Position isn't grey, since it still chooses the place. New rows go in the "Greyed controls" table of [ui.md](ui.md).
- The menu works from the keyboard, and its name is the control's: "Predelay sync".
- The graphs use the synced times.
- **Standalone**: a Tempo box in the test player, 40 to 240, starting at 100, which is the tempo of its drums and plucks. It isn't a parameter.

## Tests

| What | Check |
| --- | --- |
| 0.1.0 | with the new parameters at their defaults, renders of all nine algorithms, both engines and both LFOs are bit-identical to ones made with 0.1.0; a project saved by 0.1.0 opens with Buffer at 6 s and every sync at Free |
| Buffer | at 60 s and Position at its end, an impulse comes back 60 s later; shortening and lengthening it makes no step above the signal's own; no grain reads outside the history at any Buffer, Duration, Spray, pitch and direction |
| Clearing | after a clear, no old sound is heard, frozen or not; a clear takes as long at 192 kHz as at 48 |
| Note lengths | each length in seconds at 60, 120 and 174 BPM, in 4/4, 3/4 and 7/8; every note fits every control at 20 to 999 BPM and is a power of two from the one chosen |
| Snap | Position lands on the nearest multiple, and never past Buffer |
| Reverbs | an impulse's echo comes back on the note, within a sample, for Predelay, Expanse and each choice of tape heads |
| LFOs | the same bar gives the same value after a jump, in a loop, and in blocks of 1, 64 and 480 |
| Page | each menu, the greyed knobs, the note shown when it was made to fit, Buffer hidden in Taps |

CPU is measured with 128 grains spread over the whole 60 s, since reads that far apart miss the processor's cache.

## Stages

1. **Buffer**: the longer history, clearing without a wait, the knob. It can be merged alone.
2. **Note lengths and the grains**: the shared list, the menu on the page, Buffer, Position and Duration.
3. **The reverbs**: Predelay, Expanse's Delay, Bloom and the Tape echo.
4. **LFOs**, following the song.
5. **Tempo box, docs, CPU, clips.** Then you listen before anything is merged.

## Docs to update

[grains.md](grains.md), [lfos.md](lfos.md), [tape-echo.md](tape-echo.md), [expanse.md](expanse.md), [ambient.md](ambient.md), [audition.md](audition.md), [ui.md](ui.md), [domain-model.md](domain-model.md) and `AGENTS.md`; and the website's sentence about 12 seconds, when a release has this.
