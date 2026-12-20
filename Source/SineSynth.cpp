#include "SineSynth.h"

namespace plugin
{
    namespace
    {
        struct SineSound : juce::SynthesiserSound
        {
            bool appliesToNote (int) override { return true; }
            bool appliesToChannel (int) override { return true; }
        };

        class SineVoice : public juce::SynthesiserVoice
        {
        public:
            bool canPlaySound (juce::SynthesiserSound* sound) override
            {
                return dynamic_cast<SineSound*> (sound) != nullptr;
            }

            void startNote (int note, float velocity, juce::SynthesiserSound*, int) override
            {
                const auto sampleRate = getSampleRate();
                phase = 0.0;
                phaseStep = juce::MathConstants<double>::twoPi
                            * juce::MidiMessage::getMidiNoteInHertz (note) / sampleRate;
                level = 0.2f * velocity;

                envelope.setSampleRate (sampleRate);
                envelope.setParameters ({ SineSynth::attackSeconds, 0.0f, 1.0f, SineSynth::releaseSeconds });
                envelope.noteOn();
            }

            void stopNote (float, bool allowTailOff) override
            {
                if (allowTailOff)
                {
                    envelope.noteOff();
                }
                else
                {
                    envelope.reset();
                    clearCurrentNote();
                }
            }

            void pitchWheelMoved (int) override {}
            void controllerMoved (int, int) override {}

            void renderNextBlock (juce::AudioBuffer<float>& output, int start, int numSamples) override
            {
                if (! isVoiceActive())
                    return;

                for (int i = start; i < start + numSamples; ++i)
                {
                    const auto sample = level * envelope.getNextSample() * static_cast<float> (std::sin (phase));
                    phase += phaseStep;

                    for (int channel = 0; channel < output.getNumChannels(); ++channel)
                        output.addSample (channel, i, sample);

                    if (! envelope.isActive())
                    {
                        clearCurrentNote();
                        break;
                    }
                }

                phase = std::fmod (phase, juce::MathConstants<double>::twoPi);
            }

        private:
            juce::ADSR envelope;
            double phase = 0.0;
            double phaseStep = 0.0;
            float level = 0.0f;
        };
    }

    SineSynth::SineSynth()
    {
        for (int i = 0; i < numVoices; ++i)
            addVoice (new SineVoice());

        addSound (new SineSound());
    }
}
