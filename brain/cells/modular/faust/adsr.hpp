/* ------------------------------------------------------------
name: "adsr"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_adsr -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_adsr_H__
#define  __Faust_adsr_H__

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
#define FAUSTCLASS Faust_adsr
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


class Faust_adsr : public dsp {
	
 private:
	
	float fVec0[2];
	FAUSTFLOAT fHslider0;
	int fSampleRate;
	float fConst0;
	float fConst1;
	float fSlow0;
	float fVec1[2];
	FAUSTFLOAT fHslider1;
	float fSlow1;
	float fConst2;
	float fRec2[2];
	FAUSTFLOAT fHslider2;
	float fSlow2;
	FAUSTFLOAT fHslider3;
	float fConst3;
	float fSlow3;
	float fRec0[2];
	int iRec1[2];
	
 public:
	Faust_adsr() {
	}
	
	Faust_adsr(const Faust_adsr&) = default;
	
	virtual ~Faust_adsr() = default;
	
	Faust_adsr& operator=(const Faust_adsr&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_adsr -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "adsr.dsp");
		m->declare("name", "adsr");
	}

	virtual int getNumInputs() {
		return 2;
	}
	virtual int getNumOutputs() {
		return 2;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = 3e+03f / fConst0;
		fConst2 = 1.0f - std::exp(-(2.5e+02f / fConst0));
		fConst3 = 1466.3372f / fConst0;
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.55f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.6f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.6f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.1f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fVec0[l0] = 0.0f;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fVec1[l1] = 0.0f;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec2[l2] = 0.0f;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec0[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			iRec1[l4] = 0;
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
	
	virtual Faust_adsr* clone() {
		return new Faust_adsr(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("adsr");
		ui_interface->addHorizontalSlider("a", &fHslider3, FAUSTFLOAT(0.1f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("d", &fHslider2, FAUSTFLOAT(0.6f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("r", &fHslider0, FAUSTFLOAT(0.55f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("s", &fHslider1, FAUSTFLOAT(0.6f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	void control() {
		fSlow0 = 1.0f - (1.0f - std::exp(-(fConst1 / std::exp(9.2103405f * static_cast<float>(fHslider0)))));
		fSlow1 = static_cast<float>(fHslider1);
		fSlow2 = 1.0f - std::exp(-(fConst1 / std::exp(9.2103405f * static_cast<float>(fHslider2))));
		fSlow3 = 1.0f - std::exp(-(fConst3 / std::exp(9.2103405f * static_cast<float>(fHslider3))));
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		float fTemp0 = static_cast<float>(inputs[0]);
		fVec0[0] = fTemp0;
		int iTemp1 = fTemp0 > 1.0f;
		float fTemp2 = static_cast<float>(inputs[1]);
		fVec1[0] = fTemp2;
		int iTemp3 = ((iTemp1 & (((fVec0[1] > 1.0f) == 0) | ((fTemp2 > 1.0f) & (fVec1[1] <= 1.0f)))) ? 1 : (iTemp1 & (static_cast<float>(iRec1[1]) > 0.5f)) & (fRec0[1] < 1.0f));
		fRec2[0] = fRec2[1] + fConst2 * (fSlow1 - fRec2[1]);
		fRec0[0] = ((iTemp1) ? ((iTemp3) ? std::min<float>(1.0f, fRec0[1] + fSlow3 * (1.3f - fRec0[1])) : fRec0[1] + fSlow2 * (fRec2[0] - fRec0[1])) : fSlow0 * fRec0[1]);
		iRec1[0] = iTemp3;
		float fTemp4 = 1e+01f * fRec0[0];
		outputs[0] = static_cast<FAUSTFLOAT>(fTemp4);
		outputs[1] = static_cast<FAUSTFLOAT>(-fTemp4);
		fVec0[1] = fVec0[0];
		fVec1[1] = fVec1[0];
		fRec2[1] = fRec2[0];
		fRec0[1] = fRec0[0];
		iRec1[1] = iRec1[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
