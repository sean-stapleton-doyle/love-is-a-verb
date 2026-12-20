#include "Resources.h"
#include "BinaryData.h"

namespace webview
{
    std::optional<juce::WebBrowserComponent::Resource> findResource (const juce::String& path)
    {
        auto name = path.upToFirstOccurrenceOf ("?", false, false)
                        .upToFirstOccurrenceOf ("#", false, false)
                        .trimCharactersAtStart ("/");

        if (name.isEmpty())
            name = "index.html";

        for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        {
            const auto* resourceName = BinaryData::namedResourceList[i];
            const auto* fileName = BinaryData::getNamedResourceOriginalFilename (resourceName);

            if (fileName == nullptr || name != fileName)
                continue;

            int size = 0;
            const auto* data = BinaryData::getNamedResource (resourceName, size);

            if (data == nullptr)
                return std::nullopt;

            std::vector<std::byte> bytes (static_cast<size_t> (size));
            std::memcpy (bytes.data(), data, bytes.size());
            return juce::WebBrowserComponent::Resource { std::move (bytes), mimeTypeFor (name) };
        }

        return std::nullopt;
    }

    juce::String mimeTypeFor (const juce::String& fileName)
    {
        static const std::unordered_map<juce::String, const char*> types {
            { "html", "text/html" },
            { "css", "text/css" },
            { "js", "text/javascript" },
            { "json", "application/json" },
            { "svg", "image/svg+xml" },
            { "png", "image/png" },
            { "jpg", "image/jpeg" },
            { "jpeg", "image/jpeg" },
            { "webp", "image/webp" },
            { "woff", "font/woff" },
            { "woff2", "font/woff2" },
            { "ttf", "font/ttf" },
            { "wasm", "application/wasm" },
        };

        const auto extension = fileName.fromLastOccurrenceOf (".", false, false).toLowerCase();

        if (const auto it = types.find (extension); it != types.end())
            return it->second;

        return "application/octet-stream";
    }
}
