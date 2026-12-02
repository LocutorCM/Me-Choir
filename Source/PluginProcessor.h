#pragma once
#include <JuceHeader.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <array>
#include <vector>
#include <atomic>

class MeChoirProcessor : public juce::AudioProcessor
{
public:
    MeChoirProcessor();
    ~MeChoirProcessor() override = default;
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void setUiParameter(const juce::String& id, float value);
    void applyPreset(const juce::String& preset);
    void setVoiceGroup(const juce::String& command);
    void exportLastCapture();

private:
    struct PitchVoice
    {
        signalsmith::stretch::SignalsmithStretch<float> stretcher;
        std::vector<float> inputScratch, output, delayLine;
        int delayWrite = 0;
        int delaySamples = 0;
        double sampleRateHz = 44100.0;
        double vibratoPhase = 0.0;
        double driftPhase = 0.0;
        float vibratoRate = 5.0f;
        float vibratoDepthCents = 2.0f;
        float driftRate = 0.2f;
        void prepare(int maxBlock, double sampleRate, int voiceIndex);
        void processBlock(const float* input, int samples, float semitones,
                          float formantFactor, float delayMs);
        int latencySamples() const;
    };

    std::array<PitchVoice, 6> pitchVoices;
    std::vector<float> monoScratch;
    juce::AudioBuffer<float> dryDelayBuffer;
    int dryDelaySamples = 0;
    int dryDelayWrite = 0;
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> wetBuffer;
    juce::AudioBuffer<float> captureBuffer;
    juce::SpinLock captureLock;
    std::unique_ptr<juce::FileChooser> exportChooser;
    std::atomic<int> captureWrite{0};
    std::atomic<int> captureCount{0};
    double sampleRateHz = 44100.0;
    int maxBlock = 512;
    juce::File lastExportFolder;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MeChoirProcessor)
};
