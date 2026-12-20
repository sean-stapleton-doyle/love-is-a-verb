# JUCE WebView starter: spec

## Goal

A template repo for a new JUCE 8 plugin whose editor is a web page. Copy it, run one rename
script, and you have a plugin that builds as VST3, AU and Standalone, shows its page, and has
every parameter bound to the page. It is the setup Coast grew, without Coast's synth.

## What's in it

1. **Build.**
   - CMake ≥ 3.22, Ninja, C++20, JUCE 8.0.6 through CPM (cached in `.cpm/`).
   - The plugin's identity (name, company, bundle ID, manufacturer and plugin codes) sits in
     one block at the top of `CMakeLists.txt`.
   - `cmake --build` builds the page as well: a `ui` target runs `pnpm install` and
     `pnpm build`, and the plugin depends on it. If `ui/dist` is empty when you configure,
     CMake builds the page first, so the asset list isn't empty.
   - The built page (`ui/dist`) is embedded with `juce_add_binary_data`, so no web server
     is needed at runtime.
   - `COPY_PLUGIN_AFTER_BUILD` installs the plugin into the user plug-in folders.
2. **Example plugin.** A stereo utility effect with one parameter of each kind, so each
   relay type has a working example:
   - `gain`: a float, −60 to +12 dB, default 0 dB (a slider relay)
   - `bypass`: a bool, default off (a toggle relay)
   - `channels`: a choice of Stereo, Mono or Swap, default Stereo (a combo-box relay)
   - An output meter that the editor sends to the page as an event about 30 times a
     second, showing the native → page direction.
3. **Bridge (C++)**, taken from Coast and made generic:
   - `Relays` / `Attachments`: one relay per parameter, made from the processor's
     parameter list, so adding a parameter needs no bridge code.
   - `describeParameters`: a native function, `getParameterInfo`, that gives the page each
     parameter's range, default, unit and choices.
   - A resource provider that serves `ui/dist` from memory. It matches file names exactly:
     Coast matches the end of the name, so `index.js` could match `chunk-index.js`.
   - A comment on the member order the editor needs (relays, browser, attachments) and why.
4. **Page (TypeScript + Vite).**
   - `ui/src/juce/` holds JUCE's JavaScript bridge, copied from JUCE 8.0.6, with a
     `.d.ts` that types the parts the page uses.
   - `ui/src/params.ts` binds HTML controls to parameters by ID, using `getParameterInfo`
     and the relay states.
   - `ui/src/main.ts` holds the example page: a gain knob, a bypass button, a channels
     menu and a meter. It is plain DOM and CSS, with no framework.
   - Vite writes flat, un-hashed file names, so the C++ side can find files by name.
   - The checks are `pnpm typecheck` (`tsc --noEmit`) and `pnpm lint` (ESLint with
     typescript-eslint).
5. **Hot reload in Debug.**
   - When the editor opens, a Debug build tries to connect to `127.0.0.1:5173`, waiting at
     most 100 ms.
   - If `pnpm dev` is running there, the editor loads the dev server, so page edits show at
     once. Otherwise it loads the embedded page.
   - Release builds always load the embedded page.
6. **Tests (ctest).** A `PluginTests` console app with these checks:
   - Rendering: gain changes the level by the expected dB, bypass passes audio through
     unchanged, and Mono and Swap do what they say.
   - Bindings: every parameter has a relay of the right kind, and `describeParameters`
     reports the right range, default and choices.
   - Resources: every file in `ui/dist` is served with the right MIME type, and an unknown
     path returns nothing.
7. **Rename script.**
   - `scripts/rename.py NewName --company "..." --bundle-id com.x.y --manufacturer Abcd
     --code Abc1` rewrites the identity block, the class names and the namespace.
   - It uses only the Python standard library, and it refuses to run on a dirty git tree.
8. **CI.**
   - A GitHub Actions workflow builds and runs the tests on macOS and Windows on each push
     and pull request.
   - It caches CPM and pnpm.
   - A second job runs the rename script, then builds, so the template can't drift away
     from its own script.
9. **Docs.** The README covers:
   - Quick start, and how to make a new plugin from the template
   - How to add a parameter: the C++ layout plus one HTML control
   - How the bridge works, with the diagram
   - Hot reload
   - The licence notes

## What's out

- Presets: Coast's preset manager stays in Coast.
- A component library or framework (React and similar). Knob drawing is left to each plugin.
- Linux builds, code signing, notarisation and installers.
- A shared library that several plugins link to. Each plugin copies the template.

## Decisions to confirm

- **Repo:** `juce-webview-starter`, local at first.
  Creating a GitHub repo, and marking it as a template there, comes after you ask for it.
- **Licence:** MIT for the template's own code. The README notes that JUCE itself is under
  AGPLv3 or a commercial licence, and that your plugin must follow one of them.
- **Placeholder identity:** "Example Company", `com.example.webviewstarter`, codes `Exmp`
  and `Wvs1`.

## Done when

- A clean clone builds with `cmake -S . -B build -G Ninja && cmake --build build` and no
  manual `pnpm` step.
- `ctest --test-dir build` passes.
- `pnpm typecheck` and `pnpm lint` pass.
- `auval` validates the AU.
- In the Standalone app, the page's three controls move the parameters and the meter moves.
  With `pnpm dev` running, a Debug build shows page edits without a rebuild.
- After `scripts/rename.py`, the renamed plugin builds and passes the tests.
- `actionlint` passes on the workflow. Windows is checked only by CI: it can't be run on
  this Mac, so it stays unverified until the repo is on GitHub.
