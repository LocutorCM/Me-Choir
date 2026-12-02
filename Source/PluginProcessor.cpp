#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
    constexpr float pi = 3.14159265358979323846f;
    float param(juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue(id)->load(); }
    juce::String voiceId(int i, const char* suffix) { return "v" + juce::String(i + 1) + suffix; }
    float clampPan(float p) { return juce::jlimit(-1.0f, 1.0f, p); }
}

MeChoirProcessor::MeChoirProcessor()
 : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                  .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
   parameters(*this, nullptr, "ECGospelChoir", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout MeChoirProcessor::createParameterLayout()
{
    using F = juce::AudioParameterFloat;
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto f=[&](const char* id,const char* name,float lo,float hi,float def){p.push_back(std::make_unique<F>(id,name,juce::NormalisableRange<float>(lo,hi),def));};
    auto b=[&](const juce::String& id,const juce::String& name,bool def){p.push_back(std::make_unique<B>(id,name,def));};
    f("mainMix","Mix Principal",0,100,80); f("mainVol","Vol Principal",0,100,85); f("mainPan","Pan Principal",-100,100,0);
    b("mainMute","Mute Principal",false);
    f("choirMix","Mix Coro",0,100,65); f("reverb","Reverb",0,100,45); f("reverbTime","Tiempo Reverb",0,100,36);
    f("choirDelay","Delay Coro",0,100,20); f("width","Ancho Stereo",0,100,80); f("formant","Brillo Formante",0,100,50); b("bypass","Bypass",false);
    p.push_back(std::make_unique<C>("note","Nota",juce::StringArray{"Do","Re","Mi","Fa","Sol","La","Si"},0));
    p.push_back(std::make_unique<F>("octave","Octava",juce::NormalisableRange<float>(2,6,1),4));
    p.push_back(std::make_unique<C>("harmony","Armonia",juce::StringArray{"Gospel","Unisono","Terceras","Abierto","Grave"},0));
    const float vols[6]={80,80,85,85,90,90}, pans[6]={-30,30,-45,45,-15,15};
    for(int i=0;i<6;++i){auto n=juce::String(i+1); f(("v"+n+"Vol").toRawUTF8(),("Voz "+n+" Vol").toRawUTF8(),0,100,vols[i]); f(("v"+n+"Pan").toRawUTF8(),("Voz "+n+" Pan").toRawUTF8(),-100,100,pans[i]); b("v"+n+"On","Voz "+n+" Activa",true);}
    return {p.begin(),p.end()};
}

void MeChoirProcessor::prepareToPlay(double sr, int block)
{
    sampleRateHz = sr;
    maxBlock = juce::jmax(64, block);

    monoScratch.assign((size_t)maxBlock, 0.0f);
    for (int voiceIndex = 0; voiceIndex < (int)pitchVoices.size(); ++voiceIndex)
        pitchVoices[(size_t)voiceIndex].prepare(maxBlock, sr, voiceIndex);

    dryDelaySamples = pitchVoices[0].latencySamples();
    dryDelayBuffer.setSize(2, juce::jmax(1, dryDelaySamples + 1));
    dryDelayBuffer.clear();
    dryDelayWrite = 0;
    setLatencySamples(dryDelaySamples);

    wetBuffer.setSize(2, juce::jmax(maxBlock, 8192));
    captureBuffer.setSize(2, (int)(sr * 30.0));
    captureBuffer.clear();
    captureWrite.store(0);
    captureCount.store(0);

    juce::dsp::Reverb::Parameters rp;
    rp.roomSize = 0.55f;
    rp.damping = 0.45f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    rp.width = 1.0f;
    reverb.setParameters(rp);
    juce::dsp::ProcessSpec spec{sr, (juce::uint32)maxBlock, 2};
    reverb.prepare(spec);
    reverb.reset();
}

bool MeChoirProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    auto in=l.getMainInputChannelSet(), out=l.getMainOutputChannelSet();
    return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo()) && out==in;
}

