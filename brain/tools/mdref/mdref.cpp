// Reference recorder: one Machinedrum machine on track 1, any knobs, recorded from the emulation.
// usage: mdref firmware.bin outdir < jobs      job: name machine seconds [p<idx>=<value> ...]   idx 0-7 synthesis, 8-15 effects, 16-23 routing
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
 std::string l; while(std::getline(std::cin,l)){ std::istringstream s(l); std::string n,t; int m; double sec; s>>n>>m>>sec; if(n.empty())continue;
  synthLib::SMidiEvent e(synthLib::MidiEventSource::Host); e.sysex={0xf0,0,0x20,0x3c,2,0,0x5b,0,uint8_t(m&127),uint8_t(2|(m>127?0:0)),0xf7}; h.sendMidi(e); adv(.35);
  while(s>>t){int i,x; if(sscanf(t.c_str(),"p%d=%d",&i,&x)==2){auto cc=automation::encodeParameterChange(MachineModel::Machinedrum,{uint8_t(i/8),0,uint8_t(i%8),uint8_t(x)},0); midi((*cc)[0],(*cc)[1],(*cc)[2]);adv(.004);} }
  adv(.25);
  auto p=h.getFrontPanelSnapshot(); std::ofstream g(std::string(v[2])+"/"+n+".pbm"); g<<"P1\n128 64\n"; for(int y=0;y<64;y++){for(int x=0;x<128;x++)g<<(p.getLcdPixel(x,y)?"1 ":"0 ");g<<"\n";}
  constexpr int B=64; float b[6][B]; synthLib::TAudioOutputs o{}; for(int i=0;i<6;i++)o[i]=b[i];
  for(int i=0;i<4;i++)h.processAudio(o,B,0);
  midi(0x90,36,127); std::vector<float> w; int N=sec*44100/B; for(int i=0;i<N;i++){ if(i==20)midi(0x80,36,0); h.processAudio(o,B,0); for(int k=0;k<B;k++){w.push_back(b[0][k]);w.push_back(b[1][k]);}}
  FILE*q=fopen((std::string(v[2])+"/"+n+".f32").c_str(),"wb"); fwrite(w.data(),4,w.size(),q); fclose(q);
 }}
