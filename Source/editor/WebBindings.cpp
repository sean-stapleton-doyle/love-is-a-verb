#include "WebBindings.h"

namespace webview
{
    Relays::Relays (juce::AudioProcessor& processor)
    {
        for (auto* p : processor.getParameters())
        {
            auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p);

            if (parameter == nullptr)
                continue;

            Entry entry;
            entry.parameter = parameter;
            const auto& id = parameter->getParameterID();

            if (dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr)
            {
                entry.kind = Kind::toggle;
                entry.toggle = std::make_unique<juce::WebToggleButtonRelay> (id);
            }
            else if (dynamic_cast<juce::AudioParameterChoice*> (parameter) != nullptr)
            {
                entry.kind = Kind::comboBox;
                entry.comboBox = std::make_unique<juce::WebComboBoxRelay> (id);
            }
            else
            {
                entry.kind = Kind::slider;
                entry.slider = std::make_unique<juce::WebSliderRelay> (id);
            }

            entries.push_back (std::move (entry));
        }
    }

    juce::WebBrowserComponent::Options Relays::addTo (juce::WebBrowserComponent::Options options) const
    {
        for (const auto& entry : entries)
        {
            if (entry.slider != nullptr)
                options = options.withOptionsFrom (*entry.slider);
            else if (entry.toggle != nullptr)
                options = options.withOptionsFrom (*entry.toggle);
            else if (entry.comboBox != nullptr)
                options = options.withOptionsFrom (*entry.comboBox);
        }

        return options;
    }

    std::optional<Relays::Kind> Relays::kindOf (const juce::String& parameterId) const
    {
        for (const auto& entry : entries)
            if (entry.parameter->getParameterID() == parameterId)
                return entry.kind;

        return std::nullopt;
    }

    juce::var describeParameters (juce::AudioProcessor& processor)
    {
        juce::Array<juce::var> list;

        for (auto* p : processor.getParameters())
        {
            auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p);

            if (parameter == nullptr)
                continue;

            const auto& range = parameter->getNormalisableRange();
            auto* object = new juce::DynamicObject();
            object->setProperty ("id", parameter->getParameterID());
            object->setProperty ("name", parameter->getName (100));
            object->setProperty ("label", parameter->getLabel());
            object->setProperty ("min", range.start);
            object->setProperty ("max", range.end);
            object->setProperty ("skew", range.skew);
            object->setProperty ("interval", range.interval);
            object->setProperty ("def", parameter->convertFrom0to1 (parameter->getDefaultValue()));

            if (dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr)
            {
                object->setProperty ("kind", "toggle");
            }
            else if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter))
            {
                object->setProperty ("kind", "choice");
                juce::Array<juce::var> choices;

                for (const auto& c : choice->choices)
                    choices.add (c);

                object->setProperty ("choices", choices);
            }
            else
            {
                object->setProperty ("kind", "slider");
            }

            list.add (juce::var (object));
        }

        return list;
    }

    Attachments::Attachments (Relays& relays)
    {
        // No undo manager: the host owns undo for parameter changes.
        for (auto& entry : relays.entries)
        {
            if (entry.slider != nullptr)
                sliders.push_back (std::make_unique<juce::WebSliderParameterAttachment> (*entry.parameter, *entry.slider, nullptr));
            else if (entry.toggle != nullptr)
                toggles.push_back (std::make_unique<juce::WebToggleButtonParameterAttachment> (*entry.parameter, *entry.toggle, nullptr));
            else if (entry.comboBox != nullptr)
                comboBoxes.push_back (std::make_unique<juce::WebComboBoxParameterAttachment> (*entry.parameter, *entry.comboBox, nullptr));
        }
    }
}
