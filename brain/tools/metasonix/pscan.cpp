// The TM-1 pulse pair (the 6BQ7 multivibrator) in the full netlist, against PULSE TUNE: its grid's
// levels, rate and duty, which Boards.cpp tabulates. Build as check.cpp is, run on the server.
#include <cmath>
#include <cstdio>
#include "Boards.hpp"
#include "Net.hpp"
using namespace ms;
int main(){
  for (double k=0; k<=1.001; k+=0.0625) {
    auto b = makeBoard(tm1); Controls c; c.knob[1]=k; c.knob[4]=0; b->apply(c);
    Net& n = const_cast<Net&>(b->deck()); n.settled=3e-3; n.prepare(96000);
    int nb=-1, r20=-1, acc=-1; for(int i=0;i<n.nodes();++i){ if(n.nodeName(i)=="v2bg")nb=i; if(n.nodeName(i)=="r20")r20=i; if(n.nodeName(i)=="v1acc")acc=i;}
    double lo=1e9,hi=-1e9, alo=1e9, ahi=-1e9; int ups=0, last=0, above=0, N=48000; bool st=false; double mid=0;
    for(int i=0;i<N;++i){ n.step(); double v=n.v(nb); if(i>N/2){lo=std::min(lo,v);hi=std::max(hi,v); alo=std::min(alo,n.v(acc)); ahi=std::max(ahi,n.v(acc));} }
    mid=(lo+hi)/2;
    for(int i=0;i<N;++i){ n.step(); double v=n.v(nb); bool s=v>mid; if(s&&!st){++ups;} if(s)++above; st=s; }
    std::printf("k %.4f  nb %.2f..%.2f  %.1f Hz  duty %.2f  acc %.2f..%.2f  it %.2f\n", k, lo, hi, ups*96000.0/N, above/(double)N, alo, ahi, n.totalIterations/(double)n.totalSteps);
  }
}
