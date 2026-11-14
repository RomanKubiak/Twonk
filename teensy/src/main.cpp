#include <Audio.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <SerialFlash.h>

// GUItool: begin automatically generated code
AudioInputI2S            i2s2;           //xy=88,606
AudioSynthWavetable      wavetable2;     //xy=99,442
AudioSynthWavetable      wavetable1;     //xy=101,400
AudioSynthWavetable      wavetable3;     //xy=101,488
AudioSynthWavetable      wavetable4;     //xy=101,532
AudioEffectGranular      granular1;      //xy=360,715
AudioEffectDigitalCombine combine3;       //xy=363,627
AudioEffectDigitalCombine combine4;       //xy=363,663
AudioEffectDigitalCombine combine1;       //xy=364,555
AudioEffectDigitalCombine combine2;       //xy=364,591
AudioEffectGranular      granular2;      //xy=364,750
AudioMixer4              mixer5;         //xy=458,199
AudioSynthWaveformModulated waveformMod1;   //xy=472,824
AudioEffectEnvelope      envelope1;      //xy=486,784
AudioSynthWaveformModulated waveformMod2; //xy=498,296
AudioEffectEnvelope      envelope2; //xy=500,257
AudioEffectMultiply      multiply2; //xy=509,449
AudioEffectMultiply      multiply3; //xy=511,484
AudioEffectMultiply      multiply1;      //xy=513,373
AudioMixer4              mixer3;         //xy=542,605
AudioMixer4              mixer4;         //xy=645,820
AudioMixer4              mixer6; //xy=650,269
AudioMixer4              mixer2;         //xy=665,692
AudioAmplifier           amp1;           //xy=759,20
AudioAmplifier           amp2;           //xy=790,233
AudioAmplifier           amp3;           //xy=791,280
AudioAmplifier           amp5;           //xy=790,779
AudioAmplifier           amp4;           //xy=791,740
AudioFilterLadder        ladder2;        //xy=940,716
AudioFilterLadder        ladder1;        //xy=944,209
AudioMixer4              mixer7; //xy=946,484
AudioMixer4              mixer8; //xy=991,556
AudioOutputI2S           i2s1;           //xy=1144,509
AudioConnection          patchCord1(i2s2, 0, combine1, 1);
AudioConnection          patchCord2(i2s2, 0, granular1, 0);
AudioConnection          patchCord3(i2s2, 0, multiply2, 1);
AudioConnection          patchCord4(i2s2, 1, combine2, 1);
AudioConnection          patchCord5(i2s2, 1, combine3, 1);
AudioConnection          patchCord6(i2s2, 1, combine4, 1);
AudioConnection          patchCord7(i2s2, 1, granular2, 0);
AudioConnection          patchCord8(i2s2, 1, multiply3, 1);
AudioConnection          patchCord9(wavetable2, 0, combine2, 0);
AudioConnection          patchCord10(wavetable2, 0, mixer5, 1);
AudioConnection          patchCord11(wavetable1, 0, combine1, 0);
AudioConnection          patchCord12(wavetable1, 0, mixer5, 0);
AudioConnection          patchCord13(wavetable3, 0, combine3, 0);
AudioConnection          patchCord14(wavetable3, 0, mixer5, 2);
AudioConnection          patchCord15(wavetable3, 0, multiply1, 0);
AudioConnection          patchCord16(wavetable3, 0, multiply2, 0);
AudioConnection          patchCord17(wavetable4, 0, combine4, 0);
AudioConnection          patchCord18(wavetable4, 0, mixer5, 3);
AudioConnection          patchCord19(wavetable4, 0, multiply1, 1);
AudioConnection          patchCord20(wavetable4, 0, multiply3, 0);
AudioConnection          patchCord21(granular1, 0, mixer2, 0);
AudioConnection          patchCord22(combine3, 0, mixer3, 2);
AudioConnection          patchCord23(combine4, 0, mixer3, 3);
AudioConnection          patchCord24(combine1, 0, mixer3, 0);
AudioConnection          patchCord25(combine2, 0, mixer3, 1);
AudioConnection          patchCord26(granular2, 0, mixer2, 1);
AudioConnection          patchCord27(mixer5, 0, ladder1, 0);
AudioConnection          patchCord28(mixer5, 0, mixer7, 1);
AudioConnection          patchCord29(waveformMod1, 0, mixer4, 1);
AudioConnection          patchCord30(envelope1, 0, mixer4, 0);
AudioConnection          patchCord31(waveformMod2, 0, mixer6, 1);
AudioConnection          patchCord32(envelope2, 0, mixer6, 0);
AudioConnection          patchCord33(multiply2, 0, mixer7, 3);
AudioConnection          patchCord34(multiply3, 0, mixer8, 3);
AudioConnection          patchCord35(multiply1, 0, mixer7, 2);
AudioConnection          patchCord36(mixer3, 0, mixer2, 2);
AudioConnection          patchCord37(mixer3, 0, mixer8, 1);
AudioConnection          patchCord38(mixer4, amp4);
AudioConnection          patchCord39(mixer4, amp5);
AudioConnection          patchCord40(mixer6, amp2);
AudioConnection          patchCord41(mixer6, amp3);
AudioConnection          patchCord42(mixer2, 0, ladder2, 0);
AudioConnection          patchCord43(mixer2, 0, mixer8, 2);
AudioConnection          patchCord44(amp1, 0, mixer6, 2);
AudioConnection          patchCord45(amp2, 0, ladder1, 1);
AudioConnection          patchCord46(amp3, 0, ladder1, 2);
AudioConnection          patchCord47(amp5, 0, ladder2, 2);
AudioConnection          patchCord48(amp4, 0, ladder2, 1);
AudioConnection          patchCord49(ladder2, 0, mixer8, 0);
AudioConnection          patchCord50(ladder1, amp1);
AudioConnection          patchCord51(ladder1, 0, mixer7, 0);
AudioConnection          patchCord52(mixer7, 0, i2s1, 0);
AudioConnection          patchCord53(mixer8, 0, i2s1, 1);
AudioControlSGTL5000     sgtl5000_1;     //xy=710,1038
// GUItool: end automatically generated code


#define GRANULAR_MEMORY_SIZE 12800  // enough for 290 ms at 44.1 kHz
int16_t granularMemory1[GRANULAR_MEMORY_SIZE];
int16_t granularMemory2[GRANULAR_MEMORY_SIZE];

void setup() {
    Serial.begin(115200);
    AudioMemory(10);
    Serial.println("setup()");
    granular1.begin(granularMemory1, GRANULAR_MEMORY_SIZE);
    granular1.begin(granularMemory2, GRANULAR_MEMORY_SIZE);
}

void loop() {
    
}
