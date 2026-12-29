// Reference recorder: one Machinedrum machine on track 1, any knobs, recorded from the emulation.
// usage: mdref firmware.bin outdir < jobs      job: name machine seconds [p<idx>=<value> ...] [w=<seconds of silence before>] [s=<hex id>:<parameter>:<value>, a setting of the master effects: 5d delay, 5e reverb, 5f EQ, 60 dynamix] [in=<mono .f32 played into both inputs, for the INP machines>]   idx 0-7 synthesis, 8-15 effects, 16-23 routing
#include "mdLib/mdhardware.h"
#include "mdLib/mdpanel.h"
#include "mdLib/mdautomation.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <vector>
using namespace md;
int main(int c,char**v){
 std::ifstream f(v[1],std::ios::binary); std::vector<uint8_t> rom{std::istreambuf_iterator<char>(f),{}};
 Hardware h(rom,v[1],MachineModel::Machinedrum); if(!h.isValid())return 1;
 auto adv=[&](double s){for(int i=0;i<int(s*44100/64);i++)h.advance(64);};
 auto midi=[&](uint8_t a,uint8_t b,uint8_t d){h.sendMidi(synthLib::SMidiEvent(synthLib::MidiEventSource::Host,a,b,d));};
 for(int i=0;i<2000&&!h.isFirmwareMidiReady();i++)adv(.02); adv(19);
 // the master compressor acts on every machine by default: its MIX (parameter 7) at 127 is the dry sound alone
 {synthLib::SMidiEvent e(synthLib::MidiEventSource::Host); e.sysex={0xf0,0,0x20,0x3c,2,0,0x60,7,127,0xf7}; h.sendMidi(e); adv(.1);}
 std::string l; while(std::getline(std::cin,l)){ std::istringstream s(l); std::string n,t; int m; double sec; s>>n>>m>>sec; if(n.empty())continue;
  synthLib::SMidiEvent e(synthLib::MidiEventSource::Host); e.sysex={0xf0,0,0x20,0x3c,2,0,0x5b,0,uint8_t(m&127),uint8_t(2|(m>127?0:0)),0xf7}; h.sendMidi(e); adv(.35);
  double wait=sec<1?1:sec; std::string in; while(s>>t){int i,x; if(sscanf(t.c_str(),"w=%d",&x)==1)wait=x; if(t.rfind("in=",0)==0){in=t.substr(3);continue;} {unsigned a,b,d; if(sscanf(t.c_str(),"s=%x:%u:%u",&a,&b,&d)==3){synthLib::SMidiEvent q(synthLib::MidiEventSource::Host); q.sysex={0xf0,0,0x20,0x3c,2,0,uint8_t(a),uint8_t(b),uint8_t(d),0xf7}; h.sendMidi(q); adv(.02); continue;}} if(sscanf(t.c_str(),"p%d=%d",&i,&x)==2){auto cc=automation::encodeParameterChange(MachineModel::Machinedrum,{uint8_t(i/8),0,uint8_t(i%8),uint8_t(x)},0); midi((*cc)[0],(*cc)[1],(*cc)[2]);adv(.004);} }
  // the first hit after a machine is loaded still carries the one before: play it, and record the next
  adv(.25); midi(0x90,36,127); adv(.03); midi(0x80,36,0); adv(wait);
  auto p=h.getFrontPanelSnapshot(); std::ofstream g(std::string(v[2])+"/"+n+".pbm"); g<<"P1\n128 64\n"; for(int y=0;y<64;y++){for(int x=0;x<128;x++)g<<(p.getLcdPixel(x,y)?"1 ":"0 ");g<<"\n";}
  constexpr int B=64; float b[6][B]; synthLib::TAudioOutputs o{}; for(int i=0;i<6;i++)o[i]=b[i];
  std::vector<float> feed; if(!in.empty()){std::ifstream a(in,std::ios::binary); feed.resize(size_t(sec*44100)+B); a.read(reinterpret_cast<char*>(feed.data()),feed.size()*4);}
  float silent[B]={}; synthLib::TAudioInputs none{}; none[0]=none[1]=silent;
  for(int i=0;i<4;i++){ if(in.empty())h.processAudio(o,B,0); else h.processAudio(none,o,B,0);}
  midi(0x90,36,127); std::vector<float> w; int N=sec*44100/B; for(int i=0;i<N;i++){ if(i==20)midi(0x80,36,0); if(in.empty())h.processAudio(o,B,0); else{synthLib::TAudioInputs a{}; a[0]=a[1]=&feed[size_t(i)*B]; h.processAudio(a,o,B,0);} for(int k=0;k<B;k++){w.push_back(b[0][k]);w.push_back(b[1][k]);}}
  FILE*q=fopen((std::string(v[2])+"/"+n+".f32").c_str(),"wb"); fwrite(w.data(),4,w.size(),q); fclose(q);
 }}
