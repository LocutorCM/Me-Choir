#include "PluginEditor.h"
#include <BinaryData.h>
#include <cstddef>
#include <vector>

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

    // JUCE's resource provider gives WKWebView a real juce:// origin.
    // This is more reliable in sandboxed Audio Unit hosts than data: URLs.
    options = options.withResourceProvider(
        [html](const juce::String& resourcePath)
            -> std::optional<juce::WebBrowserComponent::Resource>
        {
            if (resourcePath != "/" && resourcePath != "/index.html")
                return std::nullopt;

            const auto* htmlUtf8 = html.toRawUTF8();
            const auto htmlSize = (size_t) html.getNumBytesAsUTF8();
            juce::WebBrowserComponent::Resource resource;
            resource.mimeType = "text/html; charset=utf-8";
            resource.data.resize(htmlSize);
            for (size_t i = 0; i < htmlSize; ++i)
                resource.data[i] = static_cast<std::byte>(
                    static_cast<unsigned char>(htmlUtf8[i]));
            return resource;
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    addAndMakeVisible(*webView);
    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
}

void MeChoirEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}
