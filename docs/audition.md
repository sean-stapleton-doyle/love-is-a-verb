# Audition: test audio in the Standalone app

## Goal

Let you hear the reverb without a DAW. The Standalone app gets a test player: pick a source, press Play, and it loops through the reverb while you turn the knobs. A Render button saves the source, processed with the current settings, as a WAV file.

The VST3 and AU stay exactly as they are: no panel, no new parameters, and the same output sample for sample.

### In scope

- Built-in test signals, and audio files you open.
- Live playback through the reverb, with repeat.
- An offline render to a WAV file, with the settings saved beside it.
- A panel on the page, shown only in the Standalone app.

### Out of scope

- A transport, a timeline, or scrubbing within a file.
- Recording the device input.
- Anything in the VST3 or AU.
- Comparing two settings (A/B). Two renders do that for now.

## Glossary

| Term | Meaning |
|---|---|
| **Source** | The audio the player plays: a built-in signal or a file. Always stereo, held in memory at the device's sample rate. |
| **Signal** | A built-in source, made by code rather than read from a file. |
| **Audition** | Playing a source through the reverb live, in place of the device input. |
| **Render** | Processing a source once, offline, plus the reverb's tail, and writing the result to a WAV file. |
| **Gap** | The silence between the end of a source and its next repeat, so you hear the tail. |

## Signals

Each is made at the device's sample rate, peaks at −6 dBFS, and starts and ends at zero. The noise uses a fixed seed, so a signal is the same every time.

| Signal | What it is | Length | What it shows |
|---|---|---|---|
| Click | one sample at −6 dBFS | 1 sample | the impulse response: density, colour, ringing |
| Noise burst | white noise under a 2 ms attack and 30 ms exponential decay | 50 ms | the tail's colour and smoothness, like a clap |
| Drums | kick, snare and hi-hat, one bar at 100 BPM, synthesised | 2.4 s | how the reverb sits behind rhythm |
| Pluck | Karplus–Strong plucked string, a four-note arpeggio | 2.4 s | pitched material: metallic ringing and modulation |
| Electric piano | a held C major ninth chord on a tine piano, each note a sine bent by itself, let go over the last 0.6 s | 4 s | sustained harmony: the ambient algorithm's swell, shimmer and Hold |

## Files

- **Open file…** shows the system's open dialog. It reads WAV, AIFF and FLAC, and on macOS also MP3 and AAC (JUCE's basic formats).
- A mono file plays on both channels. A file with more than two channels plays its first two.
- The file is resampled to the device's rate when it loads, so the audio thread never resamples.
- Files longer than 60 s are cut at 60 s, and the panel says so.
- If a file can't be read, the panel says why, and the current source stays.
- Loading runs on a background thread; the page shows "Loading…" meanwhile.

## Playback

