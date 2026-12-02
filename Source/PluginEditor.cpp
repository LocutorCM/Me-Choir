#include "PluginEditor.h"
#include <BinaryData.h>
#include <cstring>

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

    // Be tolerant of WebKit URL normalisation ("/", "/index.html", or
    // a path with a query string). The editor only embeds one HTML document,
    // so serve that document for the main page request instead of silently
    // returning an empty response when WebKit formats the path differently.
    options = options.withResourceProvider(
        [html](const juce::String& requestedPath)
            -> std::optional<juce::WebBrowserComponent::Resource>
        {
            auto path = requestedPath.upToFirstOccurrenceOf("?", false, false);
            if (path.isEmpty())
                path = "/";

            if (path == "/" || path.endsWith("/index.html"))
            {
                juce::WebBrowserComponent::Resource resource;
                resource.mimeType = "text/html; charset=utf-8";

                const auto* bytes = html.toRawUTF8();
                const auto size = static_cast<size_t>(html.getNumBytesAsUTF8());
                resource.data.resize(size);
                if (size != 0)
                    std::memcpy(resource.data.data(), bytes, size);
                return resource;
            }

            // The optional decorative image is not embedded in this build.
            // Returning no resource lets the HTML onerror handler hide it.
            return std::nullopt;
        });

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
    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
}

void MeChoirEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}
