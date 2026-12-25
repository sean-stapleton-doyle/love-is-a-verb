#include "AuditionBindings.h"
#include "../PluginProcessor.h"

namespace webview
{
    namespace
    {
        juce::var answer (bool ok, const juce::String& error = {})
        {
            auto* result = new juce::DynamicObject();
            result->setProperty ("ok", ok);
            if (error.isNotEmpty())
                result->setProperty ("error", error);
            return juce::var (result);
        }

        juce::var sourceList (const plugin::Audition& audition)
        {
            juce::Array<juce::var> list;
            for (const auto& choice : audition.sources())
            {
                auto* entry = new juce::DynamicObject();
                entry->setProperty ("id", choice.id);
                entry->setProperty ("name", choice.name);
                list.add (juce::var (entry));
            }
            return list;
        }
    }

    juce::var hostInfo (PluginProcessor& processor)
    {
        auto* info = new juce::DynamicObject();
        info->setProperty ("standalone", processor.getAudition() != nullptr);
        return juce::var (info);
    }

    juce::var callAudition (PluginProcessor& processor, const juce::String& name, const juce::Array<juce::var>& args)
    {
        auto* audition = processor.getAudition();
        if (audition == nullptr)
            return answer (false, "The test player is only in the Standalone app");

        const auto arg = args.isEmpty() ? juce::var() : args.getReference (0);

        if (name == "auditionSources")
        {
            // The status too, so the panel starts out right without waiting
            // for the next change.
            auto result = auditionStatus (processor);
            auto* object = result.getDynamicObject();
            object->setProperty ("ok", true);
            object->setProperty ("repeat", audition->getRepeat());
            object->setProperty ("gap", audition->getGap());
            object->setProperty ("level", audition->getLevelDb());
            object->setProperty ("tempo", audition->getTempo());
            return result;
        }

        if (name == "auditionSelect")
            return audition->select (arg.toString()) ? answer (true) : answer (false, "No source called " + arg.toString());

        if (name == "auditionOpenFile")
        {
            audition->chooseFile();
            return answer (true);
        }

        if (name == "auditionPlay")
        {
            audition->play();
            return answer (true);
        }

        if (name == "auditionStop")
        {
            audition->stop();
            return answer (true);
        }

        if (name == "auditionSet")
        {
            if (! arg.isObject())
                return answer (false, "auditionSet takes an object");
            if (arg.hasProperty ("repeat"))
                audition->setRepeat (static_cast<bool> (arg["repeat"]));
            if (arg.hasProperty ("gap"))
                audition->setGap (static_cast<double> (arg["gap"]));
            if (arg.hasProperty ("level"))
                audition->setLevelDb (static_cast<float> (static_cast<double> (arg["level"])));
            if (arg.hasProperty ("tempo"))
                audition->setTempo (static_cast<double> (arg["tempo"]));
            return answer (true);
        }

        if (name == "auditionRender")
            return processor.startRender() ? answer (true) : answer (false, "A render is already running");

        if (name == "auditionReveal")
            return audition->revealLastRender() ? answer (true) : answer (false, "Nothing rendered yet");

        return answer (false, "No audition function called " + name);
    }

    juce::var auditionStatus (PluginProcessor& processor)
    {
        auto* audition = processor.getAudition();
        if (audition == nullptr)
            return {};

        const auto s = audition->status();
        auto* status = new juce::DynamicObject();
        status->setProperty ("sources", sourceList (*audition));
        status->setProperty ("selected", audition->selected());
        status->setProperty ("source", s.source);
        status->setProperty ("playing", s.playing);
        status->setProperty ("position", s.position);
        status->setProperty ("length", s.length);
        status->setProperty ("loading", s.loading);
        status->setProperty ("rendering", s.rendering);
        status->setProperty ("progress", s.progress);
        status->setProperty ("lastRender", s.lastRender);
        status->setProperty ("error", s.error);
        status->setProperty ("note", s.note);
        return juce::var (status);
    }

    juce::WebBrowserComponent::Options addAuditionFunctions (juce::WebBrowserComponent::Options options, PluginProcessor& processor)
    {
        options = options.withNativeFunction ("getHostInfo",
                                              [&processor] (const juce::Array<juce::var>&,
                                                            juce::WebBrowserComponent::NativeFunctionCompletion complete)
                                              {
                                                  complete (hostInfo (processor));
                                              });

        for (const auto& name : auditionFunctions)
            options = options.withNativeFunction (name,
                                                  [&processor, name] (const juce::Array<juce::var>& args,
                                                                      juce::WebBrowserComponent::NativeFunctionCompletion complete)
                                                  {
                                                      complete (callAudition (processor, name, args));
                                                  });

        return options;
    }
}
