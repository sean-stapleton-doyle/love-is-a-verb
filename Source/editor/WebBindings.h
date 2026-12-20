#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <optional>

//==============================================================================
// The bridge between the plugin's parameters and the page.
//
// Every parameter gets one JUCE web relay, named by its parameter ID: a toggle
// for an AudioParameterBool, a combo box for an AudioParameterChoice, and a
// slider for everything else. The page asks for the same names through the
// JUCE JS bridge (getSliderState / getToggleState / getComboBoxState).
//
// Relays and attachments are two objects because the editor must order them
// around its WebBrowserComponent: relays are built before the browser (whose
// options they feed) and destroyed after it; attachments are built after it
// and destroyed before it. See Source/PluginEditor.h.
//==============================================================================
namespace webview
{
    class Relays
    {
    public:
        enum class Kind { slider, toggle, comboBox };

        explicit Relays (juce::AudioProcessor& processor);

        // Adds every relay to the browser's options.
        juce::WebBrowserComponent::Options addTo (juce::WebBrowserComponent::Options options) const;

        int size() const noexcept { return static_cast<int> (entries.size()); }

        // The relay kind for a parameter ID, or nothing if it has none.
        std::optional<Kind> kindOf (const juce::String& parameterId) const;

    private:
        friend class Attachments;

        struct Entry
        {
            juce::RangedAudioParameter* parameter = nullptr;
            Kind kind = Kind::slider;
            std::unique_ptr<juce::WebSliderRelay> slider;
            std::unique_ptr<juce::WebToggleButtonRelay> toggle;
            std::unique_ptr<juce::WebComboBoxRelay> comboBox;
        };

        std::vector<Entry> entries;
    };

    // Every parameter as the page needs it, for the getParameterInfo native
    // function: an array of objects with id, name, kind ("slider", "toggle" or
    // "choice"), min, max, skew, interval, def (the default, in real units),
    // label (the unit) and, for a choice, its choices. The relays carry the
    // live values; this carries what they don't, such as defaults and units.
    juce::var describeParameters (juce::AudioProcessor& processor);

    class Attachments
    {
    public:
        explicit Attachments (Relays& relays);

        int size() const noexcept
        {
            return static_cast<int> (sliders.size() + toggles.size() + comboBoxes.size());
        }

    private:
        std::vector<std::unique_ptr<juce::WebSliderParameterAttachment>> sliders;
        std::vector<std::unique_ptr<juce::WebToggleButtonParameterAttachment>> toggles;
        std::vector<std::unique_ptr<juce::WebComboBoxParameterAttachment>> comboBoxes;
    };
}
