#include "PluginProcessor.h"
#include "PluginEditor.h"
MeChoirProcessor::MeChoirProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true).withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "MeChoirParams", createParameters()) {}
MeChoirProcessor::~MeChoirProcessor() {}
juce::AudioProcessorValueTreeState::ParameterLayout MeChoirProcessor::createParameters() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>("mix", "Mix", 0.0f, 1.0f, 0.8f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("spread", "Spread", 0.0f, 1.0f, 0.6f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("reverb", "Reverb", 0.0f, 1.0f, 0.7f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("delay", "Delay", 0.0f, 1.0f, 0.3f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("tune", "Auto-Tune", 0.0f, 1.0f, 0.7f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("human", "Humanizar", 0.0f, 1.0f, 0.45f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("formant", "Formante", 0.5f, 1.5f, 1.0f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>("vibrato", "Vibrato", 0.0f, 1.0f, 0.4f));
    return {p.begin(), p.end()};
}
void MeChoirProcessor::prepareToPlay(double sr, int bs) { choir.prepare(sr, bs); }
void MeChoirProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    float mix = *apvts.getRawParameterValue("mix");
    float rev = *apvts.getRawParameterValue("reverb");
    float form = *apvts.getRawParameterValue("formant");
    choir.spread = *apvts.getRawParameterValue("spread");
    choir.process(buffer, mix, rev, form);
}
void MeChoirProcessor::releaseResources() {}
juce::AudioProcessorEditor* MeChoirProcessor::createEditor() { return new MeChoirEditor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MeChoirProcessor(); }
