/* ------------------------------------------------------------
name: "bbd"
Code generated with Faust 2.88.0 (https://faust.grame.fr)
Compilation options: -lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_bbd -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0
------------------------------------------------------------ */

#ifndef  __Faust_bbd_H__
#define  __Faust_bbd_H__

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
#define FAUSTCLASS Faust_bbd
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

class Faust_bbdSIG0 {
	
  private:
	
	int fSampleRate;
	
  public:
	
	int getNumInputsFaust_bbdSIG0() {
		return 0;
	}
	int getNumOutputsFaust_bbdSIG0() {
		return 1;
	}
	
	void instanceInitFaust_bbdSIG0(int sample_rate) {
		fSampleRate = sample_rate;
	}
	
	void fillFaust_bbdSIG0(int count, float* table) {
		for (int i1 = 0; i1 < count; i1 = faust_wrap_add(i1, 1)) {
			table[i1] = 0.0f;
		}
	}

};

static Faust_bbdSIG0* newFaust_bbdSIG0() { return (Faust_bbdSIG0*)new Faust_bbdSIG0(); }
static void deleteFaust_bbdSIG0(Faust_bbdSIG0* dsp) { delete dsp; }

static float Faust_bbd_faustpower4_f(float value) {
	return value * value * value * value;
}

class Faust_bbd : public dsp {
	
 private:
	
	float fVec0[2];
	int fSampleRate;
	float fConst0;
	float fConst1;
	FAUSTFLOAT fEntry0;
	int iSlow0;
	FAUSTFLOAT fEntry1;
	float fSlow1;
	float fConst2;
	float fRec0[2];
	FAUSTFLOAT fHslider0;
	float fSlow2;
	float fRec1[2];
	FAUSTFLOAT fEntry2;
	float fSlow3;
	float fRec2[2];
	FAUSTFLOAT fHslider1;
	float fSlow4;
	float fRec3[2];
	FAUSTFLOAT fEntry3;
	int iSlow5;
	float fSlow6;
	float fConst3;
	float fSlow7;
	float fRec4[2];
	int iRec12[2];
	int iRec10[2];
	float fRec11[2];
	int iSlow8;
	int iRec13[2];
	float ftbl0[513];
	float fConst4;
	float fRec14[2];
	int iRec15[2];
	FAUSTFLOAT fHslider2;
	float fSlow9;
	float fRec16[2];
	FAUSTFLOAT fHslider3;
	float fSlow10;
	float fRec17[2];
	float fVec1[2];
	int iSlow11;
	float ftbl1[513];
	float fSlow12;
	float fSlow13;
	float ftbl2[513];
	float ftbl3[513];
	float ftbl4[513];
	float ftbl5[513];
	float ftbl6[513];
	float ftbl7[513];
	float fRec5[2];
	float fConst5;
	float fSlow14;
	float fConst6;
	float fRec7[2];
	float fRec8[2];
	FAUSTFLOAT fEntry4;
	float fSlow15;
	float fRec18[2];
	float fVec2[2];
	float fRec9[2];
	FAUSTFLOAT fEntry5;
	float fSlow16;
	float fRec19[2];
	FAUSTFLOAT fHslider4;
	float fSlow17;
	float fRec20[2];
	
 public:
	Faust_bbd() {
	}
	
	Faust_bbd(const Faust_bbd&) = default;
	
	virtual ~Faust_bbd() = default;
	
	Faust_bbd& operator=(const Faust_bbd&) = default;
	
	void metadata(Meta* m) { 
		m->declare("compile_options", "-lang cpp -fpga-mem-th 4 -os -ec -ct 1 -cn Faust_bbd -es 1 -mcd 16 -mdd 1024 -mdy 33 -single -ftz 0");
		m->declare("filename", "bbd.dsp");
		m->declare("name", "bbd");
	}

	virtual int getNumInputs() {
		return 6;
	}
	virtual int getNumOutputs() {
		return 4;
	}
	
	static void classInit(int sample_rate) {
	}
	
