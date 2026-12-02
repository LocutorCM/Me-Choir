#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class MeChoirEditor : public juce::AudioProcessorEditor
{
public:
    explicit MeChoirEditor(MeChoirProcessor& p);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    MeChoirProcessor& processorRef;
    std::unique_ptr<juce::WebBrowserComponent> webView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirEditor)
};
