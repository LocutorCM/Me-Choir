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

void MeChoirProcessor::prepareToPlay(double sr,int block)
{
    sampleRateHz=sr; maxBlock=juce::jmax(1,block);
    for(auto& v:pitchVoices) v.prepare(juce::jmax(4096,(int)(sr*0.18)));
    wetBuffer.setSize(2,juce::jmax(maxBlock,8192));
    captureBuffer.setSize(2,(int)(sr * 30.0)); captureBuffer.clear();
    captureWrite.store(0); captureCount.store(0); formantPrevious.fill(0.0f);
    juce::dsp::Reverb::Parameters rp; rp.roomSize=0.55f; rp.damping=0.45f; rp.wetLevel=1.0f; rp.dryLevel=0.0f; rp.width=1.0f;
    reverb.setParameters(rp);
    juce::dsp::ProcessSpec spec{sr,(juce::uint32)maxBlock,2}; reverb.prepare(spec); reverb.reset();
}

bool MeChoirProcessor::isBusesLayoutSupported(const BusesLayout& l) const
{
    auto in=l.getMainInputChannelSet(), out=l.getMainOutputChannelSet();
    return (in==juce::AudioChannelSet::mono()||in==juce::AudioChannelSet::stereo()) && out==in;
}

void MeChoirProcessor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n=b.getNumSamples(), chans=getTotalNumInputChannels();
    for(int c=chans;c<getTotalNumOutputChannels();++c)b.clear(c,0,n);
    const bool bypass=param(parameters,"bypass")>0.5f;
    const float mainMix=param(parameters,"mainMix")*0.01f, mainVol=param(parameters,"mainVol")*0.01f;
    const float mainPan=param(parameters,"mainPan")*0.01f, choirMix=param(parameters,"choirMix")*0.01f;
    const float wet=param(parameters,"reverb")*0.01f, width=param(parameters,"width")*0.01f;
    const float delayMs=param(parameters,"choirDelay")*0.45f;
    const float formant=param(parameters,"formant");
    const int harmony=(int)param(parameters,"harmony"), note=(int)param(parameters,"note");
    const float octave=param(parameters,"octave");
    const float baseIntervals[6]={12,12,7,7,0,-12};
    const float thirdIntervals[6]={0,4,7,12,16,19};
    const float openIntervals[6]={12,7,0,-5,-12,-19};
    const float lowIntervals[6]={0,-5,-12,-19,-24,-31};
    const float noteSemis[7]={0,2,4,5,7,9,11};
    const float root=noteSemis[juce::jlimit(0,6,note)]+(octave-4.0f)*12.0f;
    // Calculate pitch ratios once per block, not once per sample (lower CPU cost).
    std::array<float,6> voiceRatios{};
    for(int v=0;v<6;++v)
    {
        float interval=baseIntervals[v];
        if(harmony==1) interval=0.0f;
        else if(harmony==2) interval=thirdIntervals[v];
        else if(harmony==3) interval=openIntervals[v];
        else if(harmony==4) interval=lowIntervals[v];
        voiceRatios[(size_t)v]=std::pow(2.0f,(interval+root)/12.0f);
    }
    juce::dsp::Reverb::Parameters rp=reverb.getParameters(); rp.roomSize=juce::jlimit(0.1f,0.95f,0.1f + param(parameters,"reverbTime")*0.0085f); rp.damping=0.35f; rp.wetLevel=1.0f; rp.dryLevel=0.0f; reverb.setParameters(rp);
    std::array<float,6> voiceLeft{},voiceRight{},voiceLevels{};
    std::array<bool,6> voiceEnabled{};
    for(int v=0;v<6;++v)
    {
        voiceEnabled[(size_t)v]=param(parameters,voiceId(v,"On").toRawUTF8())>=0.5f;
        voiceLevels[(size_t)v]=param(parameters,voiceId(v,"Vol").toRawUTF8())*0.002f;
        const float pan=clampPan(param(parameters,voiceId(v,"Pan").toRawUTF8())*0.01f*width);
        const float angle=(pan+1.0f)*pi*0.25f;
        voiceLeft[(size_t)v]=std::cos(angle);
        voiceRight[(size_t)v]=std::sin(angle);
    }
    const float dryGain=(param(parameters,"mainMute")>0.5f?0.0f:mainMix*mainVol);
    const float mainAngle=(clampPan(mainPan)+1.0f)*pi*0.25f;
    const float dryPanL=mainPan>0?std::cos(mainAngle)*1.4142f:1.0f;
    const float dryPanR=mainPan<0?std::sin(mainAngle)*1.4142f:1.0f;
    // Hosts may occasionally deliver a block larger than prepareToPlay's hint.
    // Never write past the preallocated scratch buffer on the real-time thread.
    const bool canProcessReverb = n <= wetBuffer.getNumSamples();
    const float effectiveWet = canProcessReverb ? wet : 0.0f;
    if(canProcessReverb)
    {
        wetBuffer.clear(0,0,n);
        wetBuffer.clear(1,0,n);
    }
    for(int s=0;s<n;++s)
    {
        const float l=b.getNumChannels()>0?b.getSample(0,s):0.0f;
        const float r=b.getNumChannels()>1?b.getSample(1,s):l;
        const float mono=0.5f*(l+r);
        float choirL=0,choirR=0;
        if(!bypass)
        {
            for(int v=0;v<6;++v)
            {
                if(!voiceEnabled[(size_t)v]) continue;
                // The selected note transposes the harmony reference; input tracking remains phase-coherent.
                const float shifted=pitchVoices[(size_t)v].process(mono,voiceRatios[(size_t)v],sampleRateHz,delayMs);
                const float brightness=(formant-50.0f)/50.0f*0.45f;
                const float shaped=shifted+(shifted-formantPrevious[(size_t)v])*brightness;
                formantPrevious[(size_t)v]=shifted;
                const float voice=shaped*voiceLevels[(size_t)v];
                choirL+=voice*voiceLeft[(size_t)v]; choirR+=voice*voiceRight[(size_t)v];
            }
        }
        const float dryL=l*dryGain*dryPanL;
        const float dryR=r*dryGain*dryPanR;
        const float cGain=bypass?0.0f:choirMix;
        if(canProcessReverb)
        {
            wetBuffer.setSample(0,s,choirL*cGain);
            wetBuffer.setSample(1,s,choirR*cGain);
        }
        b.setSample(0,s,dryL+choirL*cGain*(1.0f-effectiveWet));
        if(b.getNumChannels()>1)b.setSample(1,s,dryR+choirR*cGain*(1.0f-effectiveWet));
    }
    if(canProcessReverb && !bypass && effectiveWet>0.0001f && b.getNumChannels()>1)
    {
        juce::dsp::AudioBlock<float> wetBlock(wetBuffer);
        auto wetSubBlock = wetBlock.getSubBlock(0, (size_t)n);
        juce::dsp::ProcessContextReplacing<float> reverbContext(wetSubBlock);
        reverb.process(reverbContext);
        for(int s=0;s<n;++s){b.addSample(0,s,wetBuffer.getSample(0,s)*effectiveWet);b.addSample(1,s,wetBuffer.getSample(1,s)*effectiveWet);}
    }
    // Non-blocking capture of the processed output for the Export action.
    const juce::SpinLock::ScopedTryLockType captureTry(captureLock);
    if(captureTry.isLocked() && captureBuffer.getNumSamples()>0)
    {
        const int capacity=captureBuffer.getNumSamples();
        int write=captureWrite.load(std::memory_order_relaxed);
        int count=captureCount.load(std::memory_order_relaxed);
        for(int s=0;s<n;++s)
        {
            captureBuffer.setSample(0,write,b.getSample(0,s));
            captureBuffer.setSample(1,write,b.getNumChannels()>1?b.getSample(1,s):b.getSample(0,s));
            write=(write+1)%capacity;
            count=juce::jmin(capacity,count+1);
        }
        captureWrite.store(write,std::memory_order_release);
        captureCount.store(count,std::memory_order_release);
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

void MeChoirProcessor::PitchVoice::prepare(int size)
{
    ring.assign((size_t)size,0.0f);
    windowTable.resize(2048);
    for(size_t i=0;i<windowTable.size();++i)
    {
        const float p=(float)i/(float)(windowTable.size()-1);
        windowTable[i]=0.5f-0.5f*std::cos(2.0f*pi*p);
    }
    write=0;phase=0.0;
}
float MeChoirProcessor::PitchVoice::read(float delay) const
{
    if(ring.empty())return 0.0f;
    float pos=(float)write-delay;while(pos<0)pos+=(float)ring.size();while(pos>=(float)ring.size())pos-=(float)ring.size();
    int a=(int)pos,b=(a+1)%(int)ring.size();float f=pos-(float)a;
    return ring[(size_t)a]*(1.0f-f)+ring[(size_t)b]*f;
}
float MeChoirProcessor::PitchVoice::process(float input,float ratio,double sr,float extraDelayMs)
{
    if(ring.empty())return input;
    ring[(size_t)write]=input;write=(write+1)%(int)ring.size();
    const float window=(float)(sr*0.035), minDelay=(float)(sr*(0.012+extraDelayMs*0.001f));
    const float diff=std::abs(1.0f-ratio);
    if(diff<0.002f)return read(minDelay);
    phase+=diff/window;if(phase>=1.0)phase-=std::floor(phase);
    const float p1=(float)phase,p2=p1<0.5f?p1+0.5f:p1-0.5f;
    auto delayFor=[&](float p){return minDelay+(ratio>1.0f?(1.0f-p):p)*window;};
    const float tablePosition=p1*(float)(windowTable.size()-1);
    const size_t tableIndex=(size_t)tablePosition;
    const size_t nextIndex=juce::jmin(tableIndex+1,windowTable.size()-1);
    const float tableFraction=tablePosition-(float)tableIndex;
    const float w1=windowTable[tableIndex]+(windowTable[nextIndex]-windowTable[tableIndex])*tableFraction;
    const float w2=1.0f-w1;
    return read(delayFor(p1))*w1+read(delayFor(p2))*w2;
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new MeChoirProcessor();}