/* ------------------------------------------------------------
name: "vcf"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vcf -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_vcf_H__
#define  __Faust_vcf_H__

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
#define FAUSTCLASS Faust_vcf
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

static float Faust_vcf_faustpower2_f(float value) {
	return value * value;
}
static float Faust_vcf_faustpower4_f(float value) {
	return value * value * value * value;
}

class Faust_vcf : public dsp {
	
 private:
	
	FAUSTFLOAT fHslider0;
	float fSlow0;
	int fSampleRate;
	float fConst0;
	float fConst1;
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
	float fConst2;
	float fConst3;
	FAUSTFLOAT fHslider4;
	float fSlow4;
	float fRec8[2];
	int iRec9[2];
	float fRec4[2];
	float fRec5[2];
	float fRec6[2];
	float fRec7[2];
	
 public:
	Faust_vcf() {
	}
	
	Faust_vcf(const Faust_vcf&) = default;
	
	virtual ~Faust_vcf() = default;
	
	Faust_vcf& operator=(const Faust_vcf&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vcf -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "vcf.dsp");
		m->declare("name", "vcf");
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
		fConst1 = 1.0f - std::exp(-(2.5e+02f / fConst0));
		fConst2 = 50.265484f / fConst0;
		fConst3 = 3.1415927f * (std::min<float>(2e+04f, 0.45f * fConst0) / fConst0);
	}
	
	virtual void instanceResetUserInterface() {
		fHslider0 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.7f);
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
			fRec3[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fRec8[l4] = 0.0f;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			iRec9[l5] = 0;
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
		for (int l9 = 0; l9 < 2; l9 = faust_wrap_add(l9, 1)) {
			fRec7[l9] = 0.0f;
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
	
	virtual Faust_vcf* clone() {
		return new Faust_vcf(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("vcf");
		ui_interface->addHorizontalSlider("cutoff", &fHslider3, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("drive", &fHslider0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("fm1", &fHslider2, FAUSTFLOAT(0.0f), FAUSTFLOAT(-1.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("fm2", &fHslider1, FAUSTFLOAT(0.0f), FAUSTFLOAT(-1.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("res", &fHslider4, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->closeBox();
	}
	
	void control() {
		fSlow0 = 7.0f * Faust_vcf_faustpower2_f(static_cast<float>(fHslider0)) + 1.0f;
		fSlow1 = static_cast<float>(fHslider1);
		fSlow2 = static_cast<float>(fHslider2);
		fSlow3 = 1e+01f * static_cast<float>(fHslider3);
		fSlow4 = static_cast<float>(fHslider4);
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		fRec0[0] = fRec0[1] + fConst1 * (fSlow0 - fRec0[1]);
		float fTemp0 = 1.0f + 0.45f * (-1.0f + fRec0[0]);
		fRec1[0] = fRec1[1] + fConst1 * (fSlow1 - fRec1[1]);
		fRec2[0] = fRec2[1] + fConst1 * (fSlow2 - fRec2[1]);
		fRec3[0] = fRec3[1] + fConst1 * (fSlow3 - fRec3[1]);
		float fTemp1 = std::tan(std::min<float>(fConst2 * std::exp(0.6931472f * std::min<float>(11.0f, std::max<float>(-2.0f, static_cast<float>(inputs[1]) + fRec3[0] + static_cast<float>(inputs[2]) * fRec2[0] + static_cast<float>(inputs[3]) * fRec1[0]))), fConst3));
		float fTemp2 = 1.0f + fTemp1;
		fRec8[0] = fRec8[1] + fConst1 * (fSlow4 - fRec8[1]);
		float fTemp3 = std::min<float>(1.0f, std::max<float>(0.0f, 0.1f * static_cast<float>(inputs[4]) + fRec8[0]));
		iRec9[0] = faust_wrap_add(12345, faust_wrap_mul(1103515245, iRec9[1]));
		float fTemp4 = std::min<float>(3.0f, std::max<float>(-3.0f, 0.083333336f * ((static_cast<float>(inputs[0]) * fRec0[0] * (1.0f + 1.5f * fTemp3) + 4.6566128e-15f * static_cast<float>(iRec9[0]) - 5.0f * (fTemp3 * (fTemp1 * (fTemp1 * (fRec4[1] * fTemp1 / fTemp2 + fRec5[1]) / fTemp2 + fRec7[1]) / fTemp2 + fRec6[1]) / fTemp2)) / (1.0f + 5.0f * (Faust_vcf_faustpower4_f(fTemp1) * fTemp3 / Faust_vcf_faustpower4_f(fTemp2))))));
		float fTemp5 = Faust_vcf_faustpower2_f(fTemp4);
		float fTemp6 = 12.0f * (fTemp4 * (27.0f + fTemp5) / (27.0f + 9.0f * fTemp5));
		float fTemp7 = fTemp6 - fRec4[1];
		float fTemp8 = fRec4[1] + fTemp1 * fTemp7 / fTemp2;
		fRec4[0] = 2.0f * fTemp8 - fRec4[1];
		float fTemp9 = fTemp8 - fRec5[1];
		float fTemp10 = fRec5[1] + fTemp1 * fTemp9 / fTemp2;
		fRec5[0] = 2.0f * fTemp10 - fRec5[1];
		float fTemp11 = fRec7[1] + fTemp1 * (fTemp10 - fRec7[1]) / fTemp2;
		float fTemp12 = fTemp1 * (fTemp11 - fRec6[1]) / fTemp2;
		float fTemp13 = fRec6[1] + fTemp12;
		fRec6[0] = 2.0f * fTemp13 - fRec6[1];
		fRec7[0] = 2.0f * fTemp11 - fRec7[1];
		outputs[0] = static_cast<FAUSTFLOAT>(fTemp13 / fTemp0);
		outputs[1] = static_cast<FAUSTFLOAT>(fTemp10 / fTemp0);
		outputs[2] = static_cast<FAUSTFLOAT>(2.0f * ((fRec4[1] + fTemp1 * (fTemp7 - fTemp9) / fTemp2 - fRec5[1]) / fTemp0));
		outputs[3] = static_cast<FAUSTFLOAT>((fTemp12 + 6.0f * fTemp10 + fRec6[1] + fTemp6 - 4.0f * (fTemp8 + fTemp11)) / fTemp0);
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
		fRec2[1] = fRec2[0];
		fRec3[1] = fRec3[0];
		fRec8[1] = fRec8[0];
		iRec9[1] = iRec9[0];
		fRec4[1] = fRec4[0];
		fRec5[1] = fRec5[0];
		fRec6[1] = fRec6[0];
		fRec7[1] = fRec7[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
