# Testing

There are three kinds of check: C++ tests run by `ctest`, page tests run by
Vitest, and scripts that check the template as a whole. A change is done when
the checks in "Done means" in `AGENTS.md` pass.

## C++ tests

The tests are `juce::UnitTest` classes compiled into one console app,
`PluginTests`. `ctest` runs it once per category, and each category is one
ctest test:

| Category | Files | What it checks |
|---|---|---|
| `render` | `tests/RenderTests.cpp`, `tests/InstrumentTests.cpp`, `tests/MidiEffectTests.cpp` | The processing, for the kind being built (see below), plus checks for every kind: the host's bypass is the `bypass` parameter, and the state saves and restores every parameter. |
| `bindings` | `tests/BindingTests.cpp` | Every parameter has a relay of the right kind and an attachment, IDs are unique, and `getParameterInfo` describes each parameter. |
| `resources` | `tests/ResourceTests.cpp` | Every file in `ui/dist` is embedded and served unchanged with its MIME type. `/` serves `index.html`, and only exact names match. |

The render tests depend on `PLUGIN_KIND`. Each file registers only the
tests for the kind being built, using JUCE's `JucePlugin_IsSynth` and
`JucePlugin_IsMidiEffect` macros:

- **effect** (`tests/RenderTests.cpp`): 0 dB is unchanged, −6 dB halves the
  level, the lowest gain is silence, mono and swap work, bypass passes audio
  through, and the meter reports the peak.
- **instrument** (`tests/InstrumentTests.cpp`): a note sounds at its pitch
  and stops after its release, −6 dB halves the level, bypass silences it,
  and the meter reports the peak.
- **midi-effect** (`tests/MidiEffectTests.cpp`): there are no audio buses,
  gain scales note-on velocities (never to 0, never above 127), note-offs
  and controllers pass unchanged, and bypass passes MIDI through.

`tests/Harness.h` runs the processor offline. Use `Harness::set` to set a
parameter in its own units, `Harness::render` to feed an effect constant
audio, and `Harness::process` to send MIDI to an instrument or MIDI effect.

### Run them

```sh
cmake --build build
ctest --test-dir build --output-on-failure    # every category
ctest --test-dir build -R '^bindings$'        # one category
```

To see each check by name, run the test app directly with a category:
`build/PluginTests_artefacts/Debug/PluginTests render`. The folder has no
`Debug` part when the build type is unset.

The test app exits non-zero when a check fails, or when a category has no
tests, so a misspelt category can't pass by running nothing.

### Add tests

- To add checks to an existing category, add a `beginTest` block to the
  file's class.
- To add a category:
  1. Write a `juce::UnitTest` class with the new category name, and a
     `static` instance of it.
  2. Add the file to `target_sources (PluginTests ...)` in `CMakeLists.txt`.
  3. Add the category to the `foreach (category ...)` list beside it, so
     `ctest` runs it.
- The test app compiles the plugin's sources itself (`PLUGIN_SOURCES` in
  `CMakeLists.txt`), so a new source file goes in `PLUGIN_SOURCES`, not in
  `target_sources` for the plugin.
- Tests that hold for only one kind go inside `#if JucePlugin_IsSynth`,
  `#if JucePlugin_IsMidiEffect` or `#if ! JucePlugin_IsSynth && ! JucePlugin_IsMidiEffect`,
  like the existing files.

## Page tests

`ui/test/` holds Vitest tests that run in happy-dom (a browser DOM for Node).
`ui/test/backend.ts` is a stand-in for the plugin side of JUCE's bridge. It
answers `getParameterInfo` and each relay's first request, and records every
event the page sends.

| File | What it checks |
|---|---|
| `ui/test/params.test.ts` | The example page with the stand-in backend: initial values show, clicks, menu changes and knob gestures send the right events, and values from the plugin update the page. |
| `ui/test/meter.test.ts` | The meter's dB scale. |
| `ui/test/no-backend.test.ts` | Without the plugin, the page shows that its controls aren't connected. |

```sh
cd ui && pnpm test
```

- Import `./backend` before anything from `ui/src/`: JUCE's bridge reads
  `window.__JUCE__` when it loads.
- Load the page with `loadPage()` from `ui/test/page.ts`, then import
  `../src/main` and await its `ready` promise, which resolves once every
  control is bound, then `await settle()` so the stand-in's last answers
  arrive. Don't rely on `settle()` alone: binding takes longer as the page
  grows.
- Vitest runs each test file in a fresh module graph. A file that must
  start without a backend (like `ui/test/no-backend.test.ts`) doesn't
  import `./backend`.
- When you add a parameter, add it to `parameters` and to the first-value
  answers in `ui/test/backend.ts`.

`pnpm typecheck` and `pnpm lint` cover the page's code, including the tests.

## Whole-template checks

| Command | What it checks |
|---|---|
| `scripts/test-rename.sh` | Copies the working tree, then for each kind renames the copy, builds it, runs its tests and checks the VST3 bundle ID and the AU type. Pass a kind (`scripts/test-rename.sh instrument`) to check only that one. |
| `python3 scripts/check-docs.py` | Every path, script and `ui/package.json` script named in `AGENTS.md` and `docs/agents/` exists. |

Run `scripts/test-rename.sh` after changing `scripts/rename.py`, the
identity block, the kind block or anything kind-specific. It builds JUCE once
per kind, so it takes a few minutes.

## CI

`.github/workflows/ci.yml` runs on each push to `main` and on each pull
request:

- **Build and test** on macOS and Windows: the page's typecheck, lint and
  tests, then a Release build, `ctest`, and the docs check.
- **Rename, then build** on macOS: `scripts/test-rename.sh`.
