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

MeChoirProcessor::~MeChoirProcessor()
{
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeChoirProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>("mix", "Mix", 0.0f, 1.0f, 0.8f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("voices", "Voices", 1.0f, 6.0f, 3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("detune", "Detune", 0.0f, 30.0f, 8.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("rate", "Rate", 0.05f, 5.0f, 0.6f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("depth", "Depth", 0.0f, 1.0f, 0.4f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("input", "Input", -60.0f, 12.0f, 0.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>("output", "Output", -60.0f, 12.0f, 0.0f));

    return { params.begin(), params.end() };
}

//==============================================================================
const juce::String MeChoirProcessor::getName() const
{
    return JucePlugin_Name;
}

bool MeChoirProcessor::acceptsMidi() const
{
    return false;
}

bool MeChoirProcessor::producesMidi() const
{
    return false;
}

bool MeChoirProcessor::isMidiEffect() const
{
    return false;
}

double MeChoirProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

//==============================================================================
// Programs - CORREGIDO
int MeChoirProcessor::getNumPrograms()
{
    return 1;
}

int MeChoirProcessor::getCurrentProgram()
{
    return 0;
}

void MeChoirProcessor::setCurrentProgram(int index)
{
    juce::ignoreUnused(index);
}

const juce::String MeChoirProcessor::getProgramName(int index)
{
    juce::ignoreUnused(index);
    return "Default";
}

void MeChoirProcessor::changeProgramName(int index, const juce::String& newName)
{
    juce::ignoreUnused(index, newName);
}

//==============================================================================
void MeChoirProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused(samplesPerBlock);
    currentSampleRate = sampleRate;
    for (auto& v : voices)
    {
        v.prepare(sampleRate, 50.0f);
        v.lfoPhase = juce::Random::getSystemRandom().nextFloat();
    }
    smoothMix = 0.8f;
}

void MeChoirProcessor::releaseResources()
{
}

bool MeChoirProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;

    return true;
}

void MeChoirProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    auto totalInputChannels = getTotalNumInputChannels();
    auto totalOutputChannels = getTotalNumOutputChannels();

    for (auto i = totalInputChannels; i < totalOutputChannels; ++i)
        buffer.clear(i, 0, buffer.getNumSamples());

    float mix = parameters.getRawParameterValue("mix")->load();
    float detune = parameters.getRawParameterValue("detune")->load();
    float rate = parameters.getRawParameterValue("rate")->load();
    float depth = parameters.getRawParameterValue("depth")->load();
    float inputGain = juce::Decibels::decibelsToGain(parameters.getRawParameterValue("input")->load());
    float outputGain = juce::Decibels::decibelsToGain(parameters.getRawParameterValue("output")->load());

    // Smoothing del Mix para no hacer click
    for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
    {
        smoothMix += (mix - smoothMix) * 0.001f;

        for (int channel = 0; channel < totalInputChannels; ++channel)
        {
            float* channelData = buffer.getWritePointer(channel);
            float in = channelData[sample] * inputGain;

            // Voz original
            float wet = in * 0.5f;

            // 3 voces de coro
            for (int v = 0; v < 3; ++v)
            {
                float detuneOffset = (v - 1) * detune * 0.1f; // -1, 0, +1
                float delayMs = 15.0f + detuneOffset;
                wet += voices[v].process(in, delayMs, rate * (1.0f + v * 0.23f), depth, currentSampleRate) * 0.35f;
            }

            float out = in * (1.0f - smoothMix) + wet * smoothMix;
            channelData[sample] = out * outputGain;
        }
    }
}

//==============================================================================
bool MeChoirProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* MeChoirProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor(*this);
}

//==============================================================================
// State - CORREGIDO
void MeChoirProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void MeChoirProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr)
    {
        if (xmlState->hasTagName(parameters.state.getType()))
            parameters.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

//==============================================================================
void MeChoirProcessor::Voice::prepare(double sr, float maxDelayMs)
{
    int size = (int) (sr * maxDelayMs / 1000.0f) + 1024;
    delayBuffer.assign(size, 0.0f);
    writePos = 0;
    lfoPhase = 0.0f;
}

float MeChoirProcessor::Voice::process(float input, float delayMs, float lfoRate, float lfoDepth, double sr)
{
    if (delayBuffer.empty())
        return input;

    // LFO
    lfoPhase += (float) (lfoRate / sr);
    if (lfoPhase >= 1.0f)
        lfoPhase -= 1.0f;
    float lfo = std::sin(lfoPhase * 2.0f * 3.14159265f) * lfoDepth * 2.0f;

    float totalDelayMs = juce::jlimit(0.5f, 45.0f, delayMs + lfo);
    float delaySamples = (float) (totalDelayMs * sr / 1000.0f);

    float readPos = (float) writePos - delaySamples;
    while (readPos < 0)
        readPos += (float) delayBuffer.size();

    int idx0 = (int) readPos;
    int idx1 = (idx0 + 1) % (int) delayBuffer.size();
    float frac = readPos - (float) idx0;
    float out = delayBuffer[idx0] * (1.0f - frac) + delayBuffer[idx1] * frac;

    delayBuffer[writePos] = input;
    writePos = (writePos + 1) % (int) delayBuffer.size();

    return out;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeChoirProcessor();
}
