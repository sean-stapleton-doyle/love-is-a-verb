# Love Is A Verb

A free reverb plugin for macOS, as a VST3, an AU and a Standalone app. It has
nine algorithms, a granular engine that can sit before, after or beside the
reverb, and two very slow LFOs.

| Family | Algorithms |
|---|---|
| Rooms | Plate, Moorer, FDN, Gerzon |
| Echoes | Tape echo, Expanse |
| Textures | Ambient, Spectral, Resonator |

You can hear it on [its page](https://dsp.seanstapletondoyle.ie/plugins/love-is-a-verb/).

It is a beta: a later version may change how a saved project sounds.

The processing is plain C++20 in `Source/dsp/` and `Source/algorithms/`, and
[docs/domain-model.md](docs/domain-model.md) explains how it fits together.
Each algorithm has its own document in `docs/`. The interface is a web page,
in `ui/`, that the plugin embeds.

## Requirements

- CMake 3.22 or later, and Ninja
- A C++20 compiler: Xcode on macOS, Visual Studio 2022 on Windows
- Node.js and pnpm
- On Windows: Microsoft's WebView2 NuGet package. JUCE's build stops with
  the install command if the package is missing.

The first configure downloads JUCE 8.0.6 into `.cpm/`. Later builds reuse it.

## Build it

To build the plugin and run its tests, run these commands:

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
```

The build also builds the page: you don't need to run `pnpm` yourself. The
build installs the plugins into your user plug-in folders. To skip that, add
`-DCOPY_PLUGINS=OFF` to the first command.

## Package it for macOS

To build for Intel and Apple silicon and zip the formats, together and one by
one, run this command:

```sh
scripts/package-mac.sh
```

The zips go in `build-universal/`. The plugin is signed ad hoc, without an Apple
Developer ID, so macOS blocks it until the user allows it.
`scripts/install-mac.txt`, which goes in each zip, tells them how.

## How the page reaches the plugin

```mermaid
flowchart LR
  page["Page<br/>ui/src/main.ts"] --> params["ui/src/params.ts"]
  params -->|relay states, getParameterInfo| bridge["JUCE JS bridge<br/>ui/src/juce"]
  bridge <-->|native integration| editor["Editor<br/>Source/PluginEditor.cpp"]
  editor --> relays["Relays + attachments<br/>Source/editor/WebBindings.cpp"]
  relays <--> processor["Processor<br/>Source/PluginProcessor.cpp"]
  dist["ui/dist"] -->|juce_add_binary_data| resources["Source/editor/Resources.cpp"]
  resources -->|serves the page| editor
  dev["pnpm dev<br/>Debug only"] -.-> editor
```

- **Serving the page.** Vite builds the page into `ui/dist` with flat,
  unhashed file names. CMake embeds every file there with
  `juce_add_binary_data`. `webview::findResource` serves them to the WebView
  by exact file name, so the plugin needs no web server.
- **Parameter values.** JUCE's web relays (`juce::WebSliderRelay`,
  `juce::WebToggleButtonRelay`, `juce::WebComboBoxRelay`) carry each value
  both ways. Attachments connect each relay to its parameter.
- **Parameter details.** The `getParameterInfo` native function gives the page
  what the relays don't: each parameter's range, default, unit and choices.
- **Events from the plugin.** The editor sends the meter with
  `emitEventIfBrowserIsVisible`, and the page listens with
  `window.__JUCE__.backend.addEventListener`.

The editor declares its members in a fixed order: relays, then the browser,
then the attachments. The WebView can deliver a last event while it's being
destroyed, so the relays must outlive it and the attachments must go first.
The comment in `Source/PluginEditor.h` explains this, and the order mustn't
change.

`ui/src/juce/` holds JUCE's JavaScript bridge, copied unchanged from JUCE
8.0.6's `modules/juce_gui_extra/native/javascript`, with type definitions in
`index.d.ts`. If you update JUCE, copy the new files in.

## Edit the page with hot reload

In Debug builds, the editor shows the Vite dev server's page if one is
running, so page edits appear without rebuilding the plugin.

1. In `ui/`, run `pnpm dev`.
2. Open a Debug build of the plugin, or its Standalone app.

If nothing answers on `127.0.0.1:5173` within 100 ms, the editor shows the
embedded page instead. Release builds always show the embedded page. To turn
hot reload off in Debug builds, configure with `-DDEV_SERVER=OFF`.

When you open the page in an ordinary browser, it says that the controls
aren't connected, because there is no plugin behind it.

## Checks

| Command | What it checks |
|---|---|
| `ctest --test-dir build` | `render`: the plugin's processing, and saving and restoring state. `dsp`: each reverb, echo and stage on its own. `audition`: the Standalone app's test player. `bindings`: every parameter has the right relay and attachment, and `getParameterInfo` describes it. `resources`: every file in `ui/dist` is served unchanged with its MIME type, and nothing else is. |
| `pnpm test`, in `ui/` | The page against a stand-in JUCE backend: initial values, what each control sends, the meter, and the notice without a plugin. |
| `pnpm typecheck` and `pnpm lint`, in `ui/` | The page's types, and ESLint with typescript-eslint's strict rules. |
| `scripts/test-rename.sh` | Renames a copy of the plugin, builds it and runs its tests. |
| `python3 scripts/check-docs.py` | Every file, script and C++ name the agent docs mention exists. |

`docs/agents/testing.md` describes each test.

The GitHub Actions workflow in `.github/workflows/ci.yml` runs the build and
all the tests on macOS and Windows, and runs `scripts/test-rename.sh` and the
docs check on macOS.

## Licence

Love Is A Verb is under the GNU Affero General Public License, version 3: see
`LICENSE`. `NOTICES.md` lists the work by others that it includes.
