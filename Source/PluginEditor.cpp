#include "PluginEditor.h"
#include <BinaryData.h>
#include <cstddef>
#include <cmath>

namespace
{
    juce::WebBrowserComponent::Resource makeResource(const juce::String& text,
                                                       const juce::String& mimeType)
    {
        const auto* bytes = text.toRawUTF8();
        const auto size = (size_t) text.getNumBytesAsUTF8();

        juce::WebBrowserComponent::Resource resource;
        resource.mimeType = mimeType;
        resource.data.resize(size);

        for (size_t i = 0; i < size; ++i)
            resource.data[i] = static_cast<std::byte>(
                static_cast<unsigned char>(bytes[i]));

        return resource;
    }
}

MeChoirEditor::MeChoirEditor(MeChoirProcessor& p)
    : AudioProcessorEditor(&p), processorRef(p)
{
    setName("EC Gospel Choir");
    setSize(1100, 860);
    setResizable(true, true);

    const auto html = juce::String::fromUTF8(BinaryData::index_html,
                                             BinaryData::index_htmlSize);

    // Visible fallback for the optional header artwork missing from older packages.
    const juce::String artwork = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="1400" height="320" viewBox="0 0 1400 320">
          <defs>
            <linearGradient id="g" x1="0" y1="0" x2="1" y2="0">
              <stop offset="0" stop-color="#ffe600"/><stop offset=".38" stop-color="#ff7a00"/>
              <stop offset=".7" stop-color="#ff2d95"/><stop offset="1" stop-color="#8a00ff"/>
            </linearGradient>
          </defs>
          <rect width="1400" height="320" rx="24" fill="#0b0b14"/>
          <rect x="5" y="5" width="1390" height="310" rx="20" fill="none" stroke="url(#g)" stroke-width="8"/>
          <text x="700" y="145" fill="url(#g)" font-family="Arial,sans-serif" font-size="76" font-weight="900" text-anchor="middle">EC GOSPEL CHOIR</text>
          <text x="700" y="220" fill="#ffffff" font-family="Arial,sans-serif" font-size="34" letter-spacing="8" text-anchor="middle">6 VOCES + PRINCIPAL</text>
        </svg>)SVG";

    juce::WebBrowserComponent::Options options;
    options = options.withNativeIntegrationEnabled();

    options = options.withNativeFunction(
        "setParameter",
        [this](const juce::Array<juce::var>& args,
               juce::WebBrowserComponent::NativeFunctionCompletion complete)
        {
            if (args.size() >= 2)
            {
                const auto id = args[0].toString();
                const auto value = (float) args[1];

                if (std::isfinite(value))
                    processorRef.setUiParameter(id, value);
            }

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
                processorRef.applyPreset(args[1].toString());
            else if (command == "allOn" || command == "allOff"
                     || command == "only3" || command == "sopranos"
                     || command == "bajos" || command.startsWith("solo:"))
                processorRef.setVoiceGroup(command);
            else if (command == "export")
                processorRef.exportLastCapture();

            complete(juce::var(true));
        });

    // Report browser-side failures to the macOS Console / plugin host log.
    options = options.withEventListener(
        "ec-ui-status",
        [](juce::var event)
        {
            juce::Logger::writeToLog("[EC Gospel Choir WebView] "
                + event.getProperty("status", {}).toString()
                + ": " + event.getProperty("detail", {}).toString());
        });

    options = options.withUserScript(R"JS(
        (() => {
            const report = (status, detail = "") => {
                try {
                    window.__JUCE__.backend.emitEvent("ec-ui-status", {
                        status,
                        detail: String(detail).slice(0, 500)
                    });
                } catch (_) {}
            };
            window.addEventListener("error", event =>
                report("javascript-error", event.message + " at " +
                       event.filename + ":" + event.lineno));
            window.addEventListener("unhandledrejection", event =>
                report("promise-error", event.reason));
            window.addEventListener("load", () => {
                report("page-loaded", document.title);
                window.setTimeout(() => report(
                    "dom-check",
                    document.body ? document.body.innerText.slice(0, 160) : "body missing"
                ), 300);
            });
        })();
    )JS");

    // Serve all bundled UI resources from JUCE's supported local origin.
    options = options.withResourceProvider(
        [html, artwork](const juce::String& resourcePath)
            -> std::optional<juce::WebBrowserComponent::Resource>
        {
            if (resourcePath == "/" || resourcePath == "/index.html")
                return makeResource(html, "text/html; charset=utf-8");

            if (resourcePath == "/choir-plugin.jpg"
                || resourcePath == "/choir-plugin.png")
                return makeResource(artwork, "image/svg+xml");

            return std::nullopt;
        });

    webView = std::make_unique<juce::WebBrowserComponent>(options);
    webView->setBounds(getLocalBounds());
    addAndMakeVisible(*webView);

    // Navigate only after the WebView has been created and attached.
    webView->goToURL(juce::WebBrowserComponent::getResourceProviderRoot());
}

void MeChoirEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff0b0b14));
}

void MeChoirEditor::resized()
{
    if (webView != nullptr)
        webView->setBounds(getLocalBounds());
}
