# Parameters and the page

The page never holds the plugin's state. Parameters live in the processor's
`juce::AudioProcessorValueTreeState`. The page shows them and changes them
through JUCE's relays, so host automation, undo and saved sessions work as
they do with a native editor.

## Add a parameter

1. In `Source/Parameters.h`, add its ID:

   ```cpp
   inline constexpr auto mix = "mix";
   ```

2. In `Source/Parameters.cpp`, add it to `createLayout()` with
   `juce::ParameterID { mix, version }`. Give a parameter added after a
   release a higher version number than `params::version`, because AU hosts
   use the number.
3. In `Source/PluginProcessor.h`, add a `std::atomic<float>&` member for it,
   and in the constructor bind it with
   `*state.getRawParameterValue (params::mix)`, like `gainDb`.
4. In `Source/PluginProcessor.cpp`, read it with `.load()` in
   `processBlock`. To avoid clicks on a continuous value, smooth it, as the
   processor does with `gain`.
5. In `ui/index.html`, add a control with `data-param="mix"` (see the next
   section).
6. Update the tests:
   - `tests/BindingTests.cpp` expects the number of parameters
     (`expectEquals (total, 3)`) and checks the example's three. Change the
     count, and add checks for the new parameter's range and default.
   - Add render tests for what the parameter does.
   - In `ui/test/backend.ts`, add the parameter to `parameters`, and its
     first value to the relay answers, so the page tests can bind it.

The editor makes a relay for every parameter when it opens
(`webview::Relays` in `Source/editor/WebBindings.cpp`), so the bridge needs
no code for a new parameter.

### Choose the parameter type

| C++ type | Relay | Page control |
|---|---|---|
| `juce::AudioParameterFloat`, `juce::AudioParameterInt` | slider | a knob (`role="slider"`) or `<input type="range">` |
| `juce::AudioParameterBool` | toggle | a `<button>` |
| `juce::AudioParameterChoice` | combo box | a `<select>` |

## Bind a control

`bindParameters()` in `ui/src/params.ts` binds every element with
`data-param` when the page starts (`ui/src/main.ts` calls it). It reads each
parameter's details from the `getParameterInfo` native function, and binds
by the element:

```html
<div class="knob" role="slider" data-param="mix"></div>
<input type="range" data-param="mix">
<button data-param="bypass">Bypass</button>
<select data-param="channels"></select>
<output data-param-value="mix"></output>
```

- A knob: drag up to raise it and down to lower it; hold Shift for finer
  steps. Double-click resets it to the default, and the arrow keys, Home and
  End also work. Each interaction is one gesture, so a host records one
  automation change.
- A knob or range input gets a `--value` custom property from 0 to 1. The
  CSS in `ui/src/style.css` turns the knob's pointer with it, so style it
  there.
- A button gets `aria-pressed`. Style the "on" state with
  `[aria-pressed='true']`.
- The binding fills a `<select>`'s options from the parameter's choices.
- An element with `data-param-value` shows the value as text: the value and
  its unit, with as many decimals as the parameter's step.
- A parameter can have more than one control. The page has a Damping knob
  in each algorithm's panel, for example: each control moves the parameter, and
  every control and output follows it.

Where a new control goes on the panel, in which algorithm's group and in which
colour, is in [docs/ui.md](../ui.md).

To format a value differently, pass a formatter for its ID:

```ts
await bindParameters(document, {
  format: {
    gain: (value, info) => (value <= info.min ? '-inf dB' : defaultFormat(value, info)),
  },
})
```

`bindParameters` warns in the console when a `data-param` names no
parameter, and when a choice parameter is bound to anything but a `<select>`.

## Send data from the plugin to the page

For data that isn't a parameter, such as a meter, a spectrum or a playhead
position, send an event. The meter shows the pattern:

1. The audio thread writes the value somewhere lock-free.
   `plugin::PeakMeter` in `Source/PeakMeter.h` keeps peaks in atomics.
2. A `juce::Timer` in the editor reads it on the message thread and sends it:
   `webView.emitEventIfBrowserIsVisible ("meter", value)` in
   `PluginEditor::timerCallback`. Build the value as a `juce::var`; a
   `juce::DynamicObject` arrives in the page as an object.
3. The page listens:
   `window.__JUCE__.backend.addEventListener('meter', (payload) => ...)`, as
   in `ui/src/meter.ts`.

Never call the WebView from the audio thread.

## Call the plugin from the page

For a request that returns an answer, such as loading a file or listing
presets, use a native function:

1. In `makeOptions` in `Source/PluginEditor.cpp`, register it:

   ```cpp
   .withNativeFunction ("listPresets",
                        [&processor] (const juce::Array<juce::var>& args,
                                      juce::WebBrowserComponent::NativeFunctionCompletion complete)
                        {
                            complete (/* a juce::var */);
                        })
   ```

2. In the page, call it:

   ```ts
   import { getNativeFunction } from './juce/index.js'
   const presets = await getNativeFunction('listPresets')()
   ```

The function runs on the message thread. Arguments come from the page, so
check them: a missing argument arrives as an empty `juce::var`. Add a native
function's name to `__juce__functions` in `ui/test/backend.ts`, and answer it
in `respond`, for the page tests to use it.

## Keep saved sessions working

- Don't rename or remove a released parameter's ID: sessions and automation
  that use it would break. Add a new ID, and leave the old one in place, or
  hide it from the page.
- Only append to a choice parameter's list. Sessions store the index, so
  inserting or reordering choices changes what old sessions select.
- Changing a range changes what stored values mean, because hosts store
  values from 0 to 1. Treat that like a new parameter.

## The window

The editor opens at `defaultWidth` × `defaultHeight` (`Source/PluginEditor.h`)
and resizes from half to three times that size. The panel is laid out at
that fixed size, and `ui/src/panel.ts` zooms it to fit the window, so lay
out new controls in pixels at the design size. In the Standalone app the
window is `auditionHeight` taller, for the test player. See "The window" in
[docs/ui.md](../ui.md).
