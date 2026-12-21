#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

class PluginProcessor;

//==============================================================================
// The page's way to the Standalone app's test player (docs/audition.md,
// "Page ↔ plugin"): native functions and the `audition` event's payload.
// Kept apart from the WebView, so the tests can call them directly.
//==============================================================================
namespace webview
{
    // The audition's native functions, by the names the page calls.
    inline const juce::StringArray auditionFunctions {
        "auditionSources", "auditionSelect", "auditionOpenFile", "auditionPlay", "auditionStop",
        "auditionSet", "auditionRender", "auditionReveal",
    };

    // `{ standalone }`: whether the page should show the audition panel.
    juce::var hostInfo (PluginProcessor&);

    // Runs one of auditionFunctions. Answers `{ ok, error? }`; for
    // auditionSources, the status (as auditionStatus) and the panel's
    // settings. Outside the Standalone app, answers `{ ok: false, error }`.
    juce::var callAudition (PluginProcessor&, const juce::String& name, const juce::Array<juce::var>& args);

    // The `audition` event's payload; void outside the Standalone app.
    juce::var auditionStatus (PluginProcessor&);

    // Adds getHostInfo and the audition's functions to the WebView's options.
    juce::WebBrowserComponent::Options addAuditionFunctions (juce::WebBrowserComponent::Options, PluginProcessor&);
}
