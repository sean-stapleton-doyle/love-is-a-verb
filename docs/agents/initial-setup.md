# Initial setup

Follow this when the repo is a fresh copy of the template: `CMakeLists.txt`
still has `set(PLUGIN_COMPANY           "Example Company")`. It turns the
template into the user's plugin. Set up the identity before you build any
feature, because some of these values can never change once the plugin ships.

## 1. Ask the user

Ask everything in one message. Offer a suggested value for each item, and wait
for the user to confirm or change it. Don't assume the codes: once the plugin
ships, hosts identify it by them, so a guess that ships can't be fixed.

| Value | What it is | How to suggest one |
|---|---|---|
| Product name | The name hosts and users see, such as "Tape Wobble". | Ask; there's no default. |
| Company | The developer name hosts show as the plugin's maker. | `git config user.name`, or the user's company. |
| Bundle ID | Reverse-DNS, unique to this plugin, such as `com.acmeaudio.tapewobble`. | The user's domain reversed, plus the product name in lower case with no spaces. Without a domain, use `com.` plus the company in lower case. |
| Manufacturer code | Four characters: an upper-case letter, then lower-case letters or digits, such as `Acme`. The same for every plugin the user makes. | Ask whether the user already has one from earlier plugins: if so, reuse it. Otherwise suggest one from the company name. |
| Plugin code | Four letters or digits with exactly one upper-case letter, such as `Tpw1`. Unique among the user's plugins. | One from the product name. |
| Kind | `effect`, `instrument` or `midi-effect`. | See the next table. |

| Kind | Choose it when the plugin | Audio | MIDI |
|---|---|---|---|
| `effect` | changes audio, like an EQ, a delay or a compressor | stereo in and out | none |
| `instrument` | makes sound from notes, like a synth or a sampler | stereo out | in |
| `midi-effect` | changes MIDI, like an arpeggiator or a chord generator | none | in and out |

`scripts/rename.py` refuses codes and bundle IDs that break these rules, so
a mistake shows up before anything is built.

An effect that also needs MIDI input (a vocoder played from a keyboard, for
example) isn't one of the three kinds. For that, use `effect`, then in the
`effect` branch of the kind block in `CMakeLists.txt` set `KIND_MIDI_IN` to
`TRUE`. Tell the user you made that change.

## 2. Rename

1. Make sure the git tree is clean: commit or stash first. The script refuses
   to run on uncommitted changes, so `git diff` shows exactly what it changed.
2. Run the script with the user's values:

   ```sh
   scripts/rename.py "Tape Wobble" --company "Acme Audio" \
       --bundle-id com.acmeaudio.tapewobble --manufacturer Acme --code Tpw1 \
       --kind effect
   ```

   It rewrites the identity block in `CMakeLists.txt`, the page's title and
   heading in `ui/index.html`, and the package name in `ui/package.json`.
3. Delete `build/`, because the CMake target's name changed.
4. Build and test, as in `AGENTS.md`:

   ```sh
   cmake -S . -B build -G Ninja
   cmake --build build
   ctest --test-dir build --output-on-failure
   ```

5. In `ui/`, run `pnpm test`.

## 3. Check the plugin

- The Standalone app is in
  `build/<target>_artefacts/Debug/Standalone/`. Ask the user to open it and
  try the controls: the agent can't hear the output.
- On macOS, the build installs the AU and VST3 into
  `~/Library/Audio/Plug-Ins/`. Validate the AU with `auval`, using the type
  for the kind and the two codes:

  ```sh
  auval -v aufx Tpw1 Acme    # effect
  auval -v aumu Tpw1 Acme    # instrument
  auval -v aumi Tpw1 Acme    # midi-effect
  ```

  Right after a build, macOS may not have registered the AU yet, and `auval`
  says "didn't find the component". Wait a few seconds and run it again. If
  it still can't find it, `auval -a` lists what macOS has registered.
- Builds of the template before the rename installed "WebView Starter".
  Tell the user, so they can delete it from the plug-in folders if they
  want.

## 4. Make it the user's plugin

- Rewrite `README.md` for the plugin. The template's README describes the
  template.
- Replace the example processing in `Source/PluginProcessor.cpp`, and for an
  instrument the voices in `Source/SineSynth.cpp`.
- Replace the example parameters in `Source/Parameters.cpp` and the controls
  in `ui/index.html`: see `docs/agents/parameters-and-page.md`.
- Update the tests that use the example's parameters: `tests/RenderTests.cpp`,
  `tests/InstrumentTests.cpp`, `tests/MidiEffectTests.cpp`,
  `tests/BindingTests.cpp`, and `ui/test/backend.ts` with
  `ui/test/params.test.ts`. See `docs/agents/testing.md`.
- Commit when the checks in "Done means" in `AGENTS.md` pass.

## Where each value lives

| Value | Where |
|---|---|
| Product name, company, bundle ID, codes, kind, version | The identity block at the top of `CMakeLists.txt` |
| Formats (VST3, AU, Standalone) | `FORMATS` in `juce_add_plugin`, in `CMakeLists.txt` |
| Page title and heading | `ui/index.html` |
| Window size | `defaultWidth` and `defaultHeight` in `Source/PluginEditor.h` |

## Before a release

JUCE is licensed under the AGPLv3 or a commercial JUCE licence. Before the
user releases the plugin, remind them to check which one applies. Love Is A
Verb uses the AGPLv3 (see `LICENSE`), so its source must stay public.
