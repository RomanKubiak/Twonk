/* ------------------------------------------------------------
name: "diodeladder"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_diodeladder -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_diodeladder_H__
#define  __Faust_diodeladder_H__

#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif 

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <math.h>
#ifndef FAUST_INT_WRAP
#define FAUST_INT_WRAP
inline int faust_wrap_add(int a, int b) { return int((unsigned int)a + (unsigned int)b); }
inline int faust_wrap_sub(int a, int b) { return int((unsigned int)a - (unsigned int)b); }
inline int faust_wrap_mul(int a, int b) { return int((unsigned int)a * (unsigned int)b); }
#endif


#ifndef FAUSTCLASS 
#define FAUSTCLASS Faust_diodeladder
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

static float Faust_diodeladder_faustpower2_f(float value) {
	return value * value;
}
static float Faust_diodeladder_faustpower4_f(float value) {
	return value * value * value * value;
}
static float Faust_diodeladder_faustpower3_f(float value) {
	return value * value * value;
}

class Faust_diodeladder : public dsp {
	
 private:
	
	int fSampleRate;
	float fConst0;
	float fConst1;
	FAUSTFLOAT fHslider0;
	float fSlow0;
	float fConst2;
	float fRec0[2];
	FAUSTFLOAT fHslider1;
	float fSlow1;
	float fRec1[2];
	FAUSTFLOAT fHslider2;
	float fSlow2;
	float fRec2[2];
	float fConst3;
	FAUSTFLOAT fHslider3;
	float fSlow3;
	float fRec7[2];
	FAUSTFLOAT fHslider4;
	float fSlow4;
	float fRec8[2];
	float fRec3[2];
	float fRec4[2];
	float fRec5[2];
	float fRec6[2];
	
 public:
	Faust_diodeladder() {
	}
	
	Faust_diodeladder(const Faust_diodeladder&) = default;
	
	virtual ~Faust_diodeladder() = default;
	
	Faust_diodeladder& operator=(const Faust_diodeladder&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_diodeladder -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("faustfilters/diodeladder.dsp/author", "Christopher Arndt");
		m->declare("faustfilters/diodeladder.dsp/description", "FAUST Diode Ladder 24 dB LPF");
		m->declare("faustfilters/diodeladder.dsp/diodeLadder:author", "Eric Tarr");
		m->declare("faustfilters/diodeladder.dsp/diodeLadder:license", "MIT-style STK-4.3 license");
		m->declare("faustfilters/diodeladder.dsp/license", "MIT-style STK-4.3 license");
		m->declare("faustfilters/diodeladder.dsp/name", "DiodeLadder");
		m->declare("filename", "diodeladder.dsp");
		m->declare("maths.lib/author", "GRAME");
		m->declare("maths.lib/copyright", "GRAME");
		m->declare("maths.lib/license", "LicenseRef-LGPL-2.1-or-later-with-Faust-exception");
		m->declare("maths.lib/name", "Faust Math Library");
		m->declare("maths.lib/version", "2.9.0");
		m->declare("misceffects.lib/cubicnl:author", "Julius O. Smith III");
		m->declare("misceffects.lib/cubicnl:license", "LicenseRef-STK-4.3");
		m->declare("misceffects.lib/name", "Misc Effects Library");
		m->declare("misceffects.lib/version", "2.6.0");
		m->declare("name", "diodeladder");
		m->declare("platform.lib/name", "Generic Platform Library");
		m->declare("platform.lib/version", "1.3.0");
	}

	virtual int getNumInputs() {
		return 5;
	}
	virtual int getNumOutputs() {
		return 4;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = std::min<float>(2e+04f, 0.45f * fConst0);
		fConst2 = 1.0f - std::exp(-(2.5e+02f / fConst0));
		fConst3 = 3.1415927f / fConst0;
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.7f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider4 = static_cast<FAUSTFLOAT>(0.0f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fRec0[l0] = 0.0f;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fRec1[l1] = 0.0f;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec2[l2] = 0.0f;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec7[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fRec8[l4] = 0.0f;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			fRec3[l5] = 0.0f;
		}
		for (int l6 = 0; l6 < 2; l6 = faust_wrap_add(l6, 1)) {
			fRec4[l6] = 0.0f;
		}
		for (int l7 = 0; l7 < 2; l7 = faust_wrap_add(l7, 1)) {
			fRec5[l7] = 0.0f;
		}
		for (int l8 = 0; l8 < 2; l8 = faust_wrap_add(l8, 1)) {
			fRec6[l8] = 0.0f;
		}
	}
	
	virtual void init(int sample_rate) {
		classInit(sample_rate);
		instanceInit(sample_rate);
	}
	
	virtual void instanceInit(int sample_rate) {
		instanceConstants(sample_rate);
		instanceResetUserInterface();
		instanceClear();
	}
	
	virtual Faust_diodeladder* clone() {
		return new Faust_diodeladder(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("diodeladder");
		ui_interface->addHorizontalSlider("cutoff", &fHslider2, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("drive", &fHslider4, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("fm1", &fHslider1, FAUSTFLOAT(0.0f), FAUSTFLOAT(-1.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("fm2", &fHslider0, FAUSTFLOAT(0.0f), FAUSTFLOAT(-1.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("res", &fHslider3, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	void control() {
		fSlow0 = static_cast<float>(fHslider0);
		fSlow1 = static_cast<float>(fHslider1);
		fSlow2 = 1e+01f * static_cast<float>(fHslider2);
		fSlow3 = static_cast<float>(fHslider3);
		fSlow4 = std::exp(4.60517f * static_cast<float>(fHslider4));
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		fRec0[0] = fRec0[1] + fConst2 * (fSlow0 - fRec0[1]);
		fRec1[0] = fRec1[1] + fConst2 * (fSlow1 - fRec1[1]);
		fRec2[0] = fRec2[1] + fConst2 * (fSlow2 - fRec2[1]);
		float fTemp0 = std::max<float>(16.0f, std::min<float>(fConst1, 16.0f * std::exp(0.6931472f * std::min<float>(11.0f, static_cast<float>(inputs[1]) + fRec2[0] + static_cast<float>(inputs[2]) * fRec1[0] + static_cast<float>(inputs[3]) * fRec0[0]))));
		float fTemp1 = std::tan(fConst3 * fTemp0);
		float fTemp2 = 1.0f + fTemp1;
		float fTemp3 = 1.0f + fTemp1 * (1.0f - 0.25f * (fTemp1 / fTemp2));
		float fTemp4 = 0.5f * (fRec6[1] * fTemp1 / fTemp2) + fRec3[1];
		float fTemp5 = fTemp1 * fTemp4 / fTemp3;
		float fTemp6 = 0.5f * fTemp5;
		float fTemp7 = fTemp2 * fTemp3;
		float fTemp8 = Faust_diodeladder_faustpower2_f(fTemp1);
		float fTemp9 = 1.0f + fTemp1 * (1.0f - 0.25f * (fTemp1 / fTemp3));
		float fTemp10 = fTemp6 + fRec4[1];
		float fTemp11 = fTemp1 * fTemp10 / fTemp9;
		float fTemp12 = fTemp3 * fTemp9;
		float fTemp13 = 1.0f + fTemp1 * (1.0f - 0.5f * (fTemp1 / fTemp9));
		float fTemp14 = fTemp11 + fRec5[1];
		fRec7[0] = fRec7[1] + fConst2 * (fSlow3 - fRec7[1]);
		float fTemp15 = std::min<float>(1.0f, std::max<float>(0.0f, 0.1f * static_cast<float>(inputs[4]) + fRec7[0]));
		float fTemp16 = 17.0f - 9.7f * std::pow(-(0.33333334f * (1.0f - (-0.30103f + std::log10(fTemp0)))), 1e+01f);
		fRec8[0] = fRec8[1] + fConst2 * (fSlow4 - fRec8[1]);
		float fTemp17 = std::max<float>(-1.0f, std::min<float>(1.0f, 0.2f * static_cast<float>(inputs[0]) * fRec8[0]));
		float fTemp18 = fTemp1 * ((1.5f * fTemp17 * (1.0f - 0.33333334f * Faust_diodeladder_faustpower2_f(fTemp17)) - fTemp16 * fTemp15 * (0.995f * fRec6[1] + 0.4975f * fTemp5 + 0.4975f * fTemp11 + 0.124375f * (Faust_diodeladder_faustpower3_f(fTemp1) * fTemp14 / (fTemp12 * fTemp13))) / fTemp2) * (1.0f + 0.5f * (fTemp8 / (fTemp9 * fTemp13))) / (1.0f + 0.124375f * (Faust_diodeladder_faustpower4_f(fTemp1) * fTemp16 * fTemp15 / (fTemp7 * fTemp9 * fTemp13))) + (fTemp10 + 0.5f * (fTemp1 * fTemp14 / fTemp13)) / fTemp9 - fRec5[1]) / fTemp2;
		float fTemp19 = fTemp1 * (0.5f * ((fRec5[1] + fTemp18) * (1.0f + 0.25f * (fTemp8 / fTemp12)) + (fTemp4 + 0.5f * fTemp11) / fTemp3) - fRec4[1]) / fTemp2;
		float fTemp20 = fTemp1 * (0.5f * ((fRec4[1] + fTemp19) * (1.0f + 0.25f * (fTemp8 / fTemp7)) + (fRec6[1] + fTemp6) / fTemp2) - fRec3[1]) / fTemp2;
		fRec3[0] = fRec3[1] + 2.0f * fTemp20;
		fRec4[0] = fRec4[1] + 2.0f * fTemp19;
		fRec5[0] = fRec5[1] + 2.0f * fTemp18;
		float fTemp21 = fTemp1 * (0.5f * (fRec3[1] + fTemp20) - fRec6[1]) / fTemp2;
		fRec6[0] = fRec6[1] + 2.0f * fTemp21;
		float fTemp22 = std::min<float>(3.0f, std::max<float>(-3.0f, 0.41666666f * (fRec6[1] + fTemp21)));
		float fTemp23 = Faust_diodeladder_faustpower2_f(fTemp22);
		outputs[0] = static_cast<FAUSTFLOAT>(12.0f * (fTemp22 * (27.0f + fTemp23) / (27.0f + 9.0f * fTemp23)));
		outputs[1] = static_cast<FAUSTFLOAT>(0.0f);
		outputs[2] = static_cast<FAUSTFLOAT>(0.0f);
		outputs[3] = static_cast<FAUSTFLOAT>(0.0f);
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
		fRec2[1] = fRec2[0];
		fRec7[1] = fRec7[0];
		fRec8[1] = fRec8[0];
		fRec3[1] = fRec3[0];
		fRec4[1] = fRec4[0];
		fRec5[1] = fRec5[0];
		fRec6[1] = fRec6[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
