#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

class MeChoirEditor : public juce::AudioProcessorEditor
{
public:
    explicit MeChoirEditor(MeChoirProcessor& p);
    void resized() override;
private:
    MeChoirProcessor& processor;
    std::unique_ptr<juce::WebBrowserComponent> webView;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirEditor)
};