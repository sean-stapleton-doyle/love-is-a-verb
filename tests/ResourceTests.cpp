// The resource provider: every file Vite wrote to ui/dist must be served,
// byte for byte, with its MIME type, and nothing else may be.

#include "../Source/editor/Resources.h"
#include "BinaryData.h"

class ResourceTests : public juce::UnitTest
{
public:
    ResourceTests() : UnitTest ("Resources", "resources") {}

    void runTest() override
    {
        const juce::File dist { UI_DIST_DIR };
        const auto files = dist.findChildFiles (juce::File::findFiles, false);

        beginTest ("every file in ui/dist is embedded and served as it is on disk");
        {
            expect (files.size() >= 3, "ui/dist holds the page");
            expectEquals (BinaryData::namedResourceListSize, files.size());

            for (const auto& file : files)
            {
                const auto name = file.getFileName();
                const auto resource = webview::findResource ("/" + name);
                expect (resource.has_value(), name + " is not served");

                if (! resource.has_value())
                    continue;

                juce::MemoryBlock onDisk;
                file.loadFileAsData (onDisk);
                expect (resource->data.size() == onDisk.getSize()
                            && std::memcmp (resource->data.data(), onDisk.getData(), onDisk.getSize()) == 0,
                        name + " differs from ui/dist: the embedded copy is stale");
                expectEquals (resource->mimeType, webview::mimeTypeFor (name));
            }
        }

        beginTest ("the root is index.html");
        {
            const auto root = webview::findResource ("/");
            expect (root.has_value());

            if (root.has_value())
                expectEquals (root->mimeType, juce::String ("text/html"));
        }

        beginTest ("a query or fragment is ignored");
        expect (webview::findResource ("/index.js?v=2#top").has_value());

        beginTest ("only exact names match");
        expect (! webview::findResource ("/ndex.js").has_value(), "a name's tail must not match");
        expect (! webview::findResource ("/missing.js").has_value());
        expect (! webview::findResource ("/sub/index.js").has_value(), "dist has no folders");

        beginTest ("MIME types");
        expectEquals (webview::mimeTypeFor ("index.html"), juce::String ("text/html"));
        expectEquals (webview::mimeTypeFor ("index.js"), juce::String ("text/javascript"));
        expectEquals (webview::mimeTypeFor ("index.css"), juce::String ("text/css"));
        expectEquals (webview::mimeTypeFor ("FONT.WOFF2"), juce::String ("font/woff2"));
        expectEquals (webview::mimeTypeFor ("data.bin"), juce::String ("application/octet-stream"));
    }
};

static ResourceTests resourceTests;
