#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

//==============================================================================
class MeChoirProcessor : public juce::AudioProcessor
{
public:
    MeChoirProcessor();
    ~MeChoirProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    struct Voice
    {
        std::vector<float> delayBuffer;
        int writePos = 0;
        float lfoPhase = 0.0f;
        float grainPhase = 0.0f;

        void prepare(double sampleRate, float bufferMs, float phaseOffset);
        float process(float input, float semitones, float detuneCents,
                      float vibratoRate, float vibratoDepth, double sampleRate);
        float readInterpolated(float delaySamples) const;
    };

    static constexpr int maxChoirVoices = 6;
    std::array<std::array<Voice, 2>, maxChoirVoices> voices;
    juce::Reverb reverb;

    float smoothMix = 0.8f;
    float smoothInputGain = 1.0f;
    float smoothOutputGain = 1.0f;
    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirProcessor)
};
