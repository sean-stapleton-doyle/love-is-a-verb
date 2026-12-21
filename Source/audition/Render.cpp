#include "Render.h"

#include <juce_audio_formats/juce_audio_formats.h>

namespace plugin::render
{
    juce::int64 lengthOf (const juce::AudioProcessor& processor, const liv::audition::Source& source)
    {
        const auto tail = juce::jlimit (0.0, maxTailSeconds, processor.getTailLengthSeconds()) + extraSeconds;
        return static_cast<juce::int64> (source.length()) + static_cast<juce::int64> (std::lround (tail * source.sampleRate));
    }

    juce::String describe (const juce::AudioProcessor& processor, const liv::audition::Source& source)
    {
        auto* parameters = new juce::DynamicObject();
        for (auto* p : processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                parameters->setProperty (ranged->getParameterID(), ranged->convertFrom0to1 (ranged->getValue()));

        auto* root = new juce::DynamicObject();
        root->setProperty ("source", juce::String (source.name));
        root->setProperty ("sampleRate", source.sampleRate);
        root->setProperty ("parameters", juce::var (parameters));
        return juce::JSON::toString (juce::var (root));
    }

    juce::File nameFor (const juce::File& folder, const liv::audition::Source& source, juce::Time time)
    {
        const auto stem = juce::File::createLegalFileName (juce::File (juce::String (source.name)).getFileNameWithoutExtension());
        const auto name = stem + "-" + time.formatted ("%Y-%m-%d-%H%M%S") + ".wav";
        return folder.getChildFile (name).getNonexistentSibling (false);
    }

    Result toFile (juce::AudioProcessor& processor,
                   const liv::audition::Source& source,
                   const juce::File& wav,
                   std::atomic<double>* progress,
                   const std::atomic<bool>* cancel)
    {
        Result result;
        result.wav = wav;
        result.json = wav.withFileExtension ("json");

        if (source.length() == 0 || source.sampleRate <= 0.0)
        {
            result.error = "Nothing to render";
            return result;
        }

        if (const auto made = wav.getParentDirectory().createDirectory(); made.failed())
        {
            result.error = "Can't make " + wav.getParentDirectory().getFullPathName() + ": " + made.getErrorMessage();
            return result;
        }

        juce::WavAudioFormat format;
        auto stream = wav.createOutputStream();
        if (stream == nullptr)
        {
            result.error = "Can't write " + wav.getFullPathName();
            return result;
        }

        std::unique_ptr<juce::AudioFormatWriter> writer (format.createWriterFor (stream.get(), source.sampleRate, 2, 24, {}, 0));
        if (writer == nullptr)
        {
            result.error = "Can't write a WAV at " + juce::String (source.sampleRate) + " Hz";
            return result;
        }
        static_cast<void> (stream.release());   // the writer owns it now

        processor.setRateAndBufferSizeDetails (source.sampleRate, blockSize);
        processor.prepareToPlay (source.sampleRate, blockSize);

        const auto total = lengthOf (processor, source);
        const auto sourceLength = static_cast<juce::int64> (source.length());
        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;

        for (juce::int64 done = 0; done < total; done += blockSize)
        {
            if (cancel != nullptr && cancel->load())
            {
                writer.reset();
                processor.releaseResources();
                wav.deleteFile();
                result.error = "Render cancelled";
                return result;
            }

            const auto n = static_cast<int> (std::min<juce::int64> (blockSize, total - done));
            buffer.setSize (2, n, false, false, true);
            buffer.clear();

            if (done < sourceLength)
            {
                const auto fromSource = static_cast<int> (std::min<juce::int64> (n, sourceLength - done));
                buffer.copyFrom (0, 0, source.left.data() + done, fromSource);
                buffer.copyFrom (1, 0, source.right.data() + done, fromSource);
            }

            processor.processBlock (buffer, midi);
            writer->writeFromAudioSampleBuffer (buffer, 0, n);

            if (progress != nullptr)
                progress->store (static_cast<double> (done + n) / static_cast<double> (total));
        }

        writer.reset();
        processor.releaseResources();

        if (! result.json.replaceWithText (describe (processor, source)))
            result.error = "Can't write " + result.json.getFullPathName();

        return result;
    }
}
