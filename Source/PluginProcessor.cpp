#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

//==============================================================================
MeChoirProcessor::MeChoirProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "MeChoirParams", createParameterLayout())
{
}

MeChoirProcessor::~MeChoirProcessor() = default;

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeChoirProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.push_back(std::make_unique<juce::AudioParameterFloat>("mix", "Mix", 0.0f, 1.0f, 0.8f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("voices", "Voices", 1.0f, 6.0f, 3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("detune", "Detune", 0.0f, 30.0f, 8.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("rate", "Rate", 0.05f, 5.0f, 0.6f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("depth", "Depth", 0.0f, 1.0f, 0.4f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("reverb", "Reverb", 0.0f, 1.0f, 0.15f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("input", "Input", -60.0f, 12.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("output", "Output", -60.0f, 12.0f, 0.0f));
    return { params.begin(), params.end() };
}

//==============================================================================
const juce::String MeChoirProcessor::getName() const { return JucePlugin_Name; }
bool MeChoirProcessor::acceptsMidi() const { return false; }
bool MeChoirProcessor::producesMidi() const { return false; }
bool MeChoirProcessor::isMidiEffect() const { return false; }
double MeChoirProcessor::getTailLengthSeconds() const { return 2.5; }

int MeChoirProcessor::getNumPrograms() { return 1; }
int MeChoirProcessor::getCurrentProgram() { return 0; }
void MeChoirProcessor::setCurrentProgram(int index) { juce::ignoreUnused(index); }
const juce::String MeChoirProcessor::getProgramName(int index) { juce::ignoreUnused(index); return "Default"; }
void MeChoirProcessor::changeProgramName(int index, const juce::String& newName) { juce::ignoreUnused(index, newName); }

//==============================================================================
void MeChoirProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    currentSampleRate = sampleRate;

    for (int v = 0; v < maxChoirVoices; ++v)
        for (int ch = 0; ch < 2; ++ch)
            voices[(size_t) v][(size_t) ch].prepare(sampleRate, 60.0f,
                (float) v / (float) maxChoirVoices + (ch == 0 ? 0.0f : 0.13f));

    reverb.setSampleRate(sampleRate);
    juce::Reverb::Parameters reverbParams;
    reverbParams.roomSize = 0.62f;
    reverbParams.damping = 0.42f;
    reverbParams.wetLevel = 0.15f;
    reverbParams.dryLevel = 1.0f;
    reverbParams.width = 0.9f;
    reverbParams.freezeMode = 0.0f;
    reverb.setParameters(reverbParams);

    smoothMix = parameters.getRawParameterValue("mix")->load();
    smoothInputGain = juce::Decibels::decibelsToGain(parameters.getRawParameterValue("input")->load());
    smoothOutputGain = juce::Decibels::decibelsToGain(parameters.getRawParameterValue("output")->load());
}

void MeChoirProcessor::releaseResources()
{
    reverb.reset();
}

bool MeChoirProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;
    return output == layouts.getMainInputChannelSet();
}

//==============================================================================
void MeChoirProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int inputChannels = getTotalNumInputChannels();
    const int outputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int ch = inputChannels; ch < outputChannels; ++ch)
        buffer.clear(ch, 0, numSamples);

    const float targetMix = parameters.getRawParameterValue("mix")->load();
    const int activeVoices = juce::jlimit(1, maxChoirVoices,
        (int) std::round(parameters.getRawParameterValue("voices")->load()));
    const float detune = parameters.getRawParameterValue("detune")->load();
    const float rate = parameters.getRawParameterValue("rate")->load();
    const float depth = parameters.getRawParameterValue("depth")->load();
    const float reverbAmount = parameters.getRawParameterValue("reverb")->load();
    const float targetInputGain = juce::Decibels::decibelsToGain(
        parameters.getRawParameterValue("input")->load());
    const float targetOutputGain = juce::Decibels::decibelsToGain(
        parameters.getRawParameterValue("output")->load());

    auto reverbParams = reverb.getParameters();
    reverbParams.wetLevel = reverbAmount * 0.35f;
    reverb.setParameters(reverbParams);

    for (int ch = 0; ch < inputChannels; ++ch)
    {
        float* data = buffer.getWritePointer(ch);

        for (int sample = 0; sample < numSamples; ++sample)
        {
            // Short parameter ramps prevent zipper noise and clicks.
            smoothMix += (targetMix - smoothMix) * 0.0025f;
            smoothInputGain += (targetInputGain - smoothInputGain) * 0.0025f;
            smoothOutputGain += (targetOutputGain - smoothOutputGain) * 0.0025f;

            const float input = data[sample] * smoothInputGain;
            float choir = 0.0f;

            for (int v = 0; v < activeVoices; ++v)
            {
                // Staggered delay times and LFO phases create a wider, less mechanical
                // ensemble/choir effect. Each stereo channel has its own delay memory.
                const float voicePosition = (float) v - ((float) (activeVoices - 1) * 0.5f);
                const float baseDelayMs = 13.0f + (float) v * 2.1f
                    + voicePosition * detune * 0.035f;
                const float voiceRate = rate * (1.0f + (float) v * 0.035f);

                choir += voices[(size_t) v][(size_t) ch].process(
                    input, baseDelayMs, voiceRate, depth * 3.5f, currentSampleRate);
            }

            choir /= (float) activeVoices;
            const float effected = input * (1.0f - smoothMix) + choir * smoothMix;
            data[sample] = effected * smoothOutputGain;
        }
    }

    // Reverb is applied after the ensemble stage, preserving stereo separation.
    if (buffer.getNumChannels() >= 2)
        reverb.processStereo(buffer.getWritePointer(0), buffer.getWritePointer(1), numSamples);
    else if (buffer.getNumChannels() == 1)
        reverb.processMono(buffer.getWritePointer(0), numSamples);
}

//==============================================================================
bool MeChoirProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* MeChoirProcessor::createEditor()
{
    // The repository currently contains only a placeholder HTML page, not the
    // supplied V3 artwork. Use JUCE's parameter editor so every DSP parameter
    // is visible and automatable instead of showing a non-functional mock UI.
    return new juce::GenericAudioProcessorEditor(*this);
}

//==============================================================================
void MeChoirProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MeChoirProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xmlState));
}

