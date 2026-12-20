// The editor's bindings: every parameter must reach the page through a relay
// of the right kind, with an attachment keeping the two in step, and
// getParameterInfo must describe it. A parameter added to Parameters.cpp is
// covered without touching this file.

#include "../Source/PluginProcessor.h"
#include "../Source/Parameters.h"
#include "../Source/editor/WebBindings.h"

namespace
{
    const juce::var* findParameter (const juce::var& list, const juce::String& id)
    {
        if (const auto* array = list.getArray())
            for (const auto& entry : *array)
                if (entry["id"].toString() == id)
                    return &entry;

        return nullptr;
    }
}

class BindingTests : public juce::UnitTest
{
public:
    BindingTests() : UnitTest ("Bindings", "bindings") {}

    void runTest() override
    {
        PluginProcessor processor;
        webview::Relays relays (processor);
        webview::Attachments attachments (relays);

        beginTest ("every parameter has a relay of the right kind");
        {
            using Kind = webview::Relays::Kind;
            int total = 0;
            juce::StringArray ids;

            for (auto* p : processor.getParameters())
            {
                auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (p);

                if (parameter == nullptr)
                    continue;

                ++total;
                const auto id = parameter->getParameterID();
                ids.add (id);

                const auto expected = dynamic_cast<juce::AudioParameterBool*> (parameter) != nullptr     ? Kind::toggle
                                      : dynamic_cast<juce::AudioParameterChoice*> (parameter) != nullptr ? Kind::comboBox
                                                                                                         : Kind::slider;
                const auto kind = relays.kindOf (id);
                expect (kind.has_value(), id + " has no relay");
                expect (kind == expected, id + " has the wrong kind of relay");
            }

            expectEquals (total, 3);
            expectEquals (relays.size(), total);

            // The page looks relays up by parameter ID, so IDs must be unique.
            auto unique = ids;
            unique.removeDuplicates (false);
            expectEquals (unique.size(), ids.size());
        }

        beginTest ("every relay has an attachment");
        expectEquals (attachments.size(), relays.size());

        beginTest ("getParameterInfo describes each parameter");
        {
            const auto info = webview::describeParameters (processor);
            expectEquals (info.size(), 3);

            if (const auto* gain = findParameter (info, params::gain); gain != nullptr)
            {
                expectEquals ((*gain)["kind"].toString(), juce::String ("slider"));
                expectEquals ((float) (*gain)["min"], params::minGainDb);
                expectEquals ((float) (*gain)["max"], params::maxGainDb);
                expectWithinAbsoluteError ((float) (*gain)["def"], 0.0f, 1.0e-4f);
                expectEquals ((*gain)["label"].toString(), juce::String ("dB"));
                expectEquals ((*gain)["name"].toString(), juce::String ("Gain"));
            }
            else
            {
                expect (false, "gain is missing");
            }

            if (const auto* bypass = findParameter (info, params::bypass); bypass != nullptr)
            {
                expectEquals ((*bypass)["kind"].toString(), juce::String ("toggle"));
                expectEquals ((float) (*bypass)["def"], 0.0f);
            }
            else
            {
                expect (false, "bypass is missing");
            }

            if (const auto* channels = findParameter (info, params::channels); channels != nullptr)
            {
                expectEquals ((*channels)["kind"].toString(), juce::String ("choice"));
                const auto* choices = (*channels)["choices"].getArray();
                expect (choices != nullptr && choices->size() == 3, "channels has three choices");

                if (choices != nullptr && choices->size() == 3)
                {
                    expectEquals ((*choices)[0].toString(), juce::String ("Stereo"));
                    expectEquals ((*choices)[1].toString(), juce::String ("Mono"));
                    expectEquals ((*choices)[2].toString(), juce::String ("Swap"));
                }
            }
            else
            {
                expect (false, "channels is missing");
            }
        }
    }
};

static BindingTests bindingTests;