void MeChoirProcessor::processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = b.getNumSamples();
    const int channels = b.getNumChannels();
    const int inputChannels = getTotalNumInputChannels();

    for (int ch = inputChannels; ch < getTotalNumOutputChannels(); ++ch)
        b.clear(ch, 0, n);

    const bool bypass = param(parameters, "bypass") > 0.5f;
    const float mainMix = param(parameters, "mainMix") * 0.01f;
    const float mainVol = param(parameters, "mainVol") * 0.01f;
    const float mainPan = juce::jlimit(-1.0f, 1.0f, param(parameters, "mainPan") * 0.01f);
    const float choirMix = param(parameters, "choirMix") * 0.01f;
    const float wet = param(parameters, "reverb") * 0.01f;
    const float width = param(parameters, "width") * 0.01f;
    const float formantControl = (param(parameters, "formant") - 50.0f) / 50.0f;
    const int harmony = (int)param(parameters, "harmony");
    const int note = (int)param(parameters, "note");
    const float octave = param(parameters, "octave");

    const float baseIntervals[6] = {12, 12, 7, 7, 0, -12};
    const float thirdIntervals[6] = {0, 4, 7, 12, 16, 19};
    const float openIntervals[6] = {12, 7, 0, -5, -12, -19};
    const float lowIntervals[6] = {0, -5, -12, -19, -24, -31};
    const float noteSemitones[7] = {0, 2, 4, 5, 7, 9, 11};
    const float detuneCents[6] = {6.0f, -5.0f, 8.0f, -8.0f, 10.0f, -10.0f};
    const float formantProfiles[6] = {1.035f, 1.018f, 1.008f, 0.995f, 0.975f, 0.955f};
    const float root = noteSemitones[juce::jlimit(0, 6, note)]
                     + (octave - 4.0f) * 12.0f;

    const float mainAngle = (mainPan + 1.0f) * pi * 0.25f;
    const float dryPanL = std::cos(mainAngle) * 1.41421356f;
    const float dryPanR = std::sin(mainAngle) * 1.41421356f;
    const float dryGain = param(parameters, "mainMute") > 0.5f
                        ? 0.0f : mainMix * mainVol;

    juce::dsp::Reverb::Parameters rp = reverb.getParameters();
    rp.roomSize = juce::jlimit(0.1f, 0.95f,
        0.1f + param(parameters, "reverbTime") * 0.0085f);
    rp.damping = 0.35f;
    rp.wetLevel = 1.0f;
    rp.dryLevel = 0.0f;
    reverb.setParameters(rp);

    std::array<float, 6> voiceLeft{}, voiceRight{}, voiceLevels{};
    std::array<bool, 6> voiceEnabled{};
    for (int v = 0; v < 6; ++v)
    {
        voiceEnabled[(size_t)v] = param(parameters, voiceId(v, "On").toRawUTF8()) >= 0.5f;
        voiceLevels[(size_t)v] = param(parameters, voiceId(v, "Vol").toRawUTF8()) * 0.002f;
        const float pan = juce::jlimit(-1.0f, 1.0f,
            param(parameters, voiceId(v, "Pan").toRawUTF8()) * 0.01f * width);
        const float angle = (pan + 1.0f) * pi * 0.25f;
        voiceLeft[(size_t)v] = std::cos(angle);
        voiceRight[(size_t)v] = std::sin(angle);
    }

    const int dryCapacity = dryDelayBuffer.getNumSamples();
    const bool canProcessReverb = n <= wetBuffer.getNumSamples();

    for (int offset = 0; offset < n; offset += maxBlock)
    {
        const int count = juce::jmin(maxBlock, n - offset);

        // Feed a mono guide signal to six independent, formant-aware stretch engines.
        for (int i = 0; i < count; ++i)
        {
            const float left = channels > 0 ? b.getSample(0, offset + i) : 0.0f;
            const float right = channels > 1 ? b.getSample(1, offset + i) : left;
            monoScratch[(size_t)i] = 0.5f * (left + right);
        }

        if (!bypass)
        {
            for (int v = 0; v < 6; ++v)
            {
                if (!voiceEnabled[(size_t)v])
                    continue;

                float interval = baseIntervals[v];
                if (harmony == 1) interval = 0.0f;
                else if (harmony == 2) interval = thirdIntervals[v];
                else if (harmony == 3) interval = openIntervals[v];
                else if (harmony == 4) interval = lowIntervals[v];

                const float semitones = interval + root + detuneCents[v] * 0.01f;
                const float globalFormant = 1.0f + formantControl * 0.045f;
                const float individualFormant = juce::jlimit(0.88f, 1.12f,
                    globalFormant * formantProfiles[v]);
                // Each singer receives a distinct timing offset and a subtle,
                // independent pitch contour instead of a perfectly static copy.
                const float baseDelayMs[6] = { 0.0f, 8.0f, 14.0f, 21.0f, 29.0f, 36.0f };
                const float userDelayMs = param(parameters, "choirDelay") * 0.20f;
                pitchVoices[(size_t)v].processBlock(
                    monoScratch.data(), count, semitones, individualFormant,
                    baseDelayMs[v] + userDelayMs);
            }
        }

        if (canProcessReverb)
        {
            wetBuffer.clear(0, 0, count);
            wetBuffer.clear(1, 0, count);
        }

        for (int i = 0; i < count; ++i)
        {
            const int pos = offset + i;
            const float inputL = channels > 0 ? b.getSample(0, pos) : 0.0f;
            const float inputR = channels > 1 ? b.getSample(1, pos) : inputL;

            float dryL = inputL;
            float dryR = inputR;
            if (dryDelaySamples > 0 && dryCapacity > 1)
            {
                dryL = dryDelayBuffer.getSample(0, dryDelayWrite);
                dryR = dryDelayBuffer.getSample(1, dryDelayWrite);
                dryDelayBuffer.setSample(0, dryDelayWrite, inputL);
                dryDelayBuffer.setSample(1, dryDelayWrite, inputR);
                dryDelayWrite = (dryDelayWrite + 1) % dryCapacity;
            }

            float choirL = 0.0f, choirR = 0.0f;
            if (!bypass)
            {
                for (int v = 0; v < 6; ++v)
                {
                    if (!voiceEnabled[(size_t)v])
                        continue;
                    const float voice = pitchVoices[(size_t)v].output[(size_t)i]
                                      * voiceLevels[(size_t)v];
                    choirL += voice * voiceLeft[(size_t)v];
                    choirR += voice * voiceRight[(size_t)v];
                }
            }

            const float choirGain = bypass ? 0.0f : choirMix;
            if (canProcessReverb)
            {
                wetBuffer.setSample(0, i, choirL * choirGain);
                wetBuffer.setSample(1, i, choirR * choirGain);
            }

            b.setSample(0, pos, dryL * dryGain * dryPanL
                + choirL * choirGain * (1.0f - (canProcessReverb ? wet : 0.0f)));
            if (channels > 1)
                b.setSample(1, pos, dryR * dryGain * dryPanR
                    + choirR * choirGain * (1.0f - (canProcessReverb ? wet : 0.0f)));
        }

        if (canProcessReverb && !bypass && wet > 0.0001f && channels > 1)
        {
            juce::dsp::AudioBlock<float> wetBlock(wetBuffer);
            auto subBlock = wetBlock.getSubBlock(0, (size_t)count);
            juce::dsp::ProcessContextReplacing<float> context(subBlock);
            reverb.process(context);
            for (int i = 0; i < count; ++i)
            {
                b.addSample(0, offset + i, wetBuffer.getSample(0, i) * wet);
                b.addSample(1, offset + i, wetBuffer.getSample(1, i) * wet);
            }
        }
    }

    // Non-blocking capture of the processed output for WAV export.
    const juce::SpinLock::ScopedTryLockType captureTry(captureLock);
    if (captureTry.isLocked() && captureBuffer.getNumSamples() > 0)
    {
        const int capacity = captureBuffer.getNumSamples();
        int write = captureWrite.load(std::memory_order_relaxed);
        int stored = captureCount.load(std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
        {
            captureBuffer.setSample(0, write, b.getSample(0, i));
            captureBuffer.setSample(1, write,
                channels > 1 ? b.getSample(1, i) : b.getSample(0, i));
            write = (write + 1) % capacity;
            stored = juce::jmin(capacity, stored + 1);
        }
        captureWrite.store(write, std::memory_order_release);
        captureCount.store(stored, std::memory_order_release);
    }
}

