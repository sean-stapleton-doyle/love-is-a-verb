# Agent guide

Love Is A Verb is a JUCE 8 reverb effect (VST3, AU, Standalone), made from a
template whose editor is a web page: TypeScript and Vite in `ui/`, embedded in
the plugin and bound to its parameters through JUCE's WebView relays. The
reverb's code follows the domain model in `docs/domain-model.md`: plain C++ in
`Source/dsp/` and `Source/algorithms/`, with `PluginProcessor` as the adapter.

## Is this a fresh copy?

If `CMakeLists.txt` still says `set(PLUGIN_COMPANY           "Example Company")`,
nobody has set up the plugin yet. Before you build features, follow
`docs/agents/initial-setup.md`: ask the user for the plugin's names, codes and
kind, then run `scripts/rename.py`.

## Commands

Run these from the repo root unless a line says otherwise.

```sh
cmake -S . -B build -G Ninja                 # configure (builds the page too)
cmake --build build                          # build the plugin, page and tests
ctest --test-dir build --output-on-failure   # C++ tests: render, bindings, resources
ctest --test-dir build -R '^render$'         # one test group
cd ui && pnpm test                           # page tests (Vitest)
cd ui && pnpm typecheck                      # page types
cd ui && pnpm lint                           # page lint
cd ui && pnpm dev                            # dev server; a Debug build shows it
scripts/rename.py --help                     # set the plugin's identity and kind
scripts/test-rename.sh                       # rename a copy, build it and test it
python3 scripts/check-docs.py                # check these docs name real files
```

Use pnpm, not npm or yarn: `ui/pnpm-lock.yaml` is the lockfile.

## Where things are

| Path | What it holds |
|---|---|
| `CMakeLists.txt` | The identity block (name, codes, kind), the page build, the plugin and the tests |
| `Source/Parameters.cpp` | Every parameter, with its ID, range and default |
| `Source/PluginProcessor.cpp` | The audio and MIDI processing |
| `Source/dsp/` | The domain types: units, delay lines, stages, loops, the plate, lowpass combs, the Moorer reverb, the FDN, Gerzon's network, the tape echo and its springs, the granulator, its history, grains and taps, the host's transport and the note lengths, the FFT, the spectral algorithm, the resonator, the ambient reverb with its bloom and pitch shifter, Expanse, the movement of their delay lines, the LFOs, the algorithm crossfade |
| `Source/algorithms/` | Algorithm descriptions: data only, checked at compile time |
| `Source/audition/` | The Standalone app's test player: signals, player, file loading, renders |
| `Source/PluginEditor.cpp` | The WebView, its native functions and the meter events |
| `Source/editor/` | The bridge: relays, parameter info, the resource provider, the test player's functions |
| `ui/src/` | The page: `main.ts`, `params.ts` (bindings), `algorithms.ts` (each algorithm's controls), `styles.ts` (Expanse's styles), `panel.ts` (scale to fit, the two bands and the engines), `plot.ts` (the graph and caption), `sync.ts` (the note-length menus), `tape.ts` (the tape heads' delays), `lfos.ts` (the LFOs' strip and the rings on the knobs), `idle.ts` (greys what does nothing), `meter.ts`, `audition.ts` (test player), `style.css` |
| `ui/fonts-OFL.txt` | The licences of the bundled fonts, Archivo and Space Mono |
| `ui/src/juce/` | JUCE's JavaScript bridge, copied from JUCE, with types |
| `tests/` | The C++ tests |
| `ui/test/` | The page tests and the stand-in JUCE backend |
| `scripts/` | Rename, the rename check and the docs check |

## Rules

- Never change or remove a parameter ID, the manufacturer code or the plugin
  code once the plugin is released: hosts and saved sessions depend on them.
  Add a new ID instead.
- Set the plugin kind with `PLUGIN_KIND` (or `scripts/rename.py --kind`), not
  by editing the flags in `juce_add_plugin`.
- Don't edit `ui/src/juce/`. It is JUCE's code; replace it only when you
  update JUCE.
- Keep the member order in `Source/PluginEditor.h`: relays, then the browser,
  then the attachments. `docs/agents/architecture.md` explains why.
- Keep `ui/dist` flat, with unhashed names, as `ui/vite.config.ts` sets it.
  Don't commit `ui/dist`, `ui/node_modules`, `build/` or `.cpm/`.
- In `processBlock`, don't allocate, lock or wait. Read parameters through the
  atomics the processor already holds.
- Add tests with each change: render tests for processing, page tests for
  the page.

## Done means

- `cmake --build build` passes with no new warnings in `Source/` or `tests/`.
- `ctest --test-dir build --output-on-failure` passes.
- In `ui/`: `pnpm test`, `pnpm typecheck` and `pnpm lint` pass.
- If you changed `scripts/rename.py`, the identity block or the plugin kind:
  `scripts/test-rename.sh` passes.
- If you changed these docs: `python3 scripts/check-docs.py` passes.

## More detail

- `docs/agents/initial-setup.md`: setting up a new plugin from the template
- `docs/agents/testing.md`: the tests, and how to add them
- `docs/agents/parameters-and-page.md`: adding parameters, controls, events and native functions
- `docs/agents/architecture.md`: how the page reaches the plugin, and the pitfalls
- `docs/ui.md`: the page's panel: its look, each algorithm's groups, the graph and the window
- `docs/audition.md`: the Standalone app's test player, and its real-time rules
- `docs/moorer.md`: the Moorer reverb, the Algorithm parameter and switching between algorithms
- `docs/fdn.md`: the FDN reverb, its Jot absorption filters and the half-decay Damping
- `docs/gerzon.md`: Gerzon's two-stage network, its stereo input and its measured decay table
- `docs/tape-echo.md`: the tape echo algorithm: its transport, tape curve, loop and springs
- `docs/grains.md`: the granulator: On, Order (Pre, Post, Parallel), feedback, reverse and freeze
- `docs/grain-wash.md`: the grains' stereo history, feedback Tone, Diffusion and Freeze send
- `docs/clouds-rings-beads.md`: the spectral and resonator algorithms, and the grains' Shape, Width, Timing and Taps
- `docs/ambient.md`: the ambient algorithm: its bloom, drifting tank, shimmer and Hold
- `docs/expanse.md`: the Expanse algorithm, what was measured of its styles, the turning matrix, and playing over a hold in the ambient algorithm
- `docs/algorithms-and-styles.md`: the Algorithm menu, its families and spare places, and Expanse's styles
- `docs/buffer-and-sync.md`: Buffer, the note lengths and how they are made to fit, and what each synced control does
- `docs/lfos.md`: the two LFOs and their targets, and Rate and Depth in Ambient and Expanse
