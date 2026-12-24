# JUCE WebView starter

A template for a JUCE 8 audio plugin whose editor is a web page. It builds a
VST3, an AU and a Standalone app, embeds the page in the plugin, and binds
every parameter to the page without any code per parameter.

The example plugin is a small stereo effect, and it can also be built as an
instrument or a MIDI effect (see [Plugin kinds](#plugin-kinds)). It has one
parameter of each type:

| Parameter | Type | Page control |
|---|---|---|
| `gain` | float, −60 to +12 dB (−60 is silence) | a knob |
| `bypass` | bool | a button |
| `channels` | choice: Stereo, Mono, Swap | a menu |

The editor also sends the output level to the page, which draws it as a meter.

If you work with a coding agent, point it at `AGENTS.md`. It lists the
commands, the rules and what counts as done, and links to detail in
`docs/agents/`, including a first-run checklist for setting up a new plugin.
`CLAUDE.md` imports it for Claude Code.

## Requirements

- CMake 3.22 or later, and Ninja
- A C++20 compiler: Xcode on macOS, Visual Studio 2022 on Windows
- Node.js and pnpm
- On Windows: Microsoft's WebView2 NuGet package. JUCE's build stops with
  the install command if the package is missing.

The first configure downloads JUCE 8.0.6 into `.cpm/`. Later builds reuse it.

## Quick start

To build the plugin and run its tests, run these commands:

```sh
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build
```

The build also builds the page: you don't need to run `pnpm` yourself. The
build installs the plugins into your user plug-in folders. To skip that, add
`-DCOPY_PLUGINS=OFF` to the first command.

## Make your own plugin from the template

1. On the template's GitHub page, click **Use this template > Create a new
   repository**, then clone your new repository. GitHub copies the files
   without this repo's history.

   Without GitHub, copy the files into a new git repo and commit them.
2. Run the rename script with your plugin's name and codes:

   ```sh
   scripts/rename.py "Tape Wobble" --company "Acme Audio" \
       --bundle-id com.acmeaudio.tapewobble --manufacturer Acme --code Tpw1 \
       --kind effect
   ```

   The script rewrites the identity block at the top of `CMakeLists.txt`
   (including the plugin kind), the page's title and heading, and the page
   package's name. It refuses to run
   on a git tree with uncommitted changes, so `git diff` shows exactly what it
   changed.
3. Delete `build/` and build again, because the CMake target's name changed.
4. Replace this README with your plugin's own.

The manufacturer code is four characters: an upper-case letter, then
lower-case letters or digits. The plugin code is four letters or digits with
exactly one upper-case letter. Both must stay the same once you release the
plugin, or hosts treat it as a different plugin.

## Plugin kinds

`PLUGIN_KIND` in the identity block of `CMakeLists.txt` sets what the plugin
is. JUCE's flags and the plugin's audio inputs and outputs follow from it,
and the processor adapts at compile time, so changing the kind needs no code
changes.

| Kind | Audio | MIDI | The example |
|---|---|---|---|
| `effect` | stereo in and out | none | gain, with stereo, mono or swapped channels |
| `instrument` | stereo out | in | an 8-voice sine synth, then the same gain and channels |
| `midi-effect` | none | in and out | scales note velocities by the gain |

Set it with `scripts/rename.py --kind`, or edit the line and delete `build/`.

## Add a parameter

1. In `Source/Parameters.h`, add the parameter's ID.
2. In `Source/Parameters.cpp`, add the parameter to `createLayout()`.
3. In `Source/PluginProcessor.cpp`, read the parameter in `processBlock`.
4. In `ui/index.html`, add a control with `data-param` set to the ID:

   ```html
   <div class="knob" role="slider" data-param="mix"></div>
   <output data-param-value="mix"></output>
   ```

The editor makes a relay for each parameter from its type: a slider relay for
a float or an int, a toggle relay for a bool, and a combo-box relay for a
choice. `ui/src/params.ts` binds each `data-param` element by its kind:

| Element | Binding |
|---|---|
| `<div role="slider">` | A knob. Drag up and down; hold Shift for finer steps. Double-click resets it to the default. Arrow keys, Home and End also work. |
| `<input type="range">` | A plain slider. |
| `<button>` | A toggle, shown with `aria-pressed`. |
| `<select>` | A choice. The binding fills in the options. |

An element with `data-param-value` shows the parameter's value as text. To
change how a value reads, pass a formatter for its ID to `bindParameters`, as
`ui/src/main.ts` does for `gain`.

The tests check that every parameter has a relay of the right kind, so a new
parameter needs no new test for its binding.

Parameter IDs are what hosts automate and what saved sessions store. Don't
change or remove an ID after you release the plugin: add a new one instead.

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
| `ctest --test-dir build` | `render`: the processing for the kind being built (for an effect: gain, bypass, mono, swap and the meter), and saving and restoring state. `bindings`: every parameter has the right relay and attachment, and `getParameterInfo` describes it. `resources`: every file in `ui/dist` is served unchanged with its MIME type, and nothing else is. |
| `pnpm test`, in `ui/` | The page against a stand-in JUCE backend: initial values, what each control sends, the meter, and the notice without a plugin. |
| `pnpm typecheck` and `pnpm lint`, in `ui/` | The page's types, and ESLint with typescript-eslint's strict rules. |
| `scripts/test-rename.sh` | For each kind, renames a copy of the template, builds it and runs its tests. |
| `python3 scripts/check-docs.py` | Every file, script and C++ name the agent docs mention exists. |

`docs/agents/testing.md` describes each test.

The GitHub Actions workflow in `.github/workflows/ci.yml` runs the build and
all the tests on macOS and Windows, and runs `scripts/test-rename.sh` and the
docs check on macOS.

## Licence

The template's own code is under the MIT licence (see `LICENSE`).

The page bundles two fonts, Archivo and Space Mono, under the SIL Open
Font License 1.1 (see `ui/fonts-OFL.txt`).

The grain envelope, the taps, the spectral algorithm and the resonator follow Mutable
Instruments' Beads, Clouds and Rings, whose code is under the MIT licence. The
comments in `Source/dsp/` say which file each comes from. Its notice:

> Copyright 2014, 2015 and 2017 Emilie Gillet.
>
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
> THE SOFTWARE.

JUCE isn't under the MIT licence. A plugin built with JUCE must follow either the AGPLv3 or a
commercial JUCE licence. Read [JUCE's licence page](https://juce.com/legal/juce-8-licence/)
before you release a plugin. The files in `ui/src/juce/` are part of JUCE
and keep JUCE's licence.
