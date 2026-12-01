#include "PluginEditor.h"
MeChoirEditor::MeChoirEditor(MeChoirProcessor& p) : AudioProcessorEditor(&p), processor(p) {
    setSize(1100, 700); setName("Me Choir");
    webView = std::make_unique<juce::WebBrowserComponent>();
    auto htmlFile = juce::File::getSpecialLocation(juce::File::currentApplicationFile).getChildFile("UI/index.html");
    webView->goToURL("file://" + htmlFile.getFullPathName());
    addAndMakeVisible(*webView);
}
void MeChoirEditor::resized() { webView->setBounds(getLocalBounds()); }
