/* ------------------------------------------------------------
name: "vca"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vca -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_vca_H__
#define  __Faust_vca_H__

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
#define FAUSTCLASS Faust_vca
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

static float Faust_vca_faustpower3_f(float value) {
	return value * value * value;
}

class Faust_vca : public dsp {
	
 private:
	
	FAUSTFLOAT fEntry0;
	int iSlow0;
	FAUSTFLOAT fHslider0;
	float fSlow1;
	int fSampleRate;
	float fConst0;
	float fRec0[2];
	FAUSTFLOAT fHslider1;
	float fSlow2;
	float fRec1[2];
	
 public:
	Faust_vca() {
	}
	
	Faust_vca(const Faust_vca&) = default;
	
	virtual ~Faust_vca() = default;
	
	Faust_vca& operator=(const Faust_vca&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vca -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "vca.dsp");
		m->declare("name", "vca");
	}

	virtual int getNumInputs() {
		return 3;
	}
	virtual int getNumOutputs() {
		return 1;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = 1.0f - std::exp(-(2.5e+02f / std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)))));
	}
	
	virtual void instanceResetUserInterface() {
		fEntry0 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider0 = static_cast<FAUSTFLOAT>(1.0f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.0f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fRec0[l0] = 0.0f;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fRec1[l1] = 0.0f;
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
	
	virtual Faust_vca* clone() {
		return new Faust_vca(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("vca");
		ui_interface->addHorizontalSlider("amount", &fHslider0, FAUSTFLOAT(1.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("gain", &fHslider1, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addNumEntry("resp", &fEntry0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(1.0f));
		ui_interface->closeBox();
	}
	
	void control() {
		iSlow0 = static_cast<float>(fEntry0) > 0.5f;
		fSlow1 = static_cast<float>(fHslider0);
		fSlow2 = static_cast<float>(fHslider1);
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		fRec0[0] = fRec0[1] + fConst0 * (fSlow1 - fRec0[1]);
		fRec1[0] = fRec1[1] + fConst0 * (fSlow2 - fRec1[1]);
		float fTemp0 = std::min<float>(1.0f, std::max<float>(0.0f, fRec1[0] + 0.01f * static_cast<float>(inputs[1]) * std::max<float>(0.0f, static_cast<float>(inputs[2])) * fRec0[0]));
		outputs[0] = static_cast<FAUSTFLOAT>(static_cast<float>(inputs[0]) * ((iSlow0) ? Faust_vca_faustpower3_f(fTemp0) : fTemp0));
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
