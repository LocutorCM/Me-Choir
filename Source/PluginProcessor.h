#pragma once

#include <JuceHeader.h>

//==============================================================================
class MeChoirProcessor : public juce::AudioProcessor
{
public:
    //==============================================================================
    MeChoirProcessor();
    ~MeChoirProcessor() override;

    //==============================================================================
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    // Programs - CORREGIDO: estos eran los que faltaban
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    //==============================================================================
    // State - CORREGIDO
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    //==============================================================================
    // Parameters - EC Audio Me Choir
    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    //==============================================================================
    // Choir DSP - 3 voces detune + delay
    struct Voice
    {
        std::vector<float> delayBuffer;
        int writePos = 0;
        float lfoPhase = 0.0f;
        void prepare(double sr, float maxDelayMs);
        float process(float input, float delayMs, float lfoRate, float lfoDepth, double sr);
    };

    Voice voices[3];
    float smoothMix = 0.8f;
    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirProcessor)
};
