/* ------------------------------------------------------------
name: "vco"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vco -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_vco_H__
#define  __Faust_vco_H__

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
#define FAUSTCLASS Faust_vco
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

static float Faust_vco_faustpower2_f(float value) {
	return value * value;
}
static float Faust_vco_faustpower3_f(float value) {
	return value * value * value;
}

class Faust_vco : public dsp {
	
 private:
	
	float fVec0[2];
	FAUSTFLOAT fEntry0;
	int iSlow0;
	FAUSTFLOAT fHslider0;
	float fSlow1;
	int fSampleRate;
	float fConst0;
	float fConst1;
	float fRec0[2];
	FAUSTFLOAT fEntry1;
	float fSlow2;
	FAUSTFLOAT fHslider1;
	FAUSTFLOAT fHslider2;
	float fSlow3;
	float fRec1[2];
	float fConst2;
	float fRec2[2];
	float fVec1[2];
	float fVec2[2];
	FAUSTFLOAT fHslider3;
	float fSlow4;
	float fRec3[2];
	FAUSTFLOAT fHslider4;
	float fSlow5;
	float fRec4[2];
	float fVec3[2];
	float fVec4[2];
	float fVec5[2];
	float fVec6[2];
	float fVec7[2];
	float fVec8[2];
	int iRec5[2];
	float fVec9[2];
	float fVec10[2];
	
 public:
	Faust_vco() {
	}
	
	Faust_vco(const Faust_vco&) = default;
	
	virtual ~Faust_vco() = default;
	
	Faust_vco& operator=(const Faust_vco&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_vco -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "vco.dsp");
		m->declare("name", "vco");
	}

	virtual int getNumInputs() {
		return 4;
	}
	virtual int getNumOutputs() {
		return 5;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = 1.0f - std::exp(-(2.5e+02f / fConst0));
		fConst2 = 65.40639f / fConst0;
	}
	
	virtual void instanceResetUserInterface() {
		fEntry0 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider0 = static_cast<FAUSTFLOAT>(0.0f);
		fEntry1 = static_cast<FAUSTFLOAT>(3.0f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.5f);
		fHslider4 = static_cast<FAUSTFLOAT>(0.5f);
	}
	
	virtual void instanceClear() {
		for (int l0 = 0; l0 < 2; l0 = faust_wrap_add(l0, 1)) {
			fVec0[l0] = 0.0f;
		}
		for (int l1 = 0; l1 < 2; l1 = faust_wrap_add(l1, 1)) {
			fRec0[l1] = 0.0f;
		}
		for (int l2 = 0; l2 < 2; l2 = faust_wrap_add(l2, 1)) {
			fRec1[l2] = 0.0f;
		}
		for (int l3 = 0; l3 < 2; l3 = faust_wrap_add(l3, 1)) {
			fRec2[l3] = 0.0f;
		}
		for (int l4 = 0; l4 < 2; l4 = faust_wrap_add(l4, 1)) {
			fVec1[l4] = 0.0f;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			fVec2[l5] = 0.0f;
		}
		for (int l6 = 0; l6 < 2; l6 = faust_wrap_add(l6, 1)) {
			fRec3[l6] = 0.0f;
		}
		for (int l7 = 0; l7 < 2; l7 = faust_wrap_add(l7, 1)) {
			fRec4[l7] = 0.0f;
		}
		for (int l8 = 0; l8 < 2; l8 = faust_wrap_add(l8, 1)) {
			fVec3[l8] = 0.0f;
		}
		for (int l9 = 0; l9 < 2; l9 = faust_wrap_add(l9, 1)) {
			fVec4[l9] = 0.0f;
		}
		for (int l10 = 0; l10 < 2; l10 = faust_wrap_add(l10, 1)) {
			fVec5[l10] = 0.0f;
		}
		for (int l11 = 0; l11 < 2; l11 = faust_wrap_add(l11, 1)) {
			fVec6[l11] = 0.0f;
		}
		for (int l12 = 0; l12 < 2; l12 = faust_wrap_add(l12, 1)) {
			fVec7[l12] = 0.0f;
		}
		for (int l13 = 0; l13 < 2; l13 = faust_wrap_add(l13, 1)) {
			fVec8[l13] = 0.0f;
		}
		for (int l14 = 0; l14 < 2; l14 = faust_wrap_add(l14, 1)) {
			iRec5[l14] = 0;
		}
		for (int l15 = 0; l15 < 2; l15 = faust_wrap_add(l15, 1)) {
			fVec9[l15] = 0.0f;
		}
		for (int l16 = 0; l16 < 2; l16 = faust_wrap_add(l16, 1)) {
			fVec10[l16] = 0.0f;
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
	
	virtual Faust_vco* clone() {
		return new Faust_vco(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("vco");
		ui_interface->addHorizontalSlider("fine", &fHslider1, FAUSTFLOAT(0.0f), FAUSTFLOAT(-1e+02f), FAUSTFLOAT(1e+02f), FAUSTFLOAT(0.1f));
		ui_interface->addHorizontalSlider("fm", &fHslider0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addNumEntry("fmmode", &fEntry0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(1.0f));
		ui_interface->addHorizontalSlider("pw", &fHslider4, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("pwm", &fHslider3, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addNumEntry("range", &fEntry1, FAUSTFLOAT(3.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(5.0f), FAUSTFLOAT(1.0f));
		ui_interface->addHorizontalSlider("tune", &fHslider2, FAUSTFLOAT(0.0f), FAUSTFLOAT(-12.0f), FAUSTFLOAT(12.0f), FAUSTFLOAT(0.01f));
		ui_interface->closeBox();
	}
	
	void control() {
		iSlow0 = static_cast<float>(fEntry0) > 0.5f;
		fSlow1 = Faust_vco_faustpower2_f(static_cast<float>(fHslider0));
		fSlow2 = static_cast<float>(fEntry1);
		fSlow3 = 0.083333336f * static_cast<float>(fHslider2) + 0.00083333335f * static_cast<float>(fHslider1) + ((fSlow2 > 0.5f) ? fSlow2 + -3.0f : -7.0f);
		fSlow4 = static_cast<float>(fHslider3);
		fSlow5 = static_cast<float>(fHslider4);
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		float fTemp0 = static_cast<float>(inputs[3]);
		fVec0[0] = fTemp0;
		int iTemp1 = (fTemp0 > 1.0f) & (fVec0[1] <= 1.0f);
		float fTemp2 = ((iTemp1) ? (fTemp0 + -1.0f) / std::max<float>(1e-06f, fTemp0 - fVec0[1]) : 0.0f);
		float fTemp3 = 1.0f - fTemp2;
		float fTemp4 = Faust_vco_faustpower2_f(fTemp3);
		fRec0[0] = fRec0[1] + fConst1 * (fSlow1 - fRec0[1]);
		float fTemp5 = static_cast<float>(inputs[1]) * fRec0[0];
		fRec1[0] = fRec1[1] + fConst1 * (fSlow3 - fRec1[1]);
		float fTemp6 = std::max<float>(1e-07f, std::min<float>(0.45f, fConst2 * std::exp(0.6931472f * std::min<float>(9.0f, std::max<float>(-16.0f, static_cast<float>(inputs[0]) + fRec1[0] + ((iSlow0) ? 0.0f : fTemp5)))) * ((iSlow0) ? std::max<float>(0.0f, 1.0f + 0.8f * fTemp5) : 1.0f)));
		float fTemp7 = fRec2[1] + fTemp6;
		int iTemp8 = fTemp7 >= 1.0f;
		fRec2[0] = ((iTemp1) ? fTemp6 * fTemp2 : fTemp7 - static_cast<float>(iTemp8));
		float fTemp9 = fRec2[1] + fTemp6 * fTemp3;
		float fTemp10 = static_cast<float>(fTemp9 >= 1.0f);
		float fTemp11 = fTemp9 - fTemp10;
		fVec1[0] = ((iTemp1) ? -(fTemp11 * fTemp4) : 0.0f);
		float fTemp12 = Faust_vco_faustpower2_f(fTemp2);
		float fTemp13 = 1.0f - fTemp6;
		float fTemp14 = 1.0f - (1.0f - fRec2[0]) / fTemp6;
		float fTemp15 = ((fRec2[0] > fTemp13) ? Faust_vco_faustpower2_f(fTemp14) : 0.0f);
		int iTemp16 = faust_wrap_sub(1, iTemp1);
		float fTemp17 = 1.0f - fRec2[0] / fTemp6;
		float fTemp18 = (((fRec2[0] < fTemp6) & iTemp16) ? -(Faust_vco_faustpower2_f(fTemp17)) : 0.0f);
		float fTemp19 = fTemp18 + fTemp15;
		fVec2[0] = -1.0f - fTemp19 + 2.0f * fRec2[0];
		outputs[0] = static_cast<FAUSTFLOAT>(5.0f * (fVec2[1] + ((iTemp1) ? -(fTemp12 * fTemp11) : 0.0f) - fVec1[1]));
		fRec3[0] = fRec3[1] + fConst1 * (fSlow4 - fRec3[1]);
		fRec4[0] = fRec4[1] + fConst1 * (fSlow5 - fRec4[1]);
		float fTemp20 = std::min<float>(0.98f, std::max<float>(0.02f, fRec4[0] + 0.1f * static_cast<float>(inputs[2]) * fRec3[0]));
		float fTemp21 = static_cast<float>(faust_wrap_sub(1, ((fTemp11 < fTemp20) ? 1 : -1)));
		fVec3[0] = ((iTemp1) ? 0.5f * fTemp4 * fTemp21 : 0.0f);
		float fTemp22 = fTemp20 + static_cast<float>((1.0f - fTemp20 + fRec2[0]) >= 1.0f);
		float fTemp23 = 1.0f - fTemp22 + fRec2[0];
		fVec4[0] = fTemp19 + static_cast<float>(((fRec2[0] < fTemp20) ? 1 : -1)) - ((((fTemp23 < fTemp6) & iTemp16) ? -(Faust_vco_faustpower2_f(1.0f - fTemp23 / fTemp6)) : 0.0f) + ((fTemp23 > fTemp13) ? Faust_vco_faustpower2_f(1.0f - (fTemp22 - fRec2[0]) / fTemp6) : 0.0f));
		outputs[1] = static_cast<FAUSTFLOAT>(5.0f * (fVec4[1] + ((iTemp1) ? 0.5f * fTemp12 * fTemp21 : 0.0f) - fVec3[1]));
		float fTemp24 = 4.0f * std::fabs(-0.5f - fTemp10 + fTemp9);
		float fTemp25 = -2.0f + fTemp24;
		fVec5[0] = ((iTemp1) ? 0.5f * fTemp4 * fTemp25 : 0.0f);
		float fTemp26 = static_cast<float>((0.5f + fRec2[0]) >= 1.0f);
		float fTemp27 = 1.0f - 4.0f * std::fabs(-0.5f + fRec2[0]);
		fVec6[0] = fTemp27 + 1.3333334f * fTemp6 * (Faust_vco_faustpower3_f(std::max<float>(0.0f, fTemp17)) + Faust_vco_faustpower3_f(std::max<float>(0.0f, fTemp14)) - (Faust_vco_faustpower3_f(std::max<float>(0.0f, 1.0f - (0.5f - fTemp26 + fRec2[0]) / fTemp6)) + Faust_vco_faustpower3_f(std::max<float>(0.0f, 1.0f - (0.5f - fRec2[0] + fTemp26) / fTemp6))));
		outputs[2] = static_cast<FAUSTFLOAT>(5.0f * (fVec6[1] + ((iTemp1) ? 0.5f * fTemp12 * fTemp25 : 0.0f) - fVec5[1]));
		float fTemp28 = 1.0f - fTemp24;
		float fTemp29 = Faust_vco_faustpower2_f(fTemp28);
		float fTemp30 = -1.0f - fTemp28 * (1.5707963f - fTemp29 * (0.6459641f - fTemp29 * (0.0796926f - 0.0046818f * fTemp29)));
		fVec7[0] = ((iTemp1) ? 0.5f * fTemp4 * fTemp30 : 0.0f);
		float fTemp31 = Faust_vco_faustpower2_f(fTemp27);
		fVec8[0] = fTemp27 * (1.5707963f - fTemp31 * (0.6459641f - fTemp31 * (0.0796926f - 0.0046818f * fTemp31)));
		outputs[3] = static_cast<FAUSTFLOAT>(5.0f * (fVec8[1] + ((iTemp1) ? 0.5f * fTemp12 * fTemp30 : 0.0f) - fVec7[1]));
		iRec5[0] = ((iTemp1 | iTemp8) ? faust_wrap_sub(1, iRec5[1]) : iRec5[1]);
		int iTemp32 = faust_wrap_sub(1, faust_wrap_mul(2, iRec5[0]));
		float fTemp33 = static_cast<float>(faust_wrap_mul(2, iTemp32));
		fVec9[0] = ((iTemp1) ? 0.5f * fTemp4 * fTemp33 : 0.0f);
		fVec10[0] = static_cast<float>(iTemp32) * (1.0f - fTemp15 + fTemp18);
		outputs[4] = static_cast<FAUSTFLOAT>(5.0f * (fVec10[1] + ((iTemp1) ? 0.5f * fTemp12 * fTemp33 : 0.0f) - fVec9[1]));
		fVec0[1] = fVec0[0];
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
		fRec2[1] = fRec2[0];
		fVec1[1] = fVec1[0];
		fVec2[1] = fVec2[0];
		fRec3[1] = fRec3[0];
		fRec4[1] = fRec4[0];
		fVec3[1] = fVec3[0];
		fVec4[1] = fVec4[0];
		fVec5[1] = fVec5[0];
		fVec6[1] = fVec6[0];
		fVec7[1] = fVec7[0];
		fVec8[1] = fVec8[0];
		iRec5[1] = iRec5[0];
		fVec9[1] = fVec9[0];
		fVec10[1] = fVec10[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
