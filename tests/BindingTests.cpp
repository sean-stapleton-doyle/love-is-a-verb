// The editor's bindings: every parameter must reach the page through a relay
// of the right kind, with an attachment keeping the two in step, and
// getParameterInfo must describe it. A parameter added to Parameters.cpp is
// covered without touching this file.

#include "../Source/PluginEditor.h"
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

// The editor opens at full size where it fits 85% of the screen, else smaller
// (docs/ui.md, "The window").
static_assert (PluginEditor::openingScale (896, 1200) >= 1.0);
static_assert (PluginEditor::openingScale (896, 875) > 0.829 && PluginEditor::openingScale (896, 875) < 0.831);
static_assert (PluginEditor::openingScale (896, 300) <= 0.5);
static_assert (PluginEditor::openingScale (896, 0) >= 1.0);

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

            expectEquals (total, 92);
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
            expectEquals (info.size(), 92);

            if (const auto* decay = findParameter (info, params::decayTime); decay != nullptr)
            {
                expectEquals ((*decay)["kind"].toString(), juce::String ("slider"));
                expectEquals ((float) (*decay)["min"], params::ranges::decayTimeS.min);
                expectEquals ((float) (*decay)["max"], params::ranges::decayTimeS.max);
                expectWithinAbsoluteError ((float) (*decay)["def"], params::ranges::decayTimeS.def, 1.0e-4f);
                expectEquals ((*decay)["name"].toString(), juce::String ("Decay"));
            }
            else
            {
                expect (false, "decayTime is missing");
            }

            if (const auto* algorithm = findParameter (info, params::algorithm); algorithm != nullptr)
            {
                expectEquals ((*algorithm)["kind"].toString(), juce::String ("choice"));
                expectEquals ((*algorithm)["name"].toString(), juce::String ("Algorithm"));
                const auto* choices = (*algorithm)["choices"].getArray();
                expect (choices != nullptr && choices->size() == params::algorithmPlaces, "algorithm has nine choices and its spares");
                if (choices != nullptr && choices->size() == params::algorithmPlaces)
                {
                    expectEquals ((*choices)[4].toString(), juce::String ("Tape echo"));
                    expectEquals ((*choices)[5].toString(), juce::String ("Expanse"));
                    expectEquals ((*choices)[8].toString(), juce::String ("Resonator"));
                    expectEquals ((*choices)[9].toString(), juce::String ("Spare 10"));
                }
            }
            else
            {
                expect (false, "algorithm is missing");
            }

            // docs/grains.md, "Ranges and defaults".
            if (const auto* order = findParameter (info, params::grainOrder); order != nullptr)
            {
                expectEquals ((*order)["kind"].toString(), juce::String ("choice"));
                const auto* choices = (*order)["choices"].getArray();
                expect (choices != nullptr && choices->size() == 3, "grainOrder has three choices");
                if (choices != nullptr && choices->size() == 3)
                {
                    expectEquals ((*choices)[0].toString(), juce::String ("Pre"));
                    expectEquals ((*choices)[1].toString(), juce::String ("Post"));
                    expectEquals ((*choices)[2].toString(), juce::String ("Parallel"));
                }
            }
            else
            {
                expect (false, "grainOrder is missing");
            }

            // docs/tape-echo.md, "The algorithm parameter".
            if (const auto* heads = findParameter (info, params::tapeHeads); heads != nullptr)
            {
                expectEquals ((*heads)["kind"].toString(), juce::String ("choice"));
                const auto* choices = (*heads)["choices"].getArray();
                expect (choices != nullptr && choices->size() == 7, "tapeHeads has seven choices");
                if (choices != nullptr && choices->size() == 7)
                {
                    expectEquals ((*choices)[0].toString(), juce::String ("1"));
                    expectEquals ((*choices)[6].toString(), juce::String ("1+2+3"));
                }
            }
            else
            {
                expect (false, "tapeHeads is missing");
            }

            if (const auto* damping = findParameter (info, params::damping); damping != nullptr)
            {
                expectEquals ((*damping)["label"].toString(), juce::String ("Hz"));
                expectWithinAbsoluteError ((float) (*damping)["def"], params::ranges::dampingHz.def, 1.0f);
            }
            else
            {
                expect (false, "damping is missing");
            }

            if (const auto* timing = findParameter (info, params::grainTiming); timing != nullptr)
            {
                expectEquals ((*timing)["kind"].toString(), juce::String ("choice"));
                const auto* choices = (*timing)["choices"].getArray();
                expect (choices != nullptr && choices->size() == 10, "grainTiming has ten choices");

                if (choices != nullptr && choices->size() == 10)
                {
                    expectEquals ((*choices)[0].toString(), juce::String ("Random"));
                    expectEquals ((*choices)[9].toString(), juce::String ("1/32"));
                }
            }
            else
            {
                expect (false, "grainTiming is missing");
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
        }
    }
};

static BindingTests bindingTests;