void MeChoirProcessor::setUiParameter(const juce::String& id,float value)
{
    if(auto* p=parameters.getParameter(id)){p->beginChangeGesture();p->setValueNotifyingHost(p->convertTo0to1(value));p->endChangeGesture();}
}
void MeChoirProcessor::applyPreset(const juce::String& preset)
{
    if(preset=="gospel"){setUiParameter("choirMix",75);setUiParameter("reverb",55);for(int i=0;i<6;++i)setUiParameter(voiceId(i,"On"),1);}
    else if(preset=="suave"){setUiParameter("choirMix",40);setUiParameter("reverb",30);}
    else if(preset=="angel"){setUiParameter("choirMix",85);setUiParameter("reverb",80);setUiParameter("width",95);}
}
void MeChoirProcessor::setVoiceGroup(const juce::String& cmd)
{
    int solo=-1;
    if(cmd.startsWith("solo:")) solo=cmd.fromFirstOccurrenceOf("solo:",false,false).getIntValue();
    for(int i=0;i<6;++i){bool on=cmd=="allOn"||(cmd=="only3"&&i<3)||(cmd=="sopranos"&&i<2)||(cmd=="bajos"&&i>=4)||(solo>=0&&i==solo);setUiParameter(voiceId(i,"On"),on?1.0f:0.0f);}
}
void MeChoirProcessor::exportLastCapture()
{
    auto snapshot = std::make_shared<juce::AudioBuffer<float>>();
    int count = 0;
    {
        const juce::SpinLock::ScopedLockType lock(captureLock);
        count = captureCount.load(std::memory_order_acquire);
        if (count <= 0)
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,
                "Exportar pista con coro",
                "Todavía no hay audio procesado. Reproduce o graba la voz y vuelve a pulsar Exportar.");
            return;
        }

        snapshot->setSize(2, count, false, false, true);
        const int capacity = captureBuffer.getNumSamples();
        const int start = (captureWrite.load(std::memory_order_acquire) - count + capacity) % capacity;
        const int first = juce::jmin(count, capacity - start);
        for (int ch = 0; ch < 2; ++ch)
        {
            snapshot->copyFrom(ch, 0, captureBuffer, ch, start, first);
            if (first < count)
                snapshot->copyFrom(ch, first, captureBuffer, ch, 0, count - first);
        }
    }

    exportChooser = std::make_unique<juce::FileChooser>(
        "Guardar los últimos 30 segundos procesados",
        juce::File::getSpecialLocation(juce::File::userMusicDirectory)
            .getChildFile("EC Gospel Choir.wav"),
        "*.wav");

    const auto flags = juce::FileBrowserComponent::saveMode
                     | juce::FileBrowserComponent::canSelectFiles;
    exportChooser->launchAsync(flags, [this, snapshot, count](const juce::FileChooser& chooser)
    {
        auto file = chooser.getResult();
        if (file.getFullPathName().isEmpty())
            return;

        file = file.withFileExtension(".wav");
        juce::WavAudioFormat wav;
        auto stream = file.createOutputStream();
        if (!stream)
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Exportar", "No se pudo crear el archivo de destino.");
            return;
        }

        auto* outputStream = stream.release();
        std::unique_ptr<juce::AudioFormatWriter> writer(
            wav.createWriterFor(outputStream, sampleRateHz, 2, 24,
                                juce::StringPairArray{}, 0));
        if (!writer)
        {
            // JUCE takes ownership of the stream only when writer creation succeeds.
            delete outputStream;
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Exportar", "No se pudo crear el escritor WAV.");
            return;
        }
        if (!writer->writeFromAudioSampleBuffer(*snapshot, 0, count))
        {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                "Exportar", "No se pudo escribir el WAV.");
            return;
        }

        writer.reset(); // Finaliza y cierra el archivo WAV.
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::NoIcon,
            "Exportación completada",
            "Se guardaron " + juce::String(count) + " muestras procesadas en:\n"
                + file.getFullPathName());
    });
}

