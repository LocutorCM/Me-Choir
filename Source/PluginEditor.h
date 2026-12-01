#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
class MeChoirEditor : public juce::AudioProcessorEditor {
public:
    MeChoirEditor(MeChoirProcessor& p);
    void resized() override;
private:
    MeChoirProcessor& processor;
    std::unique_ptr<juce::WebBrowserComponent> webView;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirEditor)
};
