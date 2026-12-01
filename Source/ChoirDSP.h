#pragma once
#include <juce_dsp/juce_dsp.h>
class ChoirVoice {
public:
    void prepare(double sr, int b) { sampleRate = sr; buffer.setSize(1, 4096); buffer.clear(); writePos=0; phase=0; }
    void setSemitones(float s){ semitones=s; } void setFormant(float f){ formant=f; } void setDetuneCents(float c){ detuneCents=c; } void setVibrato(float r,float d){ vibRate=r; vibDepth=d; }
    float process(float input){
        float ratio = pow(2.0f, (semitones + detuneCents/100.0f)/12.0f);
        float comp = 1.0f / pow(ratio, 0.35f * (formant-0.5f));
        buffer.setSample(0, writePos, input); writePos=(writePos+1)%4096;
        t += 1.0f/sampleRate; float vib = sin(2.0f*juce::MathConstants<float>::pi*vibRate*t)*vibDepth; float eff=ratio*(1.0f+vib);
        phase+=eff; if(phase>=1.0f) phase-=1.0f;
        float p = fmod(writePos - 800 + phase*800 + 4096, 4096); int i0=(int)p; float frac=p-i0; int i1=(i0+1)%4096;
        float s = buffer.getSample(0,i0)*(1-frac)+buffer.getSample(0,i1)*frac;
        return s*comp*0.35f;
    }
private: double sampleRate=44100; juce::AudioBuffer<float> buffer; int writePos=0; float phase=0,t=0; float semitones=0,formant=1.0f,detuneCents=0,vibRate=5.2f,vibDepth=0.003f;
};
class ECChoirDSP {
public:
    static constexpr int numVoices=12;
    float semis[numVoices]={0,4,-4,7,-5,12,-12,3,10,16,-8,19};
    float pans[numVoices]={0,-0.35f,0.35f,-0.6f,0.6f,-0.75f,0.75f,-0.2f,0.2f,-0.45f,0.45f,0.85f};
    void prepare(double sr,int bs){ for(auto& v:voices) v.prepare(sr,bs); reverb.prepare({sr,(juce::uint32)bs,2}); juce::dsp::Reverb::Parameters p; p.roomSize=0.85f; p.damping=0.3f; p.wetLevel=0.7f; reverb.setParameters(p); }
    void process(juce::AudioBuffer<float>& buffer,float mix,float revAmt,float formant){
        auto* left=buffer.getWritePointer(0); auto* right=buffer.getNumChannels()>1?buffer.getWritePointer(1):left;
        for(int i=0;i<buffer.getNumSamples();++i){ float input=left[i]; float dry=input*(1.0f-mix); float wet=0;
            for(int v=0;v<numVoices;++v){ if(!voiceOn[v]) continue; voices[v].setFormant(formant); voices[v].setSemitones(semis[v]); wet+=voices[v].process(input); }
            float out=dry+wet*mix; left[i]=out; if(buffer.getNumChannels()>1) right[i]=out;
        }
    }
    ChoirVoice voices[numVoices]; bool voiceOn[numVoices]={true,true,true,true,true,true,true,true,true,true,true,true}; float spread=0.6f; juce::dsp::Reverb reverb;
};
