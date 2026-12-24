#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;

// page: 0 dubstep, 1 drive, 2 delay, 3 psych, -1 always visible
struct P { const char* id; const char* name; int page; float def; const char* choices; };
static const P ps[]={
 {"drop","DROP",-1,0.6f,nullptr},{"out","Volume",-1,0.7f,nullptr},
 {"dub","Dubstep",0,1,"Off|On"},{"rate","Wobble speed",0,3,"1/1|1/2|1/4|1/8|1/8 T|1/16"},{"depth","Wobble depth",0,0.8f,nullptr},
 {"growl","Growl (vowel)",0,0.5f,nullptr},{"sub","Sub bass",0,0.6f,nullptr},{"oct","Octave down",0,0.5f,nullptr},{"crush","Bit crush",0,0.1f,nullptr},{"stut","Stutter",0,0,"Off|1/8|1/16|1/32"},
 {"dtype","Distortion type",1,0,"Off|Overdrive|Fuzz|Metal|Wavefolder|Octave Fuzz"},{"drive","Drive",1,0.5f,nullptr},{"tone","Tone",1,0.6f,nullptr},
 {"ltype","Delay type",2,0,"Off|Digital|Tape|Ping-Pong|Reverse"},{"ltime","Delay time",2,2,"1/2|1/4|1/8 dot|1/8|1/16"},{"fb","Repeats",2,0.4f,nullptr},{"lmix","Delay mix",2,0.35f,nullptr},
 {"phaser","Phaser",3,0,nullptr},{"flanger","Flanger",3,0,nullptr},{"chorus","Chorus",3,0,nullptr},{"trem","Tremolo",3,0,nullptr},{"ring","Alien ring",3,0,nullptr},{"space","Space",3,0.1f,nullptr}};
constexpr int NP=(int)(sizeof(ps)/sizeof(P));
static const char* presetNames[]={"DROP","GROWL","SUB","ROBOT","METAL","SPACE TRIP"};

