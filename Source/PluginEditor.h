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

    static constexpr int defaultWidth = 1040;
    static constexpr int defaultHeight = 852;

    // The page's design size (docs/ui.md, "The window"); the Standalone app's
    // window is taller by the test player card.
    static constexpr int auditionHeight = 140;

    // The scale the editor opens at: the largest, up to 1, whose height fits
    // 85% of the screen's usable height (0: unknown). The page zooms to fit.
    static constexpr double openingScale (int height, int usableHeight)
    {
        const auto fits = 0.85 * usableHeight / height;
        return usableHeight <= 0 || fits > 1.0 ? 1.0 : fits < 0.5 ? 0.5 : fits;
    }

private:
    // Sends the output peaks to the page's meter, about 30 times a second,
    // and, in the Standalone app, the audition's status when it changes.
    void timerCallback() override;

    PluginProcessor& pluginProcessor;

    // The audition status last sent, as JSON, so an unchanged one isn't resent.
    juce::String lastAuditionStatus;

    // 1. Relays: built first, destroyed last. One per parameter.
    webview::Relays relays { pluginProcessor };

    // 2. The browser: destroyed between the two.
    juce::WebBrowserComponent webView;

    // 3. Attachments: built last, destroyed first.
    webview::Attachments attachments { relays };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginEditor)
};