- **Play** starts the source from the beginning. **Stop** fades the source out over 5 ms; the reverb's tail keeps ringing.
- While a source plays, it replaces the device input. When stopped, the device input passes through as before. (JUCE's Standalone mutes the input by default, to avoid feedback.)
- **Repeat** (on by default) plays the source again after the gap. With Repeat off, the player stops at the end of the source.
- **Gap**: 0 to 10 s, default 2 s.
- **Level**: −24 to +6 dB, default 0 dB, applied to the source.
- **Tempo**: 40 to 240 BPM, default 100, the tempo of the drums and the pluck. Note lengths go by it, as there is no host ([buffer-and-sync.md](buffer-and-sync.md)). There is no song position, so grains, taps and LFOs run freely at that tempo. A render uses the same tempo.
- Picking another source while playing switches to it at once, from its beginning.
- Bypass still works: with the plugin bypassed you hear the source dry.

## Render

- **Render** processes the selected source once, then silence for the reverb's tail (`getTailLengthSeconds`, at most 60 s) plus 0.5 s.
- It runs on a background thread, in a second processor made from a copy of the current state. The live sound doesn't glitch, and you can keep turning knobs; the render uses the settings at the moment you pressed Render.
- The rate is the device's, or 48 kHz if no device has run yet. The file is a stereo 24-bit WAV.
- It is saved to `~/Music/Love Is A Verb/Renders/<source>-<date>-<time>.wav`. Beside it, a `.json` file of the same name lists every parameter's ID and value, so a render can be traced to its settings.
- The panel shows progress, then the file's name and a **Show in Finder** button.
- A render is deterministic: the same source and settings give the same samples. The granulator's random generator starts from its fixed seed in the new processor, so grains, Reverse and Feedback render the same each time.

## Design

### Where the code lives

| Part | Where | Thread | JUCE? |
|---|---|---|---|
| `Signals` | `Source/audition/Signals.h`, `liv::audition` | any | no |
| `Player` | `Source/audition/Player.h`, `liv::audition` | audio (play); message (hand over sources) | no |
| `Audition` | `Source/audition/Audition.h/.cpp`, `plugin` | message, plus a loader and a render thread | yes |
| Processor | `Source/PluginProcessor.cpp` | audio | yes |
| Editor | `Source/PluginEditor.cpp` | message | yes |
| Panel | `ui/src/audition.ts`, `ui/index.html` | page | – |

`liv::audition` follows the domain model's layer rules ([domain-model.md](domain-model.md), "Layers"): no JUCE, standard library only.

### Only in the Standalone app

The plugin's code is compiled once and shared by every format, so the check is at run time: `wrapperType == wrapperType_Standalone`, which JUCE sets before the processor is built.

- In the Standalone app, the processor owns an `Audition` and a `Player`. In the VST3 and AU, it owns no `Audition`, and the player is never handed a source, so `processBlock` takes the same path as today.
- The editor adds the audition's native functions in every format, but they answer "not available" outside the Standalone app. `getHostInfo` tells the page which format it is in, and the page shows the panel only in the Standalone app.
- The Standalone window grows by the panel's height.

### Real-time rules

The audio thread never allocates, locks, waits or frees ([domain-model.md](domain-model.md), "Real-time rules"):

- Sources are made and freed on the message thread (or the loader thread, then handed to the message thread).
- The player gets a source through one atomic pointer. Before using it, the audio thread publishes the pointer it is about to use, then checks that the source hasn't changed meanwhile (a hazard pointer). The message thread frees a replaced source only once the audio thread has published another one.
- Play, Stop, Repeat, Gap, Level and the source's sample rate are atomics, read once per block.
- The player publishes its state (playing or not, position) through atomics, which the editor reads about 30 times a second, as it reads the meter.
- If the source's rate differs from the device's (the rate changed and the source hasn't been rebuilt yet), the player plays silence. The audition rebuilds its sources at the new rate on the loader thread.

### Page ↔ plugin

Native functions, all asynchronous, all answering `{ ok, error? }` unless noted:

| Function | Does |
|---|---|
| `getHostInfo` | answers `{ standalone }` |
| `auditionSources` | answers the signals' names and the loaded file's name, if any |
| `auditionSelect(name)` | picks a signal, or the loaded file |
| `auditionOpenFile()` | shows the open dialog and loads the file |
| `auditionPlay()`, `auditionStop()` | start and stop |
| `auditionSet({ repeat, gap, level, tempo })` | any subset |
| `auditionRender()` | starts a render |
| `auditionReveal()` | shows the last render in Finder |

Event `audition`, about 30 times a second while something changes: `{ source, playing, position, length, loading, rendering, progress, lastRender, error }`.

The panel's settings (source, file, repeat, gap, level, tempo) are saved in the app's settings, not in the plugin's state: they aren't part of a preset.

## Tests

C++, a new ctest category `audition`:

- **Signals**: each one at 44.1 and 96 kHz has the stated length in seconds, peaks at −6 dBFS, starts and ends at zero, has no NaN, and is the same on every call.
- **Player**: plays the source, then the gap's silence, then repeats; with Repeat off, stops at the end; Stop reaches silence within 5 ms; Level scales the output; a source at the wrong rate plays silence; a replaced source is freed only after the audio thread has moved off it.
- **Processor**:
  - Built as a plugin (not Standalone): the audition is absent, and the render tests' output is unchanged.
  - Built as Standalone: a playing click with Mix at 0 comes out as the click; with the source stopped, the device input passes through.
- **Files**: a mono 22.05 kHz WAV loads at 48 kHz as two channels of the right length, and a sine in it keeps its frequency; a 70 s file is cut to 60 s; an unreadable file gives an error and keeps the current source.
- **Render**: the WAV exists, is stereo 24-bit at the right rate, and is as long as the source plus the tail plus 0.5 s; two renders with the same settings are sample-identical; the render equals the source run through a fresh processor directly; the `.json` file lists all the parameter IDs.

Page (Vitest):

- The panel is hidden when `getHostInfo` says not Standalone, and shown when it does.
- Play, Stop, the source list, Open file, Repeat, Gap, Level, Tempo and Render each call their native function.
- An `audition` event updates the Play button, the source's name, the progress and the last render's name.

## Done means

- The checks in AGENTS.md, "Done means", pass, with the new tests.
- In the Standalone app, you can play each signal and a file of your own through the reverb, hear knob changes live, and render a WAV that sounds the same as the live sound.
- AGENTS.md's table names `Source/audition/`.

## Decisions to check

1. **Renders go to a fixed folder** (`~/Music/Love Is A Verb/Renders/`) with a generated name, rather than a save dialog each time. Quicker when you render often while tuning.
2. **A source replaces the device input** rather than being mixed with it.
3. **The panel's settings live in the app's settings**, not the plugin's state.
