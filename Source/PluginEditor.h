#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "editor/WebBindings.h"

//==============================================================================
// The editor: a WebView showing the page from ui/, with every parameter bound
// to it.
//
// The members' order matters. C++ destroys members in the reverse order of
// their declaration, and the WebView can deliver one last event while it is
// torn down. So the relays must outlive the browser, and the attachments must
// go before it: relays, then the browser, then the attachments.
//==============================================================================
class PluginEditor : public juce::AudioProcessorEditor,
                     private juce::Timer
{
public:
    explicit PluginEditor (PluginProcessor&);
    ~PluginEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int defaultWidth = 480;
    static constexpr int defaultHeight = 320;

private:
    // Sends the output peaks to the page's meter, about 30 times a second.
    void timerCallback() override;

    PluginProcessor& pluginProcessor;

    // 1. Relays: built first, destroyed last. One per parameter.
    webview::Relays relays { pluginProcessor };

    // 2. The browser: destroyed between the two.
    juce::WebBrowserComponent webView;

    // 3. Attachments: built last, destroyed first.
    webview::Attachments attachments { relays };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
