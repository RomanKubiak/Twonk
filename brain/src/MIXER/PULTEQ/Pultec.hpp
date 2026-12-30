// Made by faust.sh from pultec.dsp: not by hand. GPL-3.0, as that is.
#pragma once
#include "Faust.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
/* ------------------------------------------------------------
name: "pultec"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -nvi -ct 1 -cn Pultec -scn  -es 1 -mcd 16 -mdd 1024 -mdy 33 -double -ftz 0
------------------------------------------------------------ */

#ifndef  __Pultec_H__
#define  __Pultec_H__

#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif

#ifndef FAUST_INT_WRAP
#define FAUST_INT_WRAP
inline int faust_wrap_add(int a, int b) { return int((unsigned int)a + (unsigned int)b); }
inline int faust_wrap_sub(int a, int b) { return int((unsigned int)a - (unsigned int)b); }
inline int faust_wrap_mul(int a, int b) { return int((unsigned int)a * (unsigned int)b); }
#endif


#ifndef FAUSTCLASS
#define FAUSTCLASS Pultec
#endif

#ifdef __APPLE__
#define exp10f __exp10f
#define exp10 __exp10
#endif

#if defined(_WIN32)
#define RESTRICT __restrict
#else
#define RESTRICT __restrict__
#endif


class Pultec final {

 public:   // Engine.hpp reads its states for the curve

	FAUSTFLOAT fHslider0;
	FAUSTFLOAT fHslider1;
	FAUSTFLOAT fHslider2;
	int fSampleRate;
	double fConst0;
	double fConst1;
	double fVec0[2];
	FAUSTFLOAT fHslider3;
	FAUSTFLOAT fHslider4;
	FAUSTFLOAT fHslider5;
	double fConst2;
	FAUSTFLOAT fHslider6;
	FAUSTFLOAT fHslider7;
	double fRec0[2];
	double fRec1[2];
	double fRec2[2];
	double fRec3[2];
	double fRec4[2];

 public:
	Pultec() {
	}

	Pultec(const Pultec&) = default;

	virtual ~Pultec() = default;

	Pultec& operator=(const Pultec&) = default;

	void metadata(Meta* m) {
		m->declare("basics.lib/name", "Faust Basic Element Library");
		m->declare("basics.lib/version", "1.23.0");
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -nvi -ct 1 -cn Pultec -scn  -es 1 -mcd 16 -mdd 1024 -mdy 33 -double -ftz 0");
		m->declare("filename", "pultec.dsp");
		m->declare("maths.lib/author", "GRAME");
		m->declare("maths.lib/copyright", "GRAME");
		m->declare("maths.lib/license", "LicenseRef-LGPL-2.1-or-later-with-Faust-exception");
		m->declare("maths.lib/name", "Faust Math Library");
		m->declare("maths.lib/version", "2.9.0");
		m->declare("name", "pultec");
		m->declare("platform.lib/name", "Generic Platform Library");
		m->declare("platform.lib/version", "1.3.0");
		m->declare("routes.lib/name", "Faust Signal Routing Library");
		m->declare("routes.lib/version", "1.4.0");
		m->declare("signals.lib/name", "Faust Routing Library");
		m->declare("signals.lib/version", "1.7.0");
		m->declare("wdmodels.lib/builddown:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/builddown:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/builddown:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/buildout:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/buildout:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/buildout:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/buildtree:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/buildtree:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/buildtree:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/capacitor:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/capacitor:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/capacitor:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/getres:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/getres:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/getres:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/inductor:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/inductor:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/inductor:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/name", "Faust Wave Digital Model Library");
		m->declare("wdmodels.lib/parallel:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/parallel:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/parallel:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/parres:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/parres:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/parres:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/resVoltage:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/resVoltage:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/resVoltage:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/resistor:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/resistor:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/resistor:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/resistor_Vout:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/resistor_Vout:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/resistor_Vout:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/series:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/series:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/series:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/u_genericNode:author", "Dirk Roosenburg");
		m->declare("wdmodels.lib/u_genericNode:copyright", "Copyright (C) 2020 by Dirk Roosenburg <dirk.roosenburg.30@gmail.com>");
		m->declare("wdmodels.lib/u_genericNode:license", "LicenseRef-STK-4.3");
		m->declare("wdmodels.lib/version", "1.4.0");
	}

	static constexpr int getStaticNumInputs() {
		return 1;
	}
	static constexpr int getStaticNumOutputs() {
		return 1;
	}
	int getNumInputs() {
		return 1;
	}
	int getNumOutputs() {
		return 1;
	}

	static void classInit(int sample_rate) {
	}

