#include "PluginEditor.h"
#include <BinaryData.h>

MeChoirEditor::MeChoirEditor(MeChoirProcessor& p)
    : AudioProcessorEditor(&p), processor(p)
{
    setSize(1100, 860);
    setResizable(true, true);
    setName("EC Gospel Choir");

    const auto html = juce::String::fromUTF8(BinaryData::index_html,
                                             BinaryData::index_htmlSize);

    juce::WebBrowserComponent::Options options;
    options = options.withNativeIntegrationEnabled();

    options = options.withNativeFunction(
        "setParameter",
        [this](const juce::Array<juce::var>& args,
               juce::WebBrowserComponent::NativeFunctionCompletion complete)
        {
            if (args.size() >= 2)
                processor.setUiParameter(args[0].toString(), (float) args[1]);
            complete(juce::var(true));
        });

    options = options.withNativeFunction(
        "command",
        [this](const juce::Array<juce::var>& args,
               juce::WebBrowserComponent::NativeFunctionCompletion complete)
        {
            if (args.isEmpty())
            {
                complete(juce::var(false));
                return;
            }

            const auto command = args[0].toString();
            if (command == "preset" && args.size() > 1)
                processor.applyPreset(args[1].toString());
            else if (command == "allOn" || command == "allOff"
                     || command == "only3" || command == "sopranos"
                     || command == "bajos" || command.startsWith("solo:"))
                processor.setVoiceGroup(command);
            else if (command == "export")
                processor.exportLastCapture();

            complete(juce::var(true));
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);

    // Load the embedded document as a self-contained data URL. This bypasses
    // WebKit custom-scheme/resource-provider routing, which was leaving the
    // editor background visible on affected macOS hosts.
    const juce::MemoryBlock htmlBytes(html.toRawUTF8(),
                                      (size_t) html.getNumBytesAsUTF8());
    const auto dataUrl = "data:text/html;charset=utf-8;base64,"
                       + htmlBytes.toBase64Encoding();
    webView->goToURL(dataUrl);
}

void MeChoirEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}