juce::AudioProcessorEditor* MeChoirProcessor::createEditor(){return new MeChoirEditor(*this);}
void MeChoirProcessor::getStateInformation(juce::MemoryBlock& dest){auto state=parameters.copyState();std::unique_ptr<juce::XmlElement> xml(state.createXml());copyXmlToBinary(*xml,dest);}
void MeChoirProcessor::setStateInformation(const void* data,int size){std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data,size));if(xml&&xml->hasTagName(parameters.state.getType()))parameters.replaceState(juce::ValueTree::fromXml(*xml));}

void MeChoirProcessor::PitchVoice::prepare(int blockSize, double sampleRate, int voiceIndex)
{
    // A slightly longer analysis window preserves vocal harmonics on modest shifts.
    const int analysisWindow = juce::jmax(1024, (int)(sampleRate * 0.060));
    const int interval = juce::jmax(128, (int)(sampleRate * 0.015));
    sampleRateHz = sampleRate;
    stretcher.configure(1, analysisWindow, interval, true);
    stretcher.setFormantBase((float)(180.0 / sampleRate));
    stretcher.reset();

    inputScratch.assign((size_t)blockSize, 0.0f);
    output.assign((size_t)blockSize, 0.0f);
    delayLine.assign((size_t)juce::jmax(1, (int)(sampleRate * 0.080)), 0.0f);
    delayWrite = 0;
    delaySamples = 0;

    // Deliberately restrained differences: avoid cartoon-like chorus detuning.
    constexpr float rates[6]  = { 4.65f, 5.10f, 4.82f, 5.28f, 4.48f, 5.02f };
    constexpr float depths[6] = { 1.4f, 2.4f, 1.8f, 2.8f, 2.0f, 3.0f };
    constexpr float drift[6]  = { 0.13f, 0.17f, 0.11f, 0.19f, 0.15f, 0.21f };
    const auto index = (size_t)juce::jlimit(0, 5, voiceIndex);
    vibratoRate = rates[index];
    vibratoDepthCents = depths[index];
    driftRate = drift[index];
    vibratoPhase = index * 1.0471975512;
    driftPhase = index * 2.3999632297;
}