	virtual void instanceConstants(int sample_rate) {
		fSampleRate = sample_rate;
		fConst0 = std::min<float>(1.92e+05f, std::max<float>(1.0f, static_cast<float>(fSampleRate)));
		fConst1 = 0.45f * fConst0;
		fConst2 = 1.0f - std::exp(-(251.32741f / fConst0));
		fConst3 = 0.5f / fConst0;
		Faust_bbdSIG0* sig0 = newFaust_bbdSIG0();
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl0);
		fConst4 = 1.0f - std::exp(-(18.849556f / fConst0));
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl1);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl2);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl3);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl4);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl5);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl6);
		sig0->instanceInitFaust_bbdSIG0(sample_rate);
		sig0->fillFaust_bbdSIG0(513, ftbl7);
		fConst5 = 1.0f / fConst0;
		fConst6 = 1.0f - std::exp(-(12.566371f / fConst0));
		deleteFaust_bbdSIG0(sig0);
	}
	
	virtual void instanceResetUserInterface() {
		fEntry0 = static_cast<FAUSTFLOAT>(0.0f);
		fEntry1 = static_cast<FAUSTFLOAT>(2.0f);
		fHslider0 = static_cast<FAUSTFLOAT>(0.0f);
		fEntry2 = static_cast<FAUSTFLOAT>(2.0f);
		fHslider1 = static_cast<FAUSTFLOAT>(0.7f);
		fEntry3 = static_cast<FAUSTFLOAT>(3.0f);
		fHslider2 = static_cast<FAUSTFLOAT>(0.0f);
		fHslider3 = static_cast<FAUSTFLOAT>(0.75f);
		fEntry4 = static_cast<FAUSTFLOAT>(2.0f);
		fEntry5 = static_cast<FAUSTFLOAT>(2.0f);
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
			fRec3[l4] = 0.0f;
		}
		for (int l5 = 0; l5 < 2; l5 = faust_wrap_add(l5, 1)) {
			fRec4[l5] = 0.0f;
		}
		for (int l6 = 0; l6 < 2; l6 = faust_wrap_add(l6, 1)) {
			iRec12[l6] = 0;
		}
		for (int l7 = 0; l7 < 2; l7 = faust_wrap_add(l7, 1)) {
			iRec10[l7] = 0;
		}
		for (int l8 = 0; l8 < 2; l8 = faust_wrap_add(l8, 1)) {
			fRec11[l8] = 0.0f;
		}
		for (int l9 = 0; l9 < 2; l9 = faust_wrap_add(l9, 1)) {
			iRec13[l9] = 0;
		}
		for (int l10 = 0; l10 < 2; l10 = faust_wrap_add(l10, 1)) {
			fRec14[l10] = 0.0f;
		}
		for (int l11 = 0; l11 < 2; l11 = faust_wrap_add(l11, 1)) {
			iRec15[l11] = 0;
		}
		for (int l12 = 0; l12 < 2; l12 = faust_wrap_add(l12, 1)) {
			fRec16[l12] = 0.0f;
		}
		for (int l13 = 0; l13 < 2; l13 = faust_wrap_add(l13, 1)) {
			fRec17[l13] = 0.0f;
		}
		for (int l14 = 0; l14 < 2; l14 = faust_wrap_add(l14, 1)) {
			fVec1[l14] = 0.0f;
		}
		for (int l15 = 0; l15 < 2; l15 = faust_wrap_add(l15, 1)) {
			fRec5[l15] = 0.0f;
		}
		for (int l16 = 0; l16 < 2; l16 = faust_wrap_add(l16, 1)) {
			fRec7[l16] = 0.0f;
		}
		for (int l17 = 0; l17 < 2; l17 = faust_wrap_add(l17, 1)) {
			fRec8[l17] = 0.0f;
		}
		for (int l18 = 0; l18 < 2; l18 = faust_wrap_add(l18, 1)) {
			fRec18[l18] = 0.0f;
		}
		for (int l19 = 0; l19 < 2; l19 = faust_wrap_add(l19, 1)) {
			fVec2[l19] = 0.0f;
		}
		for (int l20 = 0; l20 < 2; l20 = faust_wrap_add(l20, 1)) {
			fRec9[l20] = 0.0f;
		}
		for (int l21 = 0; l21 < 2; l21 = faust_wrap_add(l21, 1)) {
			fRec19[l21] = 0.0f;
		}
		for (int l22 = 0; l22 < 2; l22 = faust_wrap_add(l22, 1)) {
			fRec20[l22] = 0.0f;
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
	
	virtual Faust_bbd* clone() {
		return new Faust_bbd(*this);
	}
	
	virtual int getSampleRate() {
		return fSampleRate;
	}
	
	virtual void buildUserInterface(UI* ui_interface) {
		ui_interface->openVerticalBox("bbd");
		ui_interface->addHorizontalSlider("cv2", &fHslider0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("delay", &fHslider1, FAUSTFLOAT(0.7f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("fb", &fHslider2, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("level", &fHslider3, FAUSTFLOAT(0.75f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addHorizontalSlider("mix", &fHslider4, FAUSTFLOAT(0.5f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(0.001f));
		ui_interface->addNumEntry("pol1", &fEntry2, FAUSTFLOAT(2.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(2.0f), FAUSTFLOAT(1.0f));
		ui_interface->addNumEntry("pol2", &fEntry1, FAUSTFLOAT(2.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(2.0f), FAUSTFLOAT(1.0f));
		ui_interface->addNumEntry("polfb", &fEntry4, FAUSTFLOAT(2.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(2.0f), FAUSTFLOAT(1.0f));
		ui_interface->addNumEntry("polmix", &fEntry5, FAUSTFLOAT(2.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(2.0f), FAUSTFLOAT(1.0f));
		ui_interface->addNumEntry("stages", &fEntry3, FAUSTFLOAT(3.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(5.0f), FAUSTFLOAT(1.0f));
		ui_interface->addNumEntry("track", &fEntry0, FAUSTFLOAT(0.0f), FAUSTFLOAT(0.0f), FAUSTFLOAT(1.0f), FAUSTFLOAT(1.0f));
		ui_interface->closeBox();
	}
	
	void control() {
		iSlow0 = static_cast<float>(fEntry0) > 0.5f;
		fSlow1 = static_cast<float>(fEntry1) + -1.0f;
		fSlow2 = static_cast<float>(fHslider0);
		fSlow3 = static_cast<float>(fEntry2) + -1.0f;
		fSlow4 = static_cast<float>(fHslider1);
		iSlow5 = static_cast<int>(static_cast<float>(fEntry3));
		fSlow6 = ((iSlow5 > 3) ? 2.5e+05f : 4.5e+05f);
		fSlow7 = fConst3 * fSlow6;
		iSlow8 = 64 << iSlow5;
		fSlow9 = 1.15f * static_cast<float>(fHslider2);
		fSlow10 = static_cast<float>(fHslider3);
		iSlow11 = faust_wrap_sub(1, iSlow8);
		fSlow12 = static_cast<float>(iSlow8);
		fSlow13 = std::min<float>(0.4f, 0.00024f * fSlow12);
		fSlow14 = fConst5 * fSlow12;
		fSlow15 = static_cast<float>(fEntry4) + -1.0f;
		fSlow16 = static_cast<float>(fEntry5) + -1.0f;
		fSlow17 = static_cast<float>(fHslider4);
	}
	
	virtual void frame(FAUSTFLOAT* RESTRICT inputs, FAUSTFLOAT* RESTRICT outputs) {
		float fTemp0 = static_cast<float>(inputs[4]);
		fVec0[0] = fTemp0;
		int iTemp1 = fTemp0 > -5e+01f;
		fRec0[0] = fRec0[1] + fConst2 * (fSlow1 - fRec0[1]);
		fRec1[0] = fRec1[1] + fConst2 * (fSlow2 - fRec1[1]);
		float fTemp2 = static_cast<float>(inputs[1]) * fRec1[0] * fRec0[0];
		fRec2[0] = fRec2[1] + fConst2 * (fSlow3 - fRec2[1]);
		float fTemp3 = static_cast<float>(inputs[0]) * fRec2[0];
		fRec3[0] = fRec3[1] + fConst2 * (fSlow4 - fRec3[1]);
		float fTemp4 = std::min<float>(11.0f, std::max<float>(0.0f, 9.0f * (1.0f - fRec3[0]) - (fTemp3 + fTemp2)));
		float fTemp5 = std::exp(-(0.6931472f * ((iSlow0) ? fTemp4 * (0.753f + 0.0533f * fTemp4) : fTemp4)));
		float fTemp6 = ((iTemp1) ? 0.5f * static_cast<float>((fTemp0 > 1.0f) & (fVec0[1] <= 1.0f)) : std::min<float>(7.9f, fSlow7 * fTemp5));
		float fTemp7 = fRec4[1] + fTemp6;
		int iTemp8 = static_cast<int>(fTemp7);
		fRec4[0] = fTemp7 - static_cast<float>(iTemp8);
		float fTemp9 = 2.0f * fRec4[0];
		outputs[0] = static_cast<FAUSTFLOAT>(((iTemp1) ? fTemp0 : static_cast<float>(faust_wrap_mul(5, ((fTemp9 - static_cast<float>(static_cast<int>(fTemp9))) < 0.5f) * ((fSlow6 * fTemp5) < fConst1)))));
		outputs[1] = static_cast<FAUSTFLOAT>(9.0f * fRec3[0] + fTemp3 + fTemp2);
		iRec12[0] = (faust_wrap_add(iTemp8, iRec12[1])) & 4095;
		float fTemp10 = fRec11[1] + std::min<float>(7.9f, std::max<float>(0.0f, fTemp7 + ((iTemp1) ? 0.0f : 1.5f * fTemp6) - (fRec11[1] + static_cast<float>(faust_wrap_add(-8, (faust_wrap_add(faust_wrap_sub(8, iRec12[1]), iRec10[1])) & 4095)))));
		int iTemp11 = static_cast<int>(fTemp10);
		iRec10[0] = (faust_wrap_add(iRec10[1], iTemp11)) & 4095;
		fRec11[0] = fTemp10 - static_cast<float>(iTemp11);
		int iTemp12 = (faust_wrap_sub(iRec10[0], iRec10[1])) & 4095;
		int iTemp13 = iTemp12 > 0;
		int iTemp14 = faust_wrap_add(-1, iTemp12);
		int iTemp15 = (faust_wrap_sub(6, iRec10[1])) & 7;
		float fTemp16 = static_cast<float>(iTemp15 == iTemp14);
		iRec13[0] = std::min<int>(4095, faust_wrap_add(iTemp8, iRec13[1]));
		int iTemp17 = iRec13[1] >= iSlow8;
		float fTemp18 = std::max<float>(1e-06f, fTemp6);
		int iTemp19 = (faust_wrap_sub(6, iRec12[1])) & 7;
		fRec14[0] = fRec14[1] + fConst4 * (fTemp6 - fRec14[1]);
		float fTemp20 = std::max<float>(1e-06f, ((iTemp1) ? fRec14[0] : fTemp6));
		iRec15[0] = faust_wrap_add(12345, faust_wrap_mul(1103515245, iRec15[1]));
		float fTemp21 = static_cast<float>(inputs[5]);
		fRec16[0] = fRec16[1] + fConst2 * (fSlow9 - fRec16[1]);
		fRec17[0] = fRec17[1] + fConst2 * (fSlow10 - fRec17[1]);
		float fTemp22 = (static_cast<float>(inputs[2]) + static_cast<float>(inputs[3])) * fRec17[0];
		float fTemp23 = 0.25f + fTemp22 + fRec16[0] * ((fTemp21 > -5e+01f) ? fTemp21 : fRec9[1]);
		float fTemp24 = fTemp23 / std::sqrt(std::sqrt(1.0f + 0.0016f * Faust_bbd_faustpower4_f(fTemp23))) + 4.656613e-13f * static_cast<float>(iRec15[0]) * (1.0f + 0.04f / fTemp20);
		fVec1[0] = -0.25f + fTemp24;
		float fTemp25 = -0.25f - fVec1[1] + fTemp24;
		ftbl0[((iTemp19 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp19))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp19)) - fRec4[1]) / fTemp18);
		float fTemp26 = ((iTemp17) ? ftbl0[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp15))) & 4095) >> 3] : 0.0f);
		int iTemp27 = (faust_wrap_sub(5, iRec12[1])) & 7;
		ftbl1[((iTemp27 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp27))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp27)) - fRec4[1]) / fTemp18);
		int iTemp28 = (faust_wrap_sub(5, iRec10[1])) & 7;
		float fTemp29 = ((iTemp17) ? ftbl1[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp28))) & 4095) >> 3] : 0.0f);
		float fTemp30 = fTemp26 + fSlow13 * (((iTemp15 == 0) ? fRec8[1] : fTemp29) - fTemp26);
		float fTemp31 = static_cast<float>(iTemp28 == iTemp14);
		int iTemp32 = (faust_wrap_sub(4, iRec12[1])) & 7;
		ftbl2[((iTemp32 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp32))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp32)) - fRec4[1]) / fTemp18);
		int iTemp33 = (faust_wrap_sub(4, iRec10[1])) & 7;
		float fTemp34 = ((iTemp17) ? ftbl2[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp33))) & 4095) >> 3] : 0.0f);
		float fTemp35 = fTemp29 + fSlow13 * (((iTemp28 == 0) ? fRec8[1] : fTemp34) - fTemp29);
		float fTemp36 = static_cast<float>(iTemp33 == iTemp14);
		int iTemp37 = (faust_wrap_sub(3, iRec12[1])) & 7;
		ftbl3[((iTemp37 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp37))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp37)) - fRec4[1]) / fTemp18);
		int iTemp38 = (faust_wrap_sub(3, iRec10[1])) & 7;
		float fTemp39 = ((iTemp17) ? ftbl3[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp38))) & 4095) >> 3] : 0.0f);
		float fTemp40 = fTemp34 + fSlow13 * (((iTemp33 == 0) ? fRec8[1] : fTemp39) - fTemp34);
		float fTemp41 = static_cast<float>(iTemp38 == iTemp14);
		int iTemp42 = (faust_wrap_sub(2, iRec12[1])) & 7;
		ftbl4[((iTemp42 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp42))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp42)) - fRec4[1]) / fTemp18);
		int iTemp43 = (faust_wrap_sub(2, iRec10[1])) & 7;
		float fTemp44 = ((iTemp17) ? ftbl4[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp43))) & 4095) >> 3] : 0.0f);
		float fTemp45 = fTemp39 + fSlow13 * (((iTemp38 == 0) ? fRec8[1] : fTemp44) - fTemp39);
		float fTemp46 = static_cast<float>(iTemp43 == iTemp14);
		int iTemp47 = (faust_wrap_sub(1, iRec12[1])) & 7;
		ftbl5[((iTemp47 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp47))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp47)) - fRec4[1]) / fTemp18);
		int iTemp48 = (faust_wrap_sub(1, iRec10[1])) & 7;
		float fTemp49 = ((iTemp17) ? ftbl5[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp48))) & 4095) >> 3] : 0.0f);
		float fTemp50 = fTemp44 + fSlow13 * (((iTemp43 == 0) ? fRec8[1] : fTemp49) - fTemp44);
		float fTemp51 = static_cast<float>(iTemp48 == iTemp14);
		int iTemp52 = -iRec12[1] & 7;
		ftbl6[((iTemp52 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp52))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp52)) - fRec4[1]) / fTemp18);
		int iTemp53 = -iRec10[1] & 7;
		float fTemp54 = ((iTemp17) ? ftbl6[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp53))) & 4095) >> 3] : 0.0f);
		float fTemp55 = fTemp49 + fSlow13 * (((iTemp48 == 0) ? fRec8[1] : fTemp54) - fTemp49);
		float fTemp56 = static_cast<float>(iTemp53 == iTemp14);
		int iTemp57 = (faust_wrap_sub(-1, iRec12[1])) & 7;
		ftbl7[((iTemp57 < iTemp8) ? ((faust_wrap_add(1, faust_wrap_add(iRec12[1], iTemp57))) & 4095) >> 3 : 512)] = fVec1[1] + fTemp25 * std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp57)) - fRec4[1]) / fTemp18);
		int iTemp58 = (faust_wrap_sub(-1, iRec10[1])) & 7;
		float fTemp59 = ((iTemp17) ? ftbl7[((faust_wrap_add(iSlow11, faust_wrap_add(iRec10[1], iTemp58))) & 4095) >> 3] : 0.0f);
		float fTemp60 = fTemp54 + fSlow13 * (((iTemp53 == 0) ? fRec8[1] : fTemp59) - fTemp54);
		float fTemp61 = static_cast<float>(iTemp58 == iTemp14);
		float fTemp62 = fTemp59 + fSlow13 * (((iTemp58 == 0) ? fRec8[1] : fTemp26) - fTemp59);
		fRec5[0] = ((iTemp13) ? fTemp62 * fTemp61 + fTemp60 * fTemp56 + fTemp55 * fTemp51 + fTemp50 * fTemp46 + fTemp45 * fTemp41 + fTemp40 * fTemp36 + fTemp35 * fTemp31 + fTemp30 * fTemp16 : fRec5[1]);
		float fTemp63 = std::max<float>(1e-06f, fRec11[0] + static_cast<float>(iTemp12) - fRec11[1]);
		float fRec6 = fTemp30 * static_cast<float>(iTemp15 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp15)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp15)) - fRec11[1]) / fTemp63)) + fTemp35 * static_cast<float>(iTemp28 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp28)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp28)) - fRec11[1]) / fTemp63)) + fTemp40 * static_cast<float>(iTemp33 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp33)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp33)) - fRec11[1]) / fTemp63)) + fTemp45 * static_cast<float>(iTemp38 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp38)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp38)) - fRec11[1]) / fTemp63)) + fTemp50 * static_cast<float>(iTemp43 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp43)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp43)) - fRec11[1]) / fTemp63)) + fTemp55 * static_cast<float>(iTemp48 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp48)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp48)) - fRec11[1]) / fTemp63)) + fTemp60 * static_cast<float>(iTemp53 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp53)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp53)) - fRec11[1]) / fTemp63)) + fRec5[1] * ((iTemp13) ? std::min<float>(1.0f, (1.0f - fRec11[1]) / fTemp63) : 1.0f) + fTemp62 * static_cast<float>(iTemp58 < iTemp12) * (std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(2, iTemp58)) - fRec11[1]) / fTemp63) - std::min<float>(1.0f, (static_cast<float>(faust_wrap_add(1, iTemp58)) - fRec11[1]) / fTemp63));
		float fTemp64 = fRec6 * std::exp(-(fSlow14 / fTemp20));
		fRec7[0] = fRec7[1] + fConst6 * (fTemp64 - fRec7[1]);
		fRec8[0] = ((iTemp13) ? fTemp59 * fTemp61 + fTemp54 * fTemp56 + fTemp49 * fTemp51 + fTemp44 * fTemp46 + fTemp39 * fTemp41 + fTemp34 * fTemp36 + fTemp29 * fTemp31 + fTemp26 * fTemp16 : fRec8[1]);
		fRec18[0] = fRec18[1] + fConst2 * (fSlow15 - fRec18[1]);
		float fTemp65 = fTemp64 + 0.005f * ((fTemp6 > 0.0f) ? (std::min<float>(fRec4[0], 1.0f - fRec4[0]) - std::min<float>(fRec4[1], 1.0f - fRec4[1])) / fTemp18 : static_cast<float>(faust_wrap_sub(1, faust_wrap_mul(2, fRec4[0] >= 0.5f)))) * std::min<float>(1.0f, std::max<float>(0.0f, 0.00016666666f * (2.2e+04f - fConst0 * fTemp20))) - fRec7[0];
		fVec2[0] = fTemp65;
		fRec9[0] = fTemp65 * fRec18[0];
		outputs[2] = static_cast<FAUSTFLOAT>(fRec9[0]);
		fRec19[0] = fRec19[1] + fConst2 * (fSlow16 - fRec19[1]);
		fRec20[0] = fRec20[1] + fConst2 * (fSlow17 - fRec20[1]);
		outputs[3] = static_cast<FAUSTFLOAT>(fTemp22 * (1.0f - fRec20[0]) + fRec20[0] * fVec2[1] * fRec19[0]);
		fVec0[1] = fVec0[0];
		fRec0[1] = fRec0[0];
		fRec1[1] = fRec1[0];
		fRec2[1] = fRec2[0];
		fRec3[1] = fRec3[0];
		fRec4[1] = fRec4[0];
		iRec12[1] = iRec12[0];
		iRec10[1] = iRec10[0];
		fRec11[1] = fRec11[0];
		iRec13[1] = iRec13[0];
		fRec14[1] = fRec14[0];
		iRec15[1] = iRec15[0];
		fRec16[1] = fRec16[0];
		fRec17[1] = fRec17[0];
		fVec1[1] = fVec1[0];
		fRec5[1] = fRec5[0];
		fRec7[1] = fRec7[0];
		fRec8[1] = fRec8[0];
		fRec18[1] = fRec18[0];
		fVec2[1] = fVec2[0];
		fRec9[1] = fRec9[0];
		fRec19[1] = fRec19[0];
		fRec20[1] = fRec20[0];
	}
	
	virtual void compute(int count, FAUSTFLOAT** RESTRICT inputs, FAUSTFLOAT** RESTRICT outputs) {}

};

#endif
