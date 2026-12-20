# Agent docs, plugin kinds and page tests: spec

## Goal

An agent that opens this template can set it up for a new plugin, extend it
and check its work without asking how. Plugin kinds and page tests are added as
well, so the steps the docs describe are scripted and tested rather than left
for an agent to do by hand.

## What's in it

1. **Plugin kind, set in one place.**
   - `set(PLUGIN_KIND "effect")` sits in the identity block of `CMakeLists.txt`,
     and CMake works out JUCE's flags from it. The kinds are `effect`,
     `instrument` and `midi-effect`:

     | Kind | IS_SYNTH | NEEDS_MIDI_INPUT | NEEDS_MIDI_OUTPUT | IS_MIDI_EFFECT | Buses |
     |---|---|---|---|---|---|
     | effect | no | no | no | no | stereo in, stereo out |
     | instrument | yes | yes | no | no | stereo out |
     | midi-effect | no | yes | yes | yes | none |

   - The processor adapts at compile time through JUCE's `JucePlugin_IsSynth`
     and `JucePlugin_IsMidiEffect` macros, so changing the kind needs no C++
     edits:
     - An **effect** works as it does now.
     - An **instrument** plays a simple 8-voice sine synth (`juce::Synthesiser`
       with an attack/release envelope), then applies gain, channels and the
       meter.
     - A **MIDI effect** passes MIDI through and scales note velocities by the
       gain. Bypass passes MIDI through unchanged, and channels has no effect.
   - The render tests check the kind that is built. A note makes sound in an
     instrument and stops after its release. A MIDI effect scales velocities,
     and its bypass leaves them unchanged.
2. **`rename.py --kind`.**
   - It sets `PLUGIN_KIND`, with `effect` as the default.
   - `scripts/test-rename.sh` builds and tests each of the three kinds in turn.
3. **Page tests.**
   - `pnpm test` runs Vitest with happy-dom and a stand-in JUCE backend in
     `ui/test/`. It covers the checks run by hand so far: the initial values,
     clicks and menu changes sending values, a knob gesture with Home, a
     double-click resetting to the default, the meter scale, and the "not
     connected" notice when there is no backend.
   - CI runs it alongside the typecheck and lint.
4. **Agent docs.**
   - `AGENTS.md`: about a page, always loaded. It covers what the repo is,
     the commands (build, test, page checks, dev server, rename), the rules,
     what "done" means, and a map of the detail files.
   - `CLAUDE.md`: imports `AGENTS.md` (`@AGENTS.md`), so Claude Code reads the
     same file.
   - `docs/agents/initial-setup.md`: the first-run checklist.
     - What to ask the user: product name, company, bundle ID, manufacturer
       and plugin codes, and plugin kind.
     - The rules for each, and that the codes and parameter IDs must not change
       after release.
     - Which defaults to suggest: `git config user.name` for the company, and a
       bundle ID made from it. Suggest these, never assume them.
     - What to do next: run `rename.py`, delete `build/`, build, test, rewrite
       the README, and replace the example processing and page.
   - `docs/agents/testing.md`: each test group and its checks, running one
     group, adding a category, page tests, `test-rename.sh`, and what CI runs.
   - `docs/agents/parameters-and-page.md`: adding a parameter, the binding
     kinds, formatters, plugin→page events, native functions, and keeping IDs
     stable.
   - `docs/agents/architecture.md`: the build and embedding flow, the bridge,
     the editor's member order, flat `dist`, the dev server, WebView2 on
     Windows, and the files copied from JUCE.
   - The docs point at files and functions rather than copying code.
5. **A docs check.**
   - `scripts/check-docs.py` checks that every path, `scripts/...` command and
     `pnpm <script>` named in `AGENTS.md` and `docs/agents/` exists.
   - It runs in CI.
6. **README.** The README gains the plugin kinds, `pnpm test` and a pointer to
   `AGENTS.md`.

## What's out

- Presets, code signing, installers and Linux builds, as before.
- A richer example instrument than a sine synth.
- Agent-specific files for other tools (`.cursor/`, `.github/copilot-*`).
  `AGENTS.md` is the shared file.

## Done when

- The default (effect) build passes `ctest` and `pnpm test`.
- `scripts/test-rename.sh` passes for all three kinds.
- `auval` passes for the instrument and the MIDI effect, each built in a copy
  with its own codes.
- `scripts/check-docs.py` passes, and fails when a doc names a missing file.
- `actionlint` passes.
- CI is only checked locally: GitHub refuses to start Actions jobs on this
  account until its billing is fixed.