void MeChoirProcessor::PitchVoice::processBlock(const float* input, int samples,
                                                 float semitones, float formantFactor,
                                                 float delayMs)
{
    if (samples <= 0 || inputScratch.size() < (size_t)samples
        || output.size() < (size_t)samples || delayLine.empty())
        return;

    const int capacity = (int)delayLine.size();
    const int requestedDelay = juce::jlimit(0, capacity - 1,
        (int)std::round((double)delayMs * 0.001 * sampleRateHz));
    delaySamples = requestedDelay;

    for (int i = 0; i < samples; ++i)
    {
        const float x = input[i];
        if (delaySamples == 0)
        {
            inputScratch[(size_t)i] = x;
        }
        else
        {
            const int read = (delayWrite - delaySamples + capacity) % capacity;
            inputScratch[(size_t)i] = delayLine[(size_t)read];
        }

        delayLine[(size_t)delayWrite] = x;
        delayWrite = (delayWrite + 1) % capacity;
    }

    // Slowly-moving independent pitch contours imitate small singer-to-singer
    // intonation differences without introducing audible random modulation.
    const double midPhase = vibratoPhase
        + juce::MathConstants<double>::twoPi * vibratoRate
          * ((double)samples / sampleRateHz) * 0.5;
    const double midDrift = driftPhase
        + juce::MathConstants<double>::twoPi * driftRate
          * ((double)samples / sampleRateHz) * 0.5;
    const float humanCents = (float)(std::sin(midPhase) * vibratoDepthCents
                                  + std::sin(midDrift) * 1.15);
    vibratoPhase = std::fmod(vibratoPhase
        + juce::MathConstants<double>::twoPi * vibratoRate
          * ((double)samples / sampleRateHz),
        juce::MathConstants<double>::twoPi);
    driftPhase = std::fmod(driftPhase
        + juce::MathConstants<double>::twoPi * driftRate
          * ((double)samples / sampleRateHz),
        juce::MathConstants<double>::twoPi);

    stretcher.setTransposeSemitones(semitones + humanCents * 0.01f, 0.18f);
    stretcher.setFormantFactor(formantFactor, true);

    float* inputChannels[1] = { inputScratch.data() };
    float* outputChannels[1] = { output.data() };
    stretcher.process(inputChannels, samples, outputChannels, samples);
}

int MeChoirProcessor::PitchVoice::latencySamples() const
{
    return stretcher.inputLatency() + stretcher.outputLatency();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new MeChoirProcessor();}