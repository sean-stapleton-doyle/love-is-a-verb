#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include <optional>

//==============================================================================
// Serves the page that CMake embedded from ui/dist (see CMakeLists.txt) to the
// WebView, so the plugin needs no web server.
//==============================================================================
namespace webview
{
    // The file for a path the WebView asks for: "/" gives index.html, and
    // "/index.js" gives index.js. A query or fragment is ignored. The name must
    // match a file in ui/dist exactly; Vite writes them all at the top level
    // (see ui/vite.config.ts), so a path with a folder in it finds nothing.
    std::optional<juce::WebBrowserComponent::Resource> findResource (const juce::String& path);

    // The MIME type for a file name, by its extension. Unknown extensions get
    // application/octet-stream.
    juce::String mimeTypeFor (const juce::String& fileName);
}