class WobbleAxe : public AudioProcessor {
public:
 AudioProcessorValueTreeState params; std::atomic<float> lfoView{0}, noteHz{0};
 WobbleAxe(): AudioProcessor(BusesProperties().withInput("In",AudioChannelSet::stereo()).withOutput("Out",AudioChannelSet::stereo())), params(*this,nullptr,"P",layout()) {
  for(int i=0;i<NP;++i) raw[i]=params.getRawParameterValue(ps[i].id); }
 static AudioProcessorValueTreeState::ParameterLayout layout(){ AudioProcessorValueTreeState::ParameterLayout l;
  for(auto& p:ps){ if(p.choices) l.add(std::make_unique<AudioParameterChoice>(ParameterID{p.id,1},p.name,StringArray::fromTokens(p.choices,"|",""),(int)p.def));
    else l.add(std::make_unique<AudioParameterFloat>(ParameterID{p.id,1},p.name,0.0f,1.0f,p.def)); } return l; }
 float v(const char* id) const { for(int i=0;i<NP;++i) if(std::strcmp(ps[i].id,id)==0) return raw[i]->load(); return 0; }
 void set(const char* id,float x){ auto* q=params.getParameter(id); q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(x)); q->endChangeGesture(); }
 void preset(int n){ for(auto& p:ps) if(String(p.id)!="out") set(p.id,p.def);
  auto s=[this](std::initializer_list<std::pair<const char*,float>> l){ for(auto& x:l) set(x.first,x.second); };
  if(n==0) s({{"drop",0.85f},{"rate",3},{"depth",1},{"sub",0.8f}});
  if(n==1) s({{"growl",1},{"rate",4},{"crush",0.25f},{"drop",0.9f}});
  if(n==2) s({{"sub",1},{"oct",0.8f},{"growl",0},{"depth",0.4f},{"rate",2},{"drop",0.35f}});
  if(n==3) s({{"crush",0.6f},{"stut",2},{"ring",0.35f},{"growl",0.8f},{"rate",5}});
  if(n==4) s({{"dub",0},{"dtype",3},{"drive",0.75f},{"space",0.15f}});
  if(n==5) s({{"dub",0},{"dtype",1},{"drive",0.3f},{"ltype",3},{"lmix",0.45f},{"fb",0.6f},{"phaser",0.6f},{"chorus",0.4f},{"space",0.6f}}); }

 void prepareToPlay(double r,int block) override { sr=r; dsp::ProcessSpec sp{r,(uint32)jmax(block,8192),2};
  wob.prepare(sp); wob.setType(dsp::StateVariableTPTFilterType::lowpass); f1.prepare(sp); f1.setType(dsp::StateVariableTPTFilterType::bandpass); f2.prepare(sp); f2.setType(dsp::StateVariableTPTFilterType::bandpass);
  tone.prepare(sp); tone.setType(dsp::StateVariableTPTFilterType::lowpass); track.prepare(sp); track.setType(dsp::StateVariableTPTFilterType::lowpass); track.setCutoffFrequency(350); track.setResonance(0.7f);
  wob.reset(); f1.reset(); f2.reset(); tone.reset(); track.reset(); ph.prepare(sp); fl.prepare(sp); ch.prepare(sp); ph.reset(); fl.reset(); ch.reset();
  ring.setSize(2,(int)(sr*4)); ring.clear(); wp=0; rev=0; env=0; gate=0; verb.setSampleRate(r); verb.reset(); beat=0; subPh=modPh=0; since=0; freq=0; high=false; flip=1; }
 void releaseResources() override {}
 bool isBusesLayoutSupported(const BusesLayout& b) const override { auto i=b.getMainInputChannelSet();
  return b.getMainOutputChannelSet()==AudioChannelSet::stereo() && (i==AudioChannelSet::stereo()||i==AudioChannelSet::mono()); }

 void processBlock(AudioBuffer<float>& buf,MidiBuffer&) override {
  ScopedNoDenormals nd; const int n=buf.getNumSamples(); if(getTotalNumInputChannels()==1) buf.copyFrom(1,0,buf,0,0,n);
  double bpm=140; if(auto* h=getPlayHead()) if(auto p=h->getPosition()){ bpm=p->getBpm().orFallback(140.0); if(p->getIsPlaying()) beat=p->getPpqPosition().orFallback(beat); }
  const double step=bpm/60.0/sr;
  const float drop=v("drop"), depth=v("depth"), growl=v("growl"), sub=v("sub"), oct=v("oct"), crush=v("crush"), drive=v("drive"), trem=v("trem"), rm=v("ring"), fb=v("fb")*0.85f, lmix=v("lmix"), vol=v("out")*1.4f;
  const bool dub=v("dub")>0.5f; const int dtype=(int)v("dtype"), ltype=(int)v("ltype"), stut=(int)v("stut");
  const double rates[]={0.25,0.5,1,2,3,4}, times[]={2,1,0.75,0.5,0.25}; const double rate=rates[jlimit(0,5,(int)v("rate"))];
  const int dlen=jlimit(1,ring.getNumSamples()/2-1,(int)(times[jlimit(0,4,(int)v("ltime"))]*60.0/bpm*sr));
  tone.setCutoffFrequency(700.0f*std::pow(16.0f,v("tone")));
  const float vow[5][2]={{800,1150},{450,800},{325,700},{400,1700},{270,2300}};
  auto* L=buf.getWritePointer(0); auto* R=buf.getWritePointer(1); float lfo=0;
  for(int i=0;i<n;++i){ beat+=step; float x=0.5f*(L[i]+R[i]); float l=L[i], r=R[i];
   const float a=std::abs(x); env+=(a-env)*(a>env? 0.01f:0.0008f); gate+=((env>0.006f? 1.0f:0.0f)-gate)*0.002f;
   // высота ноты: переходы через ноль отфильтрованного сигнала
   const float t=track.processSample(0,x); ++since;
   if(!high && t>env*0.3f){ high=true; const float f=(float)(sr/since); if(f>60 && f<700 && env>0.006f){ freq= (freq<1 || std::abs(f-freq)>freq*0.06f)? f : freq+(f-freq)*0.3f; flip=-flip; } since=0; }
   else if(high && t<-env*0.3f) high=false;
   if(dub){ lfo=0.5f-0.5f*(float)std::cos(MathConstants<double>::twoPi*beat*rate);
     subPh+=freq*0.5/sr; subPh-=std::floor(subPh);
     const float s=(float)std::sin(MathConstants<double>::twoPi*subPh)*jmin(0.6f,env*3.0f)*gate;
     float y=std::tanh((x*3.0f+t*flip*oct*5.0f+s*sub*1.5f)*(2.0f+drop*14.0f))*gate*0.5f;
     if((i&15)==0){ wob.setCutoffFrequency(90.0f*std::pow(55.0f,lfo*depth+(1-depth)*0.6f)); wob.setResonance(1.2f+drop*4.0f);
       const float pos=lfo*3.99f; const int k=(int)pos; const float fr=pos-k;
       f1.setCutoffFrequency(vow[k][0]+(vow[k+1][0]-vow[k][0])*fr); f2.setCutoffFrequency(vow[k][1]+(vow[k+1][1]-vow[k][1])*fr); f1.setResonance(6); f2.setResonance(8); }
     float w=wob.processSample(0,y); const float vo=f1.processSample(0,y)*0.5f+f2.processSample(0,y)*0.35f; w+=(vo-w)*growl*0.8f;
     if(crush>0.01f){ if(--hold<=0){ const float q=std::pow(2.0f,12.0f-crush*9.0f); held=std::round(w*q)/q; hold=1+(int)(crush*14); } w=held; }
     w=std::tanh(w*(1.0f+drop*2.0f))*0.6f+s*sub*0.7f; l=r=w; }
   if(dtype>0){ auto dist=[&](float in){ const float g=in*(1.0f+drive*40.0f); float o=0;
       if(dtype==1) o=std::tanh(g*0.6f); else if(dtype==2) o=jlimit(-0.7f,0.5f,g); else if(dtype==3) o=std::tanh(3.0f*std::tanh(g*2.0f));
       else if(dtype==4) o=std::sin(g*0.8f); else o=std::tanh(std::abs(g)*1.5f)-0.4f; return o*0.4f; };
     l=tone.processSample(0,dist(l)); r=tone.processSample(1,dist(r)); }
   if(rm>0.01f){ modPh+=(80.0+rm*500.0)/sr; modPh-=std::floor(modPh); const float m=(float)std::sin(MathConstants<double>::twoPi*modPh); l+=(l*m-l)*rm; r+=(r*m-r)*rm; }
   if(stut>0){ const double d=beat*(stut==1?2:stut==2?4:8); const float g=(d-std::floor(d))<0.55? 1.0f:0.0f; sg+=(g-sg)*0.02f; l*=sg; r*=sg; }
   if(trem>0.01f){ const float m=1-trem*(0.5f-0.5f*(float)std::cos(MathConstants<double>::twoPi*beat*2)); l*=m; r*=m; }
   L[i]=l; R[i]=r; }
  lfoView=lfo; noteHz=gate>0.5f? freq:0.0f;
  dsp::AudioBlock<float> blk(buf); dsp::ProcessContextReplacing<float> cx(blk);
  auto mod=[&](auto& fx,float amt,float rateHz,float fdb){ if(amt<0.01f) return; fx.setRate(rateHz); fx.setDepth(0.3f+amt*0.6f); fx.setFeedback(fdb); fx.setMix(jmin(0.7f,amt)); fx.process(cx); };
  ph.setCentreFrequency(900); mod(ph,v("phaser"),0.4f,0.6f); fl.setCentreDelay(2); mod(fl,v("flanger"),0.25f,0.7f); ch.setCentreDelay(12); mod(ch,v("chorus"),1.1f,0.0f);
  const int N=ring.getNumSamples();
  if(ltype>0) for(int i=0;i<n;++i){ float in[2]={L[i],R[i]}, d[2];
     if(ltype==4){ rev=(rev+1)%dlen; const float win=std::sin(MathConstants<float>::pi*rev/dlen); for(int c=0;c<2;++c) d[c]=ring.getSample(c,(wp-2*rev-1+2*N)%N)*win; }
     else for(int c=0;c<2;++c) d[c]=ring.getSample(c,(wp-dlen+N)%N);
     for(int c=0;c<2;++c){ float back=ltype==3? d[1-c] : d[c]; if(ltype==2){ lp[c]+=(back-lp[c])*0.25f; back=std::tanh(lp[c]*1.3f); }
       const float feed=ltype==3? (c==0? 0.5f*(in[0]+in[1]) : 0.0f) : in[c]; ring.setSample(c,wp,feed+back*fb); }
     L[i]=in[0]+d[0]*lmix; R[i]=in[1]+d[1]*lmix; wp=(wp+1)%N; }
  const float space=v("space"); Reverb::Parameters rp; rp.roomSize=0.5f+space*0.45f; rp.wetLevel=space*0.5f; rp.dryLevel=1-space*0.3f; verb.setParameters(rp); if(space>0.01f) verb.processStereo(L,R,n);
  for(int i=0;i<n;++i){ L[i]=0.95f*std::tanh(L[i]*vol); R[i]=0.95f*std::tanh(R[i]*vol); } }

 AudioProcessorEditor* createEditor() override; bool hasEditor() const override {return true;}
 const String getName() const override {return "WobbleAxe";} bool acceptsMidi() const override {return false;} bool producesMidi() const override {return false;}
 double getTailLengthSeconds() const override {return 4;} int getNumPrograms() override {return 1;} int getCurrentProgram() override {return 0;}
 void setCurrentProgram(int) override {} const String getProgramName(int) override {return {};} void changeProgramName(int,const String&) override {}
 void getStateInformation(MemoryBlock& m) override { if(auto x=params.copyState().createXml()) copyXmlToBinary(*x,m); }
 void setStateInformation(const void* d,int z) override { if(auto x=getXmlFromBinary(d,z)) params.replaceState(ValueTree::fromXml(*x)); }
private:
 std::atomic<float>* raw[NP]; double sr=44100, beat=0, subPh=0, modPh=0; int since=0, wp=0, rev=0, hold=0; float env=0, gate=0, freq=0, flip=1, held=0, sg=1, lp[2]{}; bool high=false;
 dsp::StateVariableTPTFilter<float> wob,f1,f2,tone,track; dsp::Phaser<float> ph; dsp::Chorus<float> fl,ch; AudioBuffer<float> ring; Reverb verb;
};
#include "Editor.h"
AudioProcessorEditor* WobbleAxe::createEditor(){ return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter(){ return new WobbleAxe(); }
