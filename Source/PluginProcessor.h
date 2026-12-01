#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ChoirDSP.h"
class MeChoirProcessor : public juce::AudioProcessor {
public:
    MeChoirProcessor(); ~MeChoirProcessor() override;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Me Choir"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.5; }
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameters();
private:
    ECChoirDSP choir;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirProcessor)
};
