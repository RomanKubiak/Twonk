// The circuit's stages as the model computes them (core/unit.cpp), for the tools that check each one
// against ngspice (tools/stages, tools/spice/suite.py) and the service checks. Volts, ohms, amps; the
// rail is the regulators' output (15 V when up). docs/circuit.md describes each.
#pragma once

namespace a3630::stages {

// An "A" (audio) taper pot's share of its track at a rotation (0-1). [EST]
double audioTaper(double x);
// An LF347 output running into its swing.
double softClip(double v, double swing);
// Node A: D8 from A to U2 pin 7, R83 across it when soft, the RATIO network (loadR) to ground.
double nodeA(double v7, double loadR, bool soft);
// nodeA's terms that only the controls change, worked out once (the same bits as nodeA's own).
struct NodeA {
	double g = 1, logIs = 0;
	bool soft = false;
};
NodeA nodeAOf(double loadR, bool soft);
double nodeA(double v7, const NodeA &n);
// The current through a 1N4148 in series with r for a total forward voltage v.
double diodeR(double v, double r);
// The same, with log(Is r / A) given.
double diodeR(double v, double r, double logIs);
// The THRESHOLD wiper's Thevenin source.
void thresholdWiper(double knob, double rail, double &v, double &r);
// RATIO: the divider's gain and its load on node A.
void ratioNetwork(double knob, double &gain, double &load);
// The OUTPUT wiper's Thevenin source.
void outputWiper(double knob, double rail, double &v, double &r);
// The EC+ node's resistance to ground through every path (Static: R30 left out); gOther: the
// conductance to the other channel's node.
double ecNodeR(double outR, double gOther);
double ecNodeRStatic(double outR, double gOther);
// The EC+ node with no compression (the U8 followers off): the OUTPUT wiper alone.
double ecNodeFree(double outV, double outR, double gOther);
// The 2252's input current for 0 V out, and the input level it is (dBu).
double iin0(double rail);
double dbu2252Zero();
// The gate comparator's threshold (U9 pin 7) for its output high or low, at a share of R124's track.
double gateThresholdV(double taper, bool outHigh, double rail);
// The GAIN REDUCTION and INPUT/OUTPUT ladders' taps (V), from the ground end.
void grTaps(double rail, double taps[12]);
void ioTaps(double rail, double taps[12]);

} // namespace a3630::stages