	void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<double>(1.92e+05, std::max<double>(1.0, static_cast<double>(fSampleRate)));
		fConst1 = 0.5 / fConst0;
		fConst2 = 2.0 * fConst0;
	}

	void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.0);
		fHslider1 = static_cast<FAUSTFLOAT>(0.0);
		fHslider2 = static_cast<FAUSTFLOAT>(0.0);
		fHslider3 = static_cast<FAUSTFLOAT>(0.0);
		fHslider4 = static_cast<FAUSTFLOAT>(0.0);
		fHslider5 = static_cast<FAUSTFLOAT>(0.0);
		fHslider6 = static_cast<FAUSTFLOAT>(0.0);
		fHslider7 = static_cast<FAUSTFLOAT>(0.0);
	}

	void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fVec0[l0] = 0.0;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fRec0[l1] = 0.0;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec1[l2] = 0.0;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec2[l3] = 0.0;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fRec3[l4] = 0.0;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			fRec4[l5] = 0.0;
		}
	}

	void init(int sample_rate) {
		classInit(sample_rate);
		instanceInit(sample_rate);
	}

	void instanceInit(int sample_rate) {
		instanceConstants(sample_rate);
		instanceResetUserInterface();
		instanceClear();
	}

	Pultec* clone() {
		return new Pultec(*this);
	}

	int getSampleRate() {
		return fSampleRate;
	}

	void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("pultec");
		ui_interface->addHorizontalSlider("adjust", &fHslider0, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(1.5e+02), FAUSTFLOAT(0.001));
		ui_interface->addHorizontalSlider("attenhi", &fHslider3, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(3e+01), FAUSTFLOAT(0.001));
		ui_interface->addHorizontalSlider("attenlow", &fHslider6, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(1.3e+02), FAUSTFLOAT(0.001));
		ui_interface->addHorizontalSlider("boosthi", &fHslider1, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(93.0), FAUSTFLOAT(0.001));
		ui_interface->addHorizontalSlider("boostlow", &fHslider7, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(2e+01), FAUSTFLOAT(0.001));
		ui_interface->addHorizontalSlider("cpshi", &fHslider2, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(6.0), FAUSTFLOAT(1.0));
		ui_interface->addHorizontalSlider("cpslow", &fHslider5, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(3.0), FAUSTFLOAT(1.0));
		ui_interface->addHorizontalSlider("hicut", &fHslider4, FAUSTFLOAT(0.0), FAUSTFLOAT(0.0), FAUSTFLOAT(2.0), FAUSTFLOAT(1.0));
		ui_interface->closeBox();
	}

	void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {
		FAUSTFLOAT* input0 = inputs[0];
		FAUSTFLOAT* output0 = outputs[0];
		double fSlow0 = 22.0 * (std::pow(1e+01, 0.02 * static_cast<double>(fHslider0)) + -1.0);
		double fSlow1 = 1e+03 * (std::pow(1e+01, 0.02 * static_cast<double>(fHslider1)) + -1.0);
		double fSlow2 = static_cast<double>(fHslider2);
		int iSlow3 = fSlow2 >= 4.0;
		int iSlow4 = fSlow2 >= 2.0;
		int iSlow5 = fSlow2 >= 6.0;
		double fSlow6 = fConst1 / ((iSlow3) ? ((iSlow5) ? 5.2e-09 : 6.8e-09) : ((iSlow4) ? 1e-08 : 1.5e-08));
		double fSlow7 = ((iSlow3) ? ((iSlow5) ? 0.019 : ((fSlow2 >= 5.0) ? 0.023 : 0.035)) : ((iSlow4) ? ((fSlow2 >= 3.0) ? 0.065 : 0.09) : ((fSlow2 >= 1.0) ? 0.1 : 0.175)));
		double fSlow8 = 2.0 * (fConst0 * fSlow7 + 1.0) + fSlow6 + fSlow1 + fSlow0;
		double fSlow9 = fSlow1 + 1.0;
		double fSlow10 = fSlow9 / fSlow8;
		double fSlow11 = 5e+02 * std::log10(static_cast<double>(fHslider3) + 1.0);
		double fSlow12 = static_cast<double>(fHslider4);
		double fSlow13 = fConst1 / ((fSlow12 >= 2.0) ? 1.97e-07 : ((fSlow12 >= 1.0) ? 9.4e-08 : 4.7e-08));
		double fSlow14 = fSlow13 + 75.0;
		double fSlow15 = 1.0 / fSlow14;
		double fSlow16 = fSlow11 + 1.0;
		double fSlow17 = 1.0 / fSlow16 + fSlow15;
		double fSlow18 = 1.0 / fSlow17;
		double fSlow19 = fSlow18 + (2001.0 - fSlow11);
		double fSlow20 = static_cast<double>(fHslider5);
		int iSlow21 = fSlow20 >= 2.0;
		int iSlow22 = fSlow20 >= 1.0;
		int iSlow23 = fSlow20 >= 3.0;
		double fSlow24 = ((iSlow21) ? ((iSlow23) ? 1.5e-08 : 2.2e-08) : ((iSlow22) ? 4.7e-08 : 1e-07));
		double fSlow25 = 1e+01 * (std::pow(1e+01, 0.02 * static_cast<double>(fHslider6)) + -1.0);
		double fSlow26 = fSlow25 + 1.0;
		double fSlow27 = 1.0 / fSlow26 + fConst2 * fSlow24;
		double fSlow28 = fSlow11 + 1.0 / fSlow27;
		double fSlow29 = fSlow28 + 1.0;
		double fSlow30 = 1.1e+04 * fSlow29;
		double fSlow31 = fSlow30 + 1e+04 * fSlow19;
		double fSlow32 = fSlow11 + fSlow13 + 76.0;
		double fSlow33 = fConst2 * fSlow7;
		double fSlow34 = fSlow6 + fSlow0 + fSlow33 + 1.0;
		double fSlow35 = 1.0 / fSlow34;
		double fSlow36 = 1.0 / (1.0 / fSlow9 + fSlow35);
		double fSlow37 = fSlow36 + (110010.8275862069 - fSlow1);
		double fSlow38 = 1e+03 * fSlow37;
		double fSlow39 = fSlow38 + fSlow30;
		double fSlow40 = fSlow16 * fSlow39 / fSlow32;
		double fSlow41 = fConst1 / fSlow24 + fSlow25 + 1.0;
		double fSlow42 = 100010.8275862069 - fSlow1;
		double fSlow43 = fSlow36 + fSlow42;
		double fSlow44 = 1001.0 - fSlow11;
		double fSlow45 = fSlow18 + fSlow44;
		double fSlow46 = 1e+04 * fSlow45 - 1e+03 * fSlow43;
		double fSlow47 = fSlow26 * fSlow46 / fSlow41;
		double fSlow48 = 1e+03 * (std::pow(1e+01, 0.02 * static_cast<double>(fHslider7)) + -1.0);
		double fSlow49 = fSlow48 + 1.0;
		double fSlow50 = ((iSlow21) ? ((iSlow23) ? 3.3e-07 : 4.7e-07) : ((iSlow22) ? 1e-06 : 2.2e-06));
		double fSlow51 = fConst2 * fSlow50 + 1.0 / fSlow49;
		double fSlow52 = 1.0 / fSlow51;
		double fSlow53 = fSlow52 + fSlow36 + fSlow42;
		double fSlow54 = 1e+04 * fSlow53;
		double fSlow55 = fSlow43 / fSlow51;
		double fSlow56 = fSlow55 + fSlow54;
		double fSlow57 = fSlow45 * (fSlow56 + fSlow38);
		double fSlow58 = 1e+03 * fSlow56;
		double fSlow59 = 1e+03 * fSlow53;
		double fSlow60 = 1e+04 * (fSlow52 + fSlow43);
		double fSlow61 = fSlow52 + 1.1e+04;
		double fSlow62 = fSlow45 * fSlow61;
		double fSlow63 = fSlow29 * (fSlow62 + fSlow60 + fSlow55 + fSlow59);
		double fSlow64 = fSlow63 + fSlow58 + fSlow57;
		double fSlow65 = fSlow51 * fSlow64;
		double fSlow66 = 2.0 / fSlow65;
		double fSlow67 = fConst1 / fSlow50;
		double fSlow68 = fSlow67 + fSlow48 + 1.0;
		double fSlow69 = fSlow11 + fSlow1;
		double fSlow70 = fSlow18 + fSlow36;
		double fSlow71 = (fSlow49 * (1.0 - 2.0 * ((fSlow37 * fSlow19 + fSlow29 * (fSlow70 + (112011.8275862069 - fSlow69))) / fSlow65)) - fSlow67) / fSlow68;
		double fSlow72 = fSlow0 + 1.0;
		double fSlow73 = fSlow34 / fSlow8;
		double fSlow74 = 1.0 - 2.0 * (fSlow43 * (1e+03 * (fSlow52 + 1e+04) + fSlow61 * (fSlow45 + fSlow29)) / fSlow64);
		double fSlow75 = fSlow49 * fSlow31 / fSlow68;
		double fSlow76 = fSlow29 * fSlow61 + 1e+07;
		double fSlow77 = fSlow16 * fSlow76 / fSlow32;
		double fSlow78 = fSlow62 + 1e+03 / fSlow51;
		double fSlow79 = fSlow26 * fSlow78 / fSlow41;
		double fSlow80 = 2.0 * (fSlow43 / fSlow64);
		double fSlow81 = fSlow42 * fSlow9 / fSlow8;
		double fSlow82 = 1.0 / fSlow43;
		double fSlow83 = fSlow33 + fSlow6;
		double fSlow84 = 1.0 / fSlow83;
		double fSlow85 = fSlow44 * fSlow16 / fSlow32;
		double fSlow86 = 2.0 * fSlow45 * fSlow76;
		double fSlow87 = 2.0 * (fSlow49 * fSlow45 * fSlow39 / fSlow68);
		double fSlow88 = fSlow52 + 1e+03;
		double fSlow89 = fSlow54 + fSlow43 * fSlow88;
		double fSlow90 = 2.0 * (fSlow26 * fSlow45 * fSlow89 / fSlow41);
		double fSlow91 = fSlow16 * (fSlow58 + fSlow29 * (fSlow59 + fSlow60 + fSlow55 - fSlow62) - fSlow57) / fSlow32;
		double fSlow92 = 1.0 / (fSlow17 * fSlow64);
		double fSlow93 = 1.0 / fSlow45;
		double fSlow94 = fSlow14 / fSlow32;
		double fSlow95 = fConst1 / (fSlow24 * fSlow41);
		double fSlow96 = fSlow26 * fSlow16 / fSlow41;
		double fSlow97 = 2.0 * fSlow29 * fSlow78;
		double fSlow98 = 2.0 * (fSlow49 * fSlow46 * fSlow29 / fSlow68);
		double fSlow99 = fSlow26 * (fSlow58 + fSlow57 - fSlow63) / fSlow41;
		double fSlow100 = 2.0 * (fSlow16 * fSlow29 * fSlow89 / fSlow32);
		double fSlow101 = 1.0 / (fSlow27 * fSlow64);
		double fSlow102 = 1.0 / fSlow29;
		double fSlow103 = fConst2 * (fSlow7 / fSlow34);
		double fSlow104 = fSlow45 * fSlow88;
		double fSlow105 = 2e+04 * ((fSlow28 + 1001.0) / fSlow51 + fSlow104);
		double fSlow106 = 2e+04 * (fSlow49 * (fSlow29 * (fSlow70 + (101011.8275862069 - fSlow69)) + fSlow43 * fSlow19) / fSlow68);
		double fSlow107 = 2e+04 * (fSlow26 * (fSlow59 + fSlow104) / fSlow41);
		double fSlow108 = fSlow16 * (2e+07 * fSlow43 - 2e+04 * (fSlow29 / fSlow51)) / fSlow32;
		double fSlow109 = 1e+02 / fSlow64;
		for (int i0 = 0; i0 < count; i0 = faust_wrap_add(i0, 1)) {
			double fTemp0 = fRec4[1] + fRec1[1];
			fVec0[0] = static_cast<double>(input0[i0]);
			double fTemp1 = 0.9827586206896551 * fVec0[1];
			double fTemp2 = fTemp1 - fSlow10 * fTemp0;
			fRec0[0] = fSlow71 * fRec0[1] - fSlow66 * (fSlow47 * fRec3[1] - fSlow40 * fRec2[1] - fSlow31 * fTemp2);
			double fTemp3 = fSlow83 * (fSlow82 * (fSlow81 * fTemp0 + fSlow36 * (fTemp1 - (fSlow80 * (fSlow79 * fRec3[1] - fSlow77 * fRec2[1] + fSlow75 * fRec0[1]) + fSlow74 * fTemp2))) - fSlow73 * fTemp0) + fSlow72 * fTemp0;
			double fTemp4 = fSlow33 * fRec1[1];
			fRec1[0] = fSlow84 * (fTemp4 + fSlow6 * (fSlow35 * fTemp3 - fRec4[1]));
			fRec2[0] = fSlow15 * (75.0 * fRec2[1] - fSlow13 * (fSlow94 * fRec2[1] - fSlow93 * (fSlow92 * (fSlow91 * fRec2[1] - fSlow90 * fRec3[1] + fSlow87 * fRec0[1] - fSlow86 * fTemp2) + fSlow85 * fRec2[1])));
			fRec3[0] = -(fSlow102 * (fSlow101 * (fSlow100 * fRec2[1] - fSlow99 * fRec3[1] + fSlow98 * fRec0[1] - fSlow97 * fTemp2) - fSlow96 * fRec3[1]) + fSlow95 * fRec3[1]);
			fRec4[0] = -(fSlow84 * (fSlow6 * fRec4[1] + fSlow103 * fTemp3 - fTemp4));
			output0[i0] = static_cast<FAUSTFLOAT>(fSlow109 * (fSlow108 * fRec2[1] + fSlow107 * fRec3[1] - fSlow106 * fRec0[1] - fSlow105 * fTemp2));
			fVec0[1] = fVec0[0];
			fRec0[1] = fRec0[0];
			fRec1[1] = fRec1[0];
			fRec2[1] = fRec2[0];
			fRec3[1] = fRec3[0];
			fRec4[1] = fRec4[0];
		}
	}

};

#endif
