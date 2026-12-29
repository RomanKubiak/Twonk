/* ------------------------------------------------------------
name: "mixer"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_mixer -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_mixer_H__
#define  __Faust_mixer_H__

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
#define FAUSTCLASS Faust_mixer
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

static float Faust_mixer_faustpower2_f(float value) {
	return value * value;
}

class Faust_mixer : public dsp {
	
 private:
	
	FAUSTFLOAT fHslider0;
	float fSlow0;
	int fSampleRate;
	float fConst0;
	float fRec0[2];
	FAUSTFLOAT fHslider1;
	float fSlow1;
	float fRec1[2];
	FAUSTFLOAT fHslider2;
	float fSlow2;
	float fRec2[2];
	FAUSTFLOAT fHslider3;
	float fSlow3;
	float fRec3[2];
	FAUSTFLOAT fHslider4;
	float fSlow4;
	float fRec4[2];
	
 public:
	Faust_mixer() {
	}
	
	Faust_mixer(const Faust_mixer&) = default;
	
	virtual ~Faust_mixer() = default;
	
	Faust_mixer& operator=(const Faust_mixer&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_mixer -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "mixer.dsp");
		m->declare("name", "mixer");
	}

	virtual int getNumInputs() {
		return 4;
	}
	virtual int getNumOutputs() {
		return 2;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = 1.0f - std::exp(-(2.5e+02f / std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)))));
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.5f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.7f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.7f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.7f);
		fHslider4 = static_cast<FAUSTFLOAT>(0.7f);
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
			fRec3[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fRec4[l4] = 0.0f;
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
	
	virtual Faust_mixer* clone() {
		return new Faust_mixer(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("mixer");
		ui_interface->addHorizontalSlider("l1", &fHslider4, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("l2", &fHslider3, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("l3", &fHslider2, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("l4", &fHslider1, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("master", &fHslider0, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	void control() {
		fSlow0 = 4.0f * Faust_mixer_faustpower2_f(static_cast<float>(fHslider0));
		fSlow1 = Faust_mixer_faustpower2_f(static_cast<float>(fHslider1));
		fSlow2 = Faust_mixer_faustpower2_f(static_cast<float>(fHslider2));
		fSlow3 = Faust_mixer_faustpower2_f(static_cast<float>(fHslider3));
		fSlow4 = Faust_mixer_faustpower2_f(static_cast<float>(fHslider4));
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		fRec0[0] = fRec0[1] + fConst0 * (fSlow0 - fRec0[1]);
		fRec1[0] = fRec1[1] + fConst0 * (fSlow1 - fRec1[1]);
		fRec2[0] = fRec2[1] + fConst0 * (fSlow2 - fRec2[1]);
		fRec3[0] = fRec3[1] + fConst0 * (fSlow3 - fRec3[1]);
		fRec4[0] = fRec4[1] + fConst0 * (fSlow4 - fRec4[1]);
		float fTemp0 = (static_cast<float>(inputs[0]) * fRec4[0] + static_cast<float>(inputs[1]) * fRec3[0] + static_cast<float>(inputs[2]) * fRec2[0] + static_cast<float>(inputs[3]) * fRec1[0]) * fRec0[0];
		float fTemp1 = std::fabs(fTemp0);
		float fTemp2 = std::min<float>(3.0f, 0.25f * (-6.0f + fTemp1));
		float fTemp3 = Faust_mixer_faustpower2_f(fTemp2);
		float fTemp4 = ((fTemp1 > 6.0f) ? static_cast<float>(((fTemp0 > 0.0f) ? 1 : -1)) * (6.0f + 4.0f * (fTemp2 * (27.0f + fTemp3) / (27.0f + 9.0f * fTemp3))) : fTemp0);
		outputs[0] = static_cast<FAUSTFLOAT>(fTemp4);
		outputs[1] = static_cast<FAUSTFLOAT>(-fTemp4);
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
		fRec2[1] = fRec2[0];
		fRec3[1] = fRec3[0];
		fRec4[1] = fRec4[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
