#include "PluginEditor.h"
#include "editor/AuditionBindings.h"
#include "editor/Resources.h"

namespace
{
    // The Vite dev server (see ui/vite.config.ts). The page may call native
    // functions from this origin as well as from the embedded copy.
    const juce::String devServerUrl { "http://127.0.0.1:5173" };

    // True when something answers on the dev server's port. Waits at most
    // 100 ms, and only in builds with WEBVIEW_DEV_SERVER (Debug, by default).
    [[maybe_unused]] bool devServerIsRunning()
    {
        juce::StreamingSocket socket;
        return socket.connect ("127.0.0.1", 5173, 100);
    }

    juce::WebBrowserComponent::Options makeOptions (PluginProcessor& processor, const webview::Relays& relays)
    {
        auto options = juce::WebBrowserComponent::Options {}
            // WebView2 on Windows; macOS always uses WKWebView.
            .withBackend (juce::WebBrowserComponent::Options::Backend::webview2)
            .withWinWebView2Options (
                juce::WebBrowserComponent::Options::WinWebView2 {}
                    .withUserDataFolder (juce::File::getSpecialLocation (juce::File::tempDirectory))
                    .withBuiltInErrorPageDisabled()
                    .withStatusBarDisabled())
            // Injects window.__JUCE__ before the page's scripts run.
            .withNativeIntegrationEnabled()
            // Ranges, defaults, units and choices for every parameter. The
            // relays carry the live values.
            .withNativeFunction ("getParameterInfo",
                                 [&processor] (const juce::Array<juce::var>&,
                                               juce::WebBrowserComponent::NativeFunctionCompletion complete)
                                 {
                                     complete (webview::describeParameters (processor));
                                 })
            .withResourceProvider ([] (const juce::String& path) { return webview::findResource (path); },
                                   juce::URL { devServerUrl }.getOrigin());

        // getHostInfo and the Standalone app's test player (docs/audition.md).
        options = webview::addAuditionFunctions (std::move (options), processor);

        return relays.addTo (std::move (options));
    }
}

PluginEditor::PluginEditor (PluginProcessor& p)
    : AudioProcessorEditor (&p),
      pluginProcessor (p),
      webView (makeOptions (p, relays))
{
    addAndMakeVisible (webView);

    // With `pnpm dev` running, a Debug build shows the dev server's page, and
    // page edits appear at once. Otherwise, and always in Release, it shows
    // the copy embedded at build time.
   #if WEBVIEW_DEV_SERVER
    if (devServerIsRunning())
        webView.goToURL (devServerUrl);
    else
   #endif
        webView.goToURL (juce::WebBrowserComponent::getResourceProviderRoot());

    const auto height = defaultHeight + (p.getAudition() != nullptr ? auditionHeight : 0);
    setResizable (true, true);
    setResizeLimits (defaultWidth / 2, height / 2, defaultWidth * 3, height * 3);

    const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const auto scale = openingScale (height, screen != nullptr ? screen->userArea.getHeight() : 0);
    setSize (juce::roundToInt (defaultWidth * scale), juce::roundToInt (height * scale));

    startTimerHz (30);
}

PluginEditor::~PluginEditor()
{
    stopTimer();
}

void PluginEditor::timerCallback()
{
    auto& meter = pluginProcessor.getOutputMeter();
    auto* peaks = new juce::DynamicObject();
    peaks->setProperty ("left", meter.take (0));
    peaks->setProperty ("right", meter.take (1));
    juce::Array<juce::var> lfos;
    for (std::size_t i = 0; i < PluginProcessor::lfoCount; ++i)
    {
        const auto view = pluginProcessor.lfoView (i);
        auto* lfo = new juce::DynamicObject();
        lfo->setProperty ("value", view.value);
        lfo->setProperty ("phase", view.phase);
        lfo->setProperty ("from", view.from);
        lfo->setProperty ("to", view.to);
        lfos.add (juce::var (lfo));
    }
    peaks->setProperty ("lfos", lfos);
    peaks->setProperty ("tempo", pluginProcessor.currentTempo());
    peaks->setProperty ("bar", pluginProcessor.currentBar());
    webView.emitEventIfBrowserIsVisible ("meter", juce::var (peaks));

    if (const auto status = webview::auditionStatus (pluginProcessor); ! status.isVoid())
    {
        if (auto json = juce::JSON::toString (status, true); json != lastAuditionStatus)
        {
            lastAuditionStatus = std::move (json);
            webView.emitEventIfBrowserIsVisible ("audition", status);
        }
    }
}

void PluginEditor::paint (juce::Graphics& g)
{
    // Shows for a moment before the page loads; match the page's background.
    g.fillAll (juce::Colour { 0xff16181d });
}

void PluginEditor::resized()
{
    webView.setBounds (getLocalBounds());
}