//==============================================================================
void MeChoirProcessor::Voice::prepare(double sampleRate, float maxDelayMs, float phaseOffset)
{
    const int size = juce::jmax(2, (int) std::ceil(sampleRate * maxDelayMs / 1000.0) + 2);
    delayBuffer.assign((size_t) size, 0.0f);
    writePos = 0;
    lfoPhase = phaseOffset - std::floor(phaseOffset);
}

float MeChoirProcessor::Voice::process(float input, float baseDelayMs, float lfoRate,
                                       float modulationDepthMs, double sampleRate)
{
    if (delayBuffer.empty() || sampleRate <= 0.0)
        return input;

    lfoPhase += lfoRate / (float) sampleRate;
    lfoPhase -= std::floor(lfoPhase);

    const float lfo = std::sin(lfoPhase * juce::MathConstants<float>::twoPi);
    const float delayMs = juce::jlimit(2.0f, 55.0f,
        baseDelayMs + lfo * modulationDepthMs);
    const float delaySamples = delayMs * (float) sampleRate / 1000.0f;

    float readPosition = (float) writePos - delaySamples;
    const float bufferSize = (float) delayBuffer.size();
    while (readPosition < 0.0f)
        readPosition += bufferSize;

    const int index0 = juce::jlimit(0, (int) delayBuffer.size() - 1, (int) readPosition);
    const int index1 = (index0 + 1) % (int) delayBuffer.size();
    const float fraction = readPosition - (float) index0;
    const float output = delayBuffer[(size_t) index0] * (1.0f - fraction)
                       + delayBuffer[(size_t) index1] * fraction;

    delayBuffer[(size_t) writePos] = input;
    writePos = (writePos + 1) % (int) delayBuffer.size();
    return output;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeChoirProcessor();
}
