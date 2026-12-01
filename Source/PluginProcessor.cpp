#include "PluginProcessor.h"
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
            voices[(size_t) v][(size_t) ch].prepare(sampleRate, 28.0f,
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

    // The interval set mirrors the harmony voicings already present in ChoirDSP.h.
    static constexpr std::array<float, maxChoirVoices> intervals
        { 4.0f, -4.0f, 7.0f, -5.0f, 12.0f, -12.0f };
    static constexpr std::array<float, maxChoirVoices> pan
        { -0.65f, 0.65f, -0.35f, 0.35f, -0.85f, 0.85f };

    auto reverbParams = reverb.getParameters();
    reverbParams.wetLevel = reverbAmount * 0.4f;
    reverb.setParameters(reverbParams);

    auto* left = buffer.getWritePointer(0);
    auto* right = outputChannels > 1 ? buffer.getWritePointer(1) : left;

    for (int sample = 0; sample < numSamples; ++sample)
    {
        const float inputL = left[sample] * smoothInputGain;
        const float inputR = inputChannels > 1 ? right[sample] * smoothInputGain : inputL;

        smoothMix += (targetMix - smoothMix) * 0.0025f;
        smoothInputGain += (targetInputGain - smoothInputGain) * 0.0025f;
        smoothOutputGain += (targetOutputGain - smoothOutputGain) * 0.0025f;

        float wetL = 0.0f;
        float wetR = 0.0f;

        for (int v = 0; v < activeVoices; ++v)
        {
            const float voiceDetune = ((v % 2) == 0 ? -1.0f : 1.0f)
                * detune * (0.45f + 0.08f * (float) v);
            const float voiceL = voices[(size_t) v][0].process(
                inputL, intervals[(size_t) v], voiceDetune - 1.5f,
                rate, depth, currentSampleRate);
            const float voiceR = voices[(size_t) v][1].process(
                inputR, intervals[(size_t) v], voiceDetune + 1.5f,
                rate, depth, currentSampleRate);

            const float p = pan[(size_t) v];
            wetL += voiceL * (p > 0.0f ? 1.0f - p * 0.38f : 1.0f);
            wetR += voiceR * (p < 0.0f ? 1.0f + p * 0.38f : 1.0f);
        }

        const float normaliser = 1.0f / (float) activeVoices;
        const float dryL = inputL * (1.0f - smoothMix);
        const float dryR = inputR * (1.0f - smoothMix);
        left[sample] = (dryL + wetL * normaliser * smoothMix) * smoothOutputGain;
        if (outputChannels > 1)
            right[sample] = (dryR + wetR * normaliser * smoothMix) * smoothOutputGain;
    }

    if (outputChannels > 1)
        reverb.processStereo(left, right, numSamples);
    else
        reverb.processMono(left, numSamples);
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
void MeChoirProcessor::Voice::prepare(double sampleRate, float bufferMs, float phaseOffset)
{
    const int size = juce::jmax(4, (int) std::ceil(sampleRate * bufferMs / 1000.0) + 4);
    delayBuffer.assign((size_t) size, 0.0f);
    writePos = 0;
    grainPhase = phaseOffset - std::floor(phaseOffset);
    lfoPhase = phaseOffset - std::floor(phaseOffset);
}

float MeChoirProcessor::Voice::readInterpolated(float delaySamples) const
{
    const float size = (float) delayBuffer.size();
    float position = (float) writePos - delaySamples;
    while (position < 0.0f)
        position += size;
    while (position >= size)
        position -= size;

    const int index0 = (int) position;
    const int index1 = (index0 + 1) % (int) delayBuffer.size();
    const float fraction = position - (float) index0;
    return delayBuffer[(size_t) index0] * (1.0f - fraction)
         + delayBuffer[(size_t) index1] * fraction;
}

float MeChoirProcessor::Voice::process(float input, float semitones, float detuneCents,
                                       float vibratoRate, float vibratoDepth, double sampleRate)
{
    if (delayBuffer.empty() || sampleRate <= 0.0)
        return input;

    delayBuffer[(size_t) writePos] = input;

    lfoPhase += vibratoRate / (float) sampleRate;
    lfoPhase -= std::floor(lfoPhase);
    const float vibratoCents = std::sin(lfoPhase * juce::MathConstants<float>::twoPi)
        * vibratoDepth * 18.0f;
    const float ratio = std::pow(2.0f, (semitones + detuneCents + vibratoCents) / 1200.0f);

    // Short grain/delay windows reduce the effect's monitoring delay.
    // The trade-off is slightly more audible pitch-shift texture on extreme intervals.
    constexpr float minDelayMs = 3.0f;
    constexpr float grainWindowMs = 18.0f;
    const float windowSamples = (float) (sampleRate * grainWindowMs / 1000.0);
    const float minDelaySamples = (float) (sampleRate * minDelayMs / 1000.0);
    const float phaseAdvance = std::abs(1.0f - ratio) / juce::jmax(1.0f, windowSamples);

    grainPhase += phaseAdvance;
    grainPhase -= std::floor(grainPhase);

    const auto readGrain = [&](float phase) {
        const float sweep = ratio >= 1.0f ? (1.0f - phase) : phase;
        return readInterpolated(minDelaySamples + sweep * windowSamples);
    };

    float phase2 = grainPhase + 0.5f;
    if (phase2 >= 1.0f)
        phase2 -= 1.0f;

    const float weight1 = 0.5f - 0.5f * std::cos(
        grainPhase * juce::MathConstants<float>::twoPi);
    const float pitched = readGrain(grainPhase) * weight1
                        + readGrain(phase2) * (1.0f - weight1);

    writePos = (writePos + 1) % (int) delayBuffer.size();
    return pitched;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeChoirProcessor();
}
