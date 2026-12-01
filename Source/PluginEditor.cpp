#include "PluginEditor.h"
#include <BinaryData.h>

MeChoirEditor::MeChoirEditor(MeChoirProcessor& p)
 : AudioProcessorEditor(&p), processor(p)
{
    setSize(1100, 860);
    setResizable(true, true);
    setName("EC Gospel Choir");
    auto html = juce::String::fromUTF8(BinaryData::index_html, BinaryData::index_htmlSize);
    auto page = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
                    .getChildFile("ECStudio/MeChoir/index.html");
    page.getParentDirectory().createDirectory();
    page.replaceWithText(html);

    juce::WebBrowserComponent::Options options;
    options = options.withNativeFunction("setParameter",
        [this](const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion complete)
        {
            if(args.size()>=2) processor.setUiParameter(args[0].toString(), (float)args[1]);
            complete(juce::var(true));
        });
    options = options.withNativeFunction("command",
        [this](const juce::Array<juce::var>& args, juce::WebBrowserComponent::NativeFunctionCompletion complete)
        {
            if(args.isEmpty()){complete(juce::var(false));return;}
            auto cmd=args[0].toString();
            if(cmd=="preset" && args.size()>1) processor.applyPreset(args[1].toString());
            else if(cmd=="allOn"||cmd=="allOff"||cmd=="only3"||cmd=="sopranos"||cmd=="bajos") processor.setVoiceGroup(cmd);
            else if(cmd.startsWith("solo:")) processor.setVoiceGroup(cmd);
            else if(cmd=="export") processor.exportLastCapture();
            complete(juce::var(true));
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);
    webView->goToURL("file://" + page.getFullPathName());
}
void MeChoirEditor::resized()
{
    if(webView) webView->setBounds(getLocalBounds());
}