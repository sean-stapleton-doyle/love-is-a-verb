# Architecture

How the page gets into the plugin, how it talks to the processor, and the
things that break if you change them without knowing why.

## Build and embedding

1. The `ui` target in `CMakeLists.txt` runs `pnpm install --frozen-lockfile`
   and `pnpm build` in `ui/` whenever a page source changes. Vite writes the
   page to `ui/dist`.
2. `juce_add_binary_data (WebAssets ...)` turns every file in `ui/dist` into a
   byte array in a static library.
3. `webview::findResource` in `Source/editor/Resources.cpp` serves those
   files to the WebView. The editor passes it to
   `WebBrowserComponent::Options::withResourceProvider`, and loads
   `WebBrowserComponent::getResourceProviderRoot()`.

Things that depend on this:

- **`ui/dist` must be flat, with stable names.** `ui/vite.config.ts` sets
  `assetsDir: ''` and unhashed output names. Embedded files are known only by
  their base names, and `findResource` matches names exactly, so a file in a
  subfolder isn't served.
- **The file list is read when CMake configures.** If `ui/dist` is empty at
  configure time, CMake builds the page first. A file the page adds later,
  such as a font, is picked up on the next build, when `CONFIGURE_DEPENDS`
  notices the change. A changed file is embedded in the same build, because
  the `ui` command declares the dist files as `BYPRODUCTS`.
- **The `resources` test compares every embedded file with `ui/dist`**, so a
  stale embedded copy fails the tests.
- **A new file type needs a MIME type** in `webview::mimeTypeFor`. Without
  one, it is served as `application/octet-stream`, which a WebView may refuse
  for scripts and styles.

## The bridge

```mermaid
flowchart LR
  page["ui/src/main.ts"] --> params["ui/src/params.ts"]
  params --> bridge["ui/src/juce (JUCE's JS bridge)"]
  bridge <-->|native integration| editor["Source/PluginEditor.cpp"]
  editor --> relays["Source/editor/WebBindings.cpp"]
  relays <-->|attachments| processor["Source/PluginProcessor.cpp"]
```

- `withNativeIntegrationEnabled()` injects `window.__JUCE__` before the page's
  scripts run. JUCE's bridge in `ui/src/juce/index.js` builds on it.
- **Relays** (`juce::WebSliderRelay`, `juce::WebToggleButtonRelay`,
  `juce::WebComboBoxRelay`) each carry one parameter's value between the page
  and C++. `webview::Relays` makes one per parameter, named by its ID, and
  adds them to the browser's options.
- **Attachments** (`juce::WebSliderParameterAttachment` and the others) connect
  each relay to its parameter, including host gestures. `webview::Attachments`
  makes one per relay.
- **`getParameterInfo`**, a native function, gives the page each parameter's
  range, default, unit and choices (`webview::describeParameters`). The
  relays carry only the values.
- **Events from the plugin** go through `emitEventIfBrowserIsVisible`. The
  meter is sent this way, from a 30 Hz timer in the editor.

## The editor's member order

`Source/PluginEditor.h` declares, in this order:

1. `webview::Relays relays`
2. `juce::WebBrowserComponent webView`
3. `webview::Attachments attachments`

Relays must exist before the browser, because the browser's options include
them. The WebView can deliver one last event while it is being destroyed,
and C++ destroys members in reverse order. So the attachments go first, the
browser next, and the relays last. Reordering these members can crash the
host when the editor closes. Keep new members that the page can reach
outside this group, or reason through the same order for them.

## The dev server

In Debug builds (`WEBVIEW_DEV_SERVER`, set by the `DEV_SERVER` CMake option),
the editor connects to `127.0.0.1:5173`, waiting at most 100 ms. If
`pnpm dev` answers, the editor loads the page from the dev server, and page
edits show without a rebuild. Otherwise it loads the embedded page.

- The port is fixed in `ui/vite.config.ts` with `strictPort`, so a clash
  fails instead of moving to another port the plugin wouldn't find. To
  change the port, change it there and in `devServerUrl` and
  `devServerIsRunning` in `Source/PluginEditor.cpp`.
- The dev server's origin is passed to `withResourceProvider`, which lets a
  page from the dev server call native functions.
- C++ changes still need a rebuild. Only the page reloads live.

## Plugin kinds

`PLUGIN_KIND` in the identity block sets `IS_SYNTH`, `NEEDS_MIDI_INPUT`,
`NEEDS_MIDI_OUTPUT` and `IS_MIDI_EFFECT` for `juce_add_plugin`. JUCE turns
those into the `JucePlugin_IsSynth`, `JucePlugin_WantsMidiInput`,
`JucePlugin_ProducesMidiOutput` and `JucePlugin_IsMidiEffect` macros. The
processor reads them through `plugin::isInstrument`, `plugin::isMidiEffect`
and `plugin::isEffect` in `Source/PluginProcessor.h`, and uses `if constexpr`
to pick the buses and the processing.

The test app doesn't link the plugin target, so `CMakeLists.txt` passes the
same macros to `PluginTests` by hand. Keep the two lists in step if you add a
kind.

## Tests and the plugin target

`PluginTests` compiles the plugin's sources itself (`PLUGIN_SOURCES`) and
links the same JUCE modules. Linking the plugin target instead would pass on
plugin-only settings, such as `JUCE_STANDALONE_APPLICATION`, that clash with a
console app's. So add new source files to `PLUGIN_SOURCES`, and JUCE settings
the code needs (`JUCE_...` definitions) to `PLUGIN_DEFINITIONS`, which both
targets use. A setting only the plugin has can break the test build on one
platform alone: without `JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING`, Windows
has no `withResourceProvider`.

## Windows

JUCE links WebView2 statically on Windows (`NEEDS_WEBVIEW2` and
`JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING`). That needs Microsoft's
`Microsoft.Web.WebView2` NuGet package. JUCE's `FindWebView2.cmake` looks in
the user's NuGet folder, or in `JUCE_WEBVIEW2_PACKAGE_LOCATION`. CI downloads
the package with `nuget install` and sets that variable (see
`.github/workflows/ci.yml`). The editor keeps WebView2's user data in the temp
folder.

## Files copied from JUCE

`ui/src/juce/index.js` and `ui/src/juce/check_native_interop.js` are copied
unchanged from JUCE 8.0.6's `modules/juce_gui_extra/native/javascript`.
`ui/src/juce/index.d.ts` types the parts the page uses. When you update JUCE
(`GIT_TAG` in `CMakeLists.txt`), copy the new files from the same folder in
`.cpm/`, check the types still match, and run the page tests. ESLint skips
`ui/src/juce/`, and Vite drops the warning about the `eval` in
`check_native_interop.js` (see `ui/vite.config.ts`).
