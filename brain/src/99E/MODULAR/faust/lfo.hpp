/* ------------------------------------------------------------
name: "lfo"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_lfo -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_lfo_H__
#define  __Faust_lfo_H__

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
#define FAUSTCLASS Faust_lfo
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

static float Faust_lfo_faustpower2_f(float value) {
	return value * value;
}

class Faust_lfo : public dsp {
	
 private:
	
	FAUSTFLOAT fHslider0;
	float fSlow0;
	int fSampleRate;
	float fConst0;
	float fConst1;
	float fRec0[2];
	float fVec0[2];
	FAUSTFLOAT fHslider1;
	FAUSTFLOAT fEntry0;
	float fSlow1;
	float fRec2[2];
	float fConst2;
	float fRec1[2];
	int iRec4[2];
	float fRec3[2];
	
 public:
	Faust_lfo() {
	}
	
	Faust_lfo(const Faust_lfo&) = default;
	
	virtual ~Faust_lfo() = default;
	
	Faust_lfo& operator=(const Faust_lfo&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_lfo -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "lfo.dsp");
		m->declare("name", "lfo");
	}

	virtual int getNumInputs() {
		return 2;
	}
	virtual int getNumOutputs() {
		return 6;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = 1.0f - std::exp(-(2.5e+02f / fConst0));
		fConst2 = 0.02f / fConst0;
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.5f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.5f);
		fEntry0 = static_cast<FAUSTFLOAT>(0.0f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fRec0[l0] = 0.0f;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fVec0[l1] = 0.0f;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec2[l2] = 0.0f;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec1[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			iRec4[l4] = 0;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			fRec3[l5] = 0.0f;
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
	
	virtual Faust_lfo* clone() {
		return new Faust_lfo(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("lfo");
		ui_interface->addNumEntry("range", &fEntry0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(1.0f));
		ui_interface->addHorizontalSlider("rate", &fHslider1, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("warp", &fHslider0, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	void control() {
		fSlow0 = 0.96f * static_cast<float>(fHslider0) + 0.02f;
		fSlow1 = 5.643856f * static_cast<float>(fEntry0) + 9.965784f * static_cast<float>(fHslider1);
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		fRec0[0] = fRec0[1] + fConst1 * (fSlow0 - fRec0[1]);
		float fTemp0 = static_cast<float>(inputs[1]);
		fVec0[0] = fTemp0;
		int iTemp1 = (fTemp0 > 1.0f) & (fVec0[1] <= 1.0f);
		fRec2[0] = fRec2[1] + fConst1 * (fSlow1 - fRec2[1]);
		float fTemp2 = fRec1[1] + std::min<float>(0.4f, fConst2 * std::exp(0.6931472f * std::min<float>(17.0f, std::max<float>(-8.0f, static_cast<float>(inputs[0]) + fRec2[0]))));
		fRec1[0] = ((iTemp1) ? 0.0f : fTemp2 - static_cast<float>(fTemp2 >= 1.0f));
		int iTemp3 = fRec1[0] < fRec0[0];
		float fTemp4 = ((iTemp3) ? -1.0f + 2.0f * (fRec1[0] / fRec0[0]) : 1.0f - 2.0f * ((fRec1[0] - fRec0[0]) / (1.0f - fRec0[0])));
		float fTemp5 = Faust_lfo_faustpower2_f(fTemp4);
		outputs[0] = static_cast<FAUSTFLOAT>(5.0f * fTemp4 * (1.5707963f - fTemp5 * (0.6459641f - fTemp5 * (0.0796926f - 0.0046818f * fTemp5))));
		outputs[1] = static_cast<FAUSTFLOAT>(5.0f * fTemp4);
		outputs[2] = static_cast<FAUSTFLOAT>(5.0f * (-1.0f + 2.0f * fRec1[0]));
		outputs[3] = static_cast<FAUSTFLOAT>(faust_wrap_mul(5, ((iTemp3) ? 1 : -1)));
		iRec4[0] = faust_wrap_add(12345, faust_wrap_mul(1103515245, iRec4[1]));
		float fTemp6 = static_cast<float>(iRec4[0]);
		fRec3[0] = ((iTemp1 | (fRec1[0] < fRec1[1])) ? 4.656613e-10f * fTemp6 : fRec3[1]);
		outputs[4] = static_cast<FAUSTFLOAT>(5.0f * fRec3[0]);
		outputs[5] = static_cast<FAUSTFLOAT>(2.3283064e-09f * fTemp6);
		fRec0[1] = fRec0[0];
		fVec0[1] = fVec0[0];
		fRec2[1] = fRec2[0];
		fRec1[1] = fRec1[0];
		iRec4[1] = iRec4[0];
		fRec3[1] = fRec3[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
