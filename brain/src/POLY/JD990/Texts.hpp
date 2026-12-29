#pragma once

/// @file Texts.hpp
/// @brief The JD-990's values as its display writes them, from gearmulator's description of its parameters
///        (GPL-3.0, upstream/), and the names of its 195 waves.

namespace jd {

struct Text {
    const char* const* names;
    int count;
};

inline constexpr const char* offOnNames[] = {
    "OFF", "ON"
};
inline constexpr Text offOn{offOnNames, 2};
inline constexpr const char* voicePriorityNames[] = {
    "LAST", "LOUDEST"
};
inline constexpr Text voicePriority{voicePriorityNames, 2};
inline constexpr const char* portamentoModeNames[] = {
    "NORMAL", "LEGATO"
};
inline constexpr Text portamentoMode{portamentoModeNames, 2};
inline constexpr const char* portamentoTypeNames[] = {
    "TIME", "RATE"
};
inline constexpr Text portamentoType{portamentoTypeNames, 2};
inline constexpr const char* soloSyncMasterNames[] = {
    "OFF", "TONE-A", "TONE-B", "TONE-C", "TONE-D"
};
inline constexpr Text soloSyncMaster{soloSyncMasterNames, 5};
inline constexpr const char* eqLowFreqNames[] = {
    "200 Hz", "400 Hz"
};
inline constexpr Text eqLowFreq{eqLowFreqNames, 2};
inline constexpr const char* eqGainNames[] = {
    "-15 dB", "-14 dB", "-13 dB", "-12 dB", "-11 dB", "-10 dB", "-9 dB", "-8 dB", "-7 dB", "-6 dB", "-5 dB", "-4 dB", "-3 dB", "-2 dB", "-1 dB",
    "0 dB", "+1 dB", "+2 dB", "+3 dB", "+4 dB", "+5 dB", "+6 dB", "+7 dB", "+8 dB", "+9 dB", "+10 dB", "+11 dB", "+12 dB", "+13 dB", "+14 dB",
    "+15 dB"
};
inline constexpr Text eqGain{eqGainNames, 31};
inline constexpr const char* eqMidFreqNames[] = {
    "200 Hz", "250 Hz", "315 Hz", "400 Hz", "500 Hz", "630 Hz", "800 Hz", "1 kHz", "1.25 kHz", "1.6 kHz", "2 kHz", "2.5 kHz", "3.15 kHz", "4 kHz",
    "5 kHz", "6.3 kHz", "8 kHz"
};
inline constexpr Text eqMidFreq{eqMidFreqNames, 17};
inline constexpr const char* eqMidQNames[] = {
    "0.5", "1.0", "2.0", "4.0", "9.0"
};
inline constexpr Text eqMidQ{eqMidQNames, 5};
inline constexpr const char* eqHighFreqNames[] = {
    "4 kHz", "8 kHz"
};
inline constexpr Text eqHighFreq{eqHighFreqNames, 2};
inline constexpr const char* structureTypeNames[] = {
    "TYPE-1", "TYPE-2", "TYPE-3", "TYPE-4", "TYPE-5", "TYPE-6"
};
inline constexpr Text structureType{structureTypeNames, 6};
inline constexpr const char* toneCtrlSourceNames[] = {
    "MOD", "AFTER", "EXP", "BREATH", "P.BEND", "FOOT"
};
inline constexpr Text toneCtrlSource{toneCtrlSourceNames, 6};
inline constexpr const char* toneBitsNames[] = {
    "OFF", "A", "B", "AB", "C", "AC", "BC", "ABC", "D", "AD", "BD", "ABD", "CD", "ACD", "BCD", "ABCD"
};
inline constexpr Text toneBits{toneBitsNames, 16};
inline constexpr const char* noteNameNames[] = {
    "C-1", "C#-1", "D-1", "D#-1", "E-1", "F-1", "F#-1", "G-1", "G#-1", "A-1", "A#-1", "B-1", "C0", "C#0", "D0", "D#0", "E0", "F0", "F#0", "G0",
    "G#0", "A0", "A#0", "B0", "C1", "C#1", "D1", "D#1", "E1", "F1", "F#1", "G1", "G#1", "A1", "A#1", "B1", "C2", "C#2", "D2", "D#2", "E2", "F2",
    "F#2", "G2", "G#2", "A2", "A#2", "B2", "C3", "C#3", "D3", "D#3", "E3", "F3", "F#3", "G3", "G#3", "A3", "A#3", "B3", "C4", "C#4", "D4", "D#4",
    "E4", "F4", "F#4", "G4", "G#4", "A4", "A#4", "B4", "C5", "C#5", "D5", "D#5", "E5", "F5", "F#5", "G5", "G#5", "A5", "A#5", "B5", "C6", "C#6",
    "D6", "D#6", "E6", "F6", "F#6", "G6", "G#6", "A6", "A#6", "B6", "C7", "C#7", "D7", "D#7", "E7", "F7", "F#7", "G7", "G#7", "A7", "A#7", "B7",
    "C8", "C#8", "D8", "D#8", "E8", "F8", "F#8", "G8", "G#8", "A8", "A#8", "B8", "C9", "C#9", "D9", "D#9", "E9", "F9", "F#9", "G9"
};
inline constexpr Text noteName{noteNameNames, 128};
inline constexpr const char* panNames[] = {
    "L50", "L49", "L48", "L47", "L46", "L45", "L44", "L43", "L42", "L41", "L40", "L39", "L38", "L37", "L36", "L35", "L34", "L33", "L32", "L31",
    "L30", "L29", "L28", "L27", "L26", "L25", "L24", "L23", "L22", "L21", "L20", "L19", "L18", "L17", "L16", "L15", "L14", "L13", "L12", "L11",
    "L10", "L9", "L8", "L7", "L6", "L5", "L4", "L3", "L2", "L1", "C", "R1", "R2", "R3", "R4", "R5", "R6", "R7", "R8", "R9", "R10", "R11", "R12",
    "R13", "R14", "R15", "R16", "R17", "R18", "R19", "R20", "R21", "R22", "R23", "R24", "R25", "R26", "R27", "R28", "R29", "R30", "R31", "R32",
    "R33", "R34", "R35", "R36", "R37", "R38", "R39", "R40", "R41", "R42", "R43", "R44", "R45", "R46", "R47", "R48", "R49", "R50", "RND", "ALT-L",
    "ALT-R"
};
inline constexpr Text pan{panNames, 104};
inline constexpr const char* fxCtrlDestNames[] = {
    "FX-BAL", "DS-DRV", "PH-MAN", "PH-RAT", "PH-DPT", "PH-RES", "PH-MIX", "EN-MIX", "CH-RAT", "CH-FDB", "CH-LVL", "DL-FDB", "DL-LVL", "RV-TIM",
    "RV-LVL"
};
inline constexpr Text fxCtrlDest{fxCtrlDestNames, 15};
inline constexpr const char* groupASequenceNames[] = {
    "D>P>S>E", "D>P>E>S", "D>S>E>P", "D>S>P>E", "D>E>P>S", "D>E>S>P", "P>D>S>E", "P>D>E>S", "P>S>E>D", "P>S>D>E", "P>E>D>S", "P>E>S>D", "S>P>D>E",
    "S>P>E>D", "S>D>E>P", "S>D>P>E", "S>E>P>D", "S>E>D>P", "E>P>S>D", "E>P>D>S", "E>S>D>P", "E>S>P>D", "E>D>P>S", "E>D>S>P"
};
inline constexpr Text groupASequence{groupASequenceNames, 24};
inline constexpr const char* groupBSequenceNames[] = {
    "C>D>R", "C>R>D", "D>C>R", "D>R>C", "R>C>D", "R>D>C"
};
inline constexpr Text groupBSequence{groupBSequenceNames, 6};
inline constexpr const char* distortionTypeNames[] = {
    "MELLOW DRIVE", "OVERDRIVE", "CRY DRIVE", "MELLOW DIST", "LIGHT DIST", "FAT DIST", "FUZZ DIST"
};
inline constexpr Text distortionType{distortionTypeNames, 7};
inline constexpr const char* phaserManualNames[] = {
    "50 Hz", "60 Hz", "70 Hz", "80 Hz", "90 Hz", "100 Hz", "110 Hz", "120 Hz", "130 Hz", "140 Hz", "150 Hz", "160 Hz", "170 Hz", "180 Hz", "190 Hz",
    "200 Hz", "210 Hz", "220 Hz", "230 Hz", "240 Hz", "250 Hz", "260 Hz", "270 Hz", "280 Hz", "290 Hz", "300 Hz", "320 Hz", "350 Hz", "380 Hz",
    "410 Hz", "440 Hz", "470 Hz", "500 Hz", "530 Hz", "560 Hz", "590 Hz", "620 Hz", "650 Hz", "680 Hz", "710 Hz", "740 Hz", "770 Hz", "800 Hz",
    "830 Hz", "860 Hz", "890 Hz", "920 Hz", "950 Hz", "980 Hz", "1010 Hz", "1.1 kHz", "1.3 kHz", "1.5 kHz", "1.7 kHz", "1.9 kHz", "2.1 kHz",
    "2.3 kHz", "2.5 kHz", "2.7 kHz", "2.9 kHz", "3.1 kHz", "3.3 kHz", "3.5 kHz", "3.7 kHz", "3.9 kHz", "4.1 kHz", "4.3 kHz", "4.5 kHz", "4.7 kHz",
    "4.9 kHz", "5.1 kHz", "5.3 kHz", "5.5 kHz", "5.7 kHz", "5.9 kHz", "6.1 kHz", "6.3 kHz", "6.5 kHz", "6.7 kHz", "6.9 kHz", "7.1 kHz", "7.3 kHz",
    "7.5 kHz", "7.7 kHz", "7.9 kHz", "8.1 kHz", "8.5 kHz", "9.0 kHz", "9.5 kHz", "10.0 kHz", "10.5 kHz", "11.0 kHz", "11.5 kHz", "12.0 kHz",
    "12.5 kHz", "13.0 kHz", "13.5 kHz", "14.0 kHz", "14.5 kHz", "15.0 kHz", "15.0 kHz"
};
inline constexpr Text phaserManual{phaserManualNames, 101};
inline constexpr const char* fxRateHzNames[] = {
    "0.1 Hz", "0.2 Hz", "0.3 Hz", "0.4 Hz", "0.5 Hz", "0.6 Hz", "0.7 Hz", "0.8 Hz", "0.9 Hz", "1.0 Hz", "1.1 Hz", "1.2 Hz", "1.3 Hz", "1.4 Hz",
    "1.5 Hz", "1.6 Hz", "1.7 Hz", "1.8 Hz", "1.9 Hz", "2.0 Hz", "2.1 Hz", "2.2 Hz", "2.3 Hz", "2.4 Hz", "2.5 Hz", "2.6 Hz", "2.7 Hz", "2.8 Hz",
    "2.9 Hz", "3.0 Hz", "3.1 Hz", "3.2 Hz", "3.3 Hz", "3.4 Hz", "3.5 Hz", "3.6 Hz", "3.7 Hz", "3.8 Hz", "3.9 Hz", "4.0 Hz", "4.1 Hz", "4.2 Hz",
    "4.3 Hz", "4.4 Hz", "4.5 Hz", "4.6 Hz", "4.7 Hz", "4.8 Hz", "4.9 Hz", "5.0 Hz", "5.1 Hz", "5.2 Hz", "5.3 Hz", "5.4 Hz", "5.5 Hz", "5.6 Hz",
    "5.7 Hz", "5.8 Hz", "5.9 Hz", "6.0 Hz", "6.1 Hz", "6.2 Hz", "6.3 Hz", "6.4 Hz", "6.5 Hz", "6.6 Hz", "6.7 Hz", "6.8 Hz", "6.9 Hz", "7.0 Hz",
    "7.1 Hz", "7.2 Hz", "7.3 Hz", "7.4 Hz", "7.5 Hz", "7.6 Hz", "7.7 Hz", "7.8 Hz", "7.9 Hz", "8.0 Hz", "8.1 Hz", "8.2 Hz", "8.3 Hz", "8.4 Hz",
    "8.5 Hz", "8.6 Hz", "8.7 Hz", "8.8 Hz", "8.9 Hz", "9.0 Hz", "9.1 Hz", "9.2 Hz", "9.3 Hz", "9.4 Hz", "9.5 Hz", "9.6 Hz", "9.7 Hz", "9.8 Hz",
    "9.9 Hz", "10.0 Hz"
};
inline constexpr Text fxRateHz{fxRateHzNames, 100};
inline constexpr const char* oneToFiveNames[] = {
    "1", "2", "3", "4", "5"
};
inline constexpr Text oneToFive{oneToFiveNames, 5};
inline constexpr const char* chorusDelayNames[] = {
    "0.1 ms", "0.2 ms", "0.3 ms", "0.4 ms", "0.5 ms", "0.6 ms", "0.7 ms", "0.8 ms", "0.9 ms", "1.0 ms", "1.1 ms", "1.2 ms", "1.3 ms", "1.4 ms",
    "1.5 ms", "1.6 ms", "1.7 ms", "1.8 ms", "1.9 ms", "2.0 ms", "2.1 ms", "2.2 ms", "2.3 ms", "2.4 ms", "2.5 ms", "2.6 ms", "2.7 ms", "2.8 ms",
    "2.9 ms", "3.0 ms", "3.1 ms", "3.2 ms", "3.3 ms", "3.4 ms", "3.5 ms", "3.6 ms", "3.7 ms", "3.8 ms", "3.9 ms", "4.0 ms", "4.1 ms", "4.2 ms",
    "4.3 ms", "4.4 ms", "4.5 ms", "4.6 ms", "4.7 ms", "4.8 ms", "4.9 ms", "5.0 ms", "5.5 ms", "6.0 ms", "6.5 ms", "7.0 ms", "7.5 ms", "8.0 ms",
    "8.5 ms", "9.0 ms", "9.5 ms", "10 ms", "11 ms", "12 ms", "13 ms", "14 ms", "15 ms", "16 ms", "17 ms", "18 ms", "19 ms", "20 ms", "21 ms",
    "22 ms", "23 ms", "24 ms", "25 ms", "26 ms", "27 ms", "28 ms", "29 ms", "30 ms", "31 ms", "32 ms", "33 ms", "34 ms", "35 ms", "36 ms", "37 ms",
    "38 ms", "39 ms", "40 ms", "41 ms", "42 ms", "43 ms", "44 ms", "45 ms", "46 ms", "47 ms", "48 ms", "49 ms", "50 ms"
};
inline constexpr Text chorusDelay{chorusDelayNames, 100};
inline constexpr const char* feedbackNames[] = {
    "-98%", "-96%", "-94%", "-92%", "-90%", "-88%", "-86%", "-84%", "-82%", "-80%", "-78%", "-76%", "-74%", "-72%", "-70%", "-68%", "-66%", "-64%",
    "-62%", "-60%", "-58%", "-56%", "-54%", "-52%", "-50%", "-48%", "-46%", "-44%", "-42%", "-40%", "-38%", "-36%", "-34%", "-32%", "-30%", "-28%",
    "-26%", "-24%", "-22%", "-20%", "-18%", "-16%", "-14%", "-12%", "-10%", "-8%", "-6%", "-4%", "-2%", "0%", "+2%", "+4%", "+6%", "+8%", "+10%",
    "+12%", "+14%", "+16%", "+18%", "+20%", "+22%", "+24%", "+26%", "+28%", "+30%", "+32%", "+34%", "+36%", "+38%", "+40%", "+42%", "+44%", "+46%",
    "+48%", "+50%", "+52%", "+54%", "+56%", "+58%", "+60%", "+62%", "+64%", "+66%", "+68%", "+70%", "+72%", "+74%", "+76%", "+78%", "+80%", "+82%",
    "+84%", "+86%", "+88%", "+90%", "+92%", "+94%", "+96%", "+98%"
};
inline constexpr Text feedback{feedbackNames, 99};
inline constexpr const char* delayModeNames[] = {
    "NORMAL", "MIDI TEMPO", "MANUAL"
};
inline constexpr Text delayMode{delayModeNames, 3};
inline constexpr const char* delayTapNames[] = {
    "0.1 ms", "0.2 ms", "0.3 ms", "0.4 ms", "0.5 ms", "0.6 ms", "0.7 ms", "0.8 ms", "0.9 ms", "1.0 ms", "1.1 ms", "1.2 ms", "1.3 ms", "1.4 ms",
    "1.5 ms", "1.6 ms", "1.7 ms", "1.8 ms", "1.9 ms", "2.0 ms", "2.1 ms", "2.2 ms", "2.3 ms", "2.4 ms", "2.5 ms", "2.6 ms", "2.7 ms", "2.8 ms",
    "2.9 ms", "3.0 ms", "3.1 ms", "3.2 ms", "3.3 ms", "3.4 ms", "3.5 ms", "3.6 ms", "3.7 ms", "3.8 ms", "3.9 ms", "4.0 ms", "4.1 ms", "4.2 ms",
    "4.3 ms", "4.4 ms", "4.5 ms", "4.6 ms", "4.7 ms", "4.8 ms", "4.9 ms", "5.0 ms", "5.5 ms", "6.0 ms", "6.5 ms", "7.0 ms", "7.5 ms", "8.0 ms",
    "8.5 ms", "9.0 ms", "9.5 ms", "10 ms", "11 ms", "12 ms", "13 ms", "14 ms", "15 ms", "16 ms", "17 ms", "18 ms", "19 ms", "20 ms", "21 ms",
    "22 ms", "23 ms", "24 ms", "25 ms", "26 ms", "27 ms", "28 ms", "29 ms", "30 ms", "31 ms", "32 ms", "33 ms", "34 ms", "35 ms", "36 ms", "37 ms",
    "38 ms", "39 ms", "40 ms", "50 ms", "60 ms", "70 ms", "80 ms", "90 ms", "100 ms", "110 ms", "120 ms", "130 ms", "140 ms", "150 ms", "160 ms",
    "170 ms", "180 ms", "190 ms", "200 ms", "220 ms", "240 ms", "260 ms", "280 ms", "300 ms", "320 ms", "340 ms", "360 ms", "380 ms", "400 ms",
    "420 ms", "440 ms", "460 ms", "480 ms", "500 ms", "520 ms", "540 ms", "560 ms", "580 ms", "600 ms", "620 ms", "640 ms", "660 ms", "680 ms",
    "700 ms", "720 ms", "740 ms", "760 ms", "780 ms", "800 ms", "820 ms", "840 ms", "860 ms", "880 ms", "900 ms", "920 ms", "940 ms", "960 ms",
    "980 ms", "1.00 s", "1.02 s", "1.04 s", "1.06 s", "1.08 s", "1.10 s", "1.12 s", "1.14 s", "1.16 s", "1.18 s", "1.20 s", "1.22 s", "1.24 s",
    "1.26 s", "1.28 s", "1.30 s", "1.32 s", "1.34 s", "1.36 s", "1.38 s", "1.40 s", "1.42 s", "1.44 s", "1.46 s", "1.48 s", "1.50 s", "1.52 s",
    "1.54 s", "1.56 s", "1.58 s", "1.60 s", "1.62 s", "1.64 s", "1.66 s", "1.68 s", "1.70 s", "1.72 s", "1.74 s", "1.76 s", "1.78 s", "1.80 s",
    "1.82 s", "1.84 s", "1.86 s", "1.88 s", "1.90 s", "1.92 s", "1.94 s", "1.96 s", "1.98 s", "2.00 s", "2.02 s", "2.04 s", "2.06 s", "2.08 s",
    "2.10 s", "2.12 s", "2.14 s", "2.16 s", "2.18 s", "2.20 s", "2.22 s", "2.24 s", "2.26 s", "2.28 s", "2.30 s", "2.32 s", "2.34 s", "2.36 s",
    "2.38 s", "2.40 s", "2.42 s", "2.44 s", "2.46 s", "2.48 s", "2.50 s", "2.52 s", "2.54 s", "2.56 s", "2.58 s", "2.60 s", "2.62 s", "2.64 s",
    "2.66 s", "2.68 s", "2.70 s", "2.72 s", "2.74 s", "2.76 s", "2.78 s", "2.80 s", "2.82 s", "2.84 s", "2.86 s", "2.88 s", "2.90 s", "2.92 s",
    "2.94 s", "2.96 s", "2.98 s", "3.00 s", "1/16", "1/8T", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/1"
};
inline constexpr Text delayTap{delayTapNames, 256};
inline constexpr const char* reverbTypeNames[] = {
    "ROOM1", "ROOM2", "HALL1", "HALL2", "HALL3", "HALL4", "GATE", "REVERSE", "FLYING1", "FLYING2"
};
inline constexpr Text reverbType{reverbTypeNames, 10};
inline constexpr const char* preDelayNames[] = {
    "0 ms", "1 ms", "2 ms", "3 ms", "4 ms", "5 ms", "6 ms", "7 ms", "8 ms", "9 ms", "10 ms", "11 ms", "12 ms", "13 ms", "14 ms", "15 ms", "16 ms",
    "17 ms", "18 ms", "19 ms", "20 ms", "21 ms", "22 ms", "23 ms", "24 ms", "25 ms", "26 ms", "27 ms", "28 ms", "29 ms", "30 ms", "31 ms", "32 ms",
    "33 ms", "34 ms", "35 ms", "36 ms", "37 ms", "38 ms", "39 ms", "40 ms", "41 ms", "42 ms", "43 ms", "44 ms", "45 ms", "46 ms", "47 ms", "48 ms",
    "49 ms", "50 ms", "51 ms", "52 ms", "53 ms", "54 ms", "55 ms", "56 ms", "57 ms", "58 ms", "59 ms", "60 ms", "61 ms", "62 ms", "63 ms", "64 ms",
    "65 ms", "66 ms", "67 ms", "68 ms", "69 ms", "70 ms", "71 ms", "72 ms", "73 ms", "74 ms", "75 ms", "76 ms", "77 ms", "78 ms", "79 ms", "80 ms",
    "81 ms", "82 ms", "83 ms", "84 ms", "85 ms", "86 ms", "87 ms", "88 ms", "89 ms", "90 ms", "91 ms", "92 ms", "93 ms", "94 ms", "95 ms", "96 ms",
    "97 ms", "98 ms", "99 ms", "100 ms", "101 ms", "102 ms", "103 ms", "104 ms", "105 ms", "106 ms", "107 ms", "108 ms", "109 ms", "110 ms",
    "111 ms", "112 ms", "113 ms", "114 ms", "115 ms", "116 ms", "117 ms", "118 ms", "119 ms", "120 ms"
};
inline constexpr Text preDelay{preDelayNames, 121};
inline constexpr const char* hfDampNames[] = {
    "500 Hz", "630 Hz", "800 Hz", "1 kHz", "1.25 kHz", "1.6 kHz", "2 kHz", "2.5 kHz", "3.15 kHz", "4 kHz", "5 kHz", "6.3 kHz", "8 kHz", "10 kHz",
    "12.5 kHz", "16 kHz", "BYPASS"
};
inline constexpr Text hfDamp{hfDampNames, 17};
inline constexpr const char* reverbTimeNames[] = {
    "0.1 s", "0.2 s", "0.3 s", "0.4 s", "0.5 s", "0.6 s", "0.7 s", "0.8 s", "0.9 s", "1.0 s", "1.1 s", "1.2 s", "1.3 s", "1.4 s", "1.5 s", "1.6 s",
    "1.7 s", "1.8 s", "1.9 s", "2.0 s", "2.1 s", "2.2 s", "2.3 s", "2.4 s", "2.5 s", "2.6 s", "2.7 s", "2.8 s", "2.9 s", "3.0 s", "3.1 s", "3.2 s",
    "3.3 s", "3.4 s", "3.5 s", "3.6 s", "3.7 s", "3.8 s", "3.9 s", "4.0 s", "4.1 s", "4.2 s", "4.3 s", "4.4 s", "4.5 s", "4.6 s", "4.7 s", "4.8 s",
    "4.9 s", "5.0 s", "5.1 s", "5.2 s", "5.3 s", "5.4 s", "5.5 s", "5.6 s", "5.7 s", "5.8 s", "5.9 s", "6.0 s", "6.1 s", "6.2 s", "6.3 s", "6.4 s",
    "6.5 s", "6.6 s", "6.7 s", "6.8 s", "6.9 s", "7.0 s", "7.1 s", "7.2 s", "7.3 s", "7.4 s", "7.5 s", "7.6 s", "7.7 s", "7.8 s", "7.9 s", "8.0 s",
    "8.5 s", "9.0 s", "9.5 s", "10.0 s", "10.5 s", "11.0 s", "11.5 s", "12.0 s", "12.5 s", "13.0 s", "13.5 s", "14.0 s", "14.5 s", "15.0 s",
    "15.5 s", "16.0 s", "17.0 s", "18.0 s", "19.0 s", "20.0 s"
};
inline constexpr Text reverbTime{reverbTimeNames, 100};
inline constexpr const char* octaveSwitchNames[] = {
    "-1", "0", "+1"
};
inline constexpr Text octaveSwitch{octaveSwitchNames, 3};
inline constexpr const char* waveSourceNames[] = {
    "INT", "CARD", "EXP"
};
inline constexpr Text waveSource{waveSourceNames, 3};
inline constexpr const char* oneToEightNames[] = {
    "1", "2", "3", "4", "5", "6", "7", "8"
};
inline constexpr Text oneToEight{oneToEightNames, 8};
inline constexpr const char* fxmDepthNames[] = {
    "OFF", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24",
    "25", "26", "27", "28", "29", "30", "31", "32", "33", "34", "35", "36", "37", "38", "39", "40", "41", "42", "43", "44", "45", "46", "47", "48",
    "49", "50", "51", "52", "53", "54", "55", "56", "57", "58", "59", "60", "61", "62", "63", "64", "65", "66", "67", "68", "69", "70", "71", "72",
    "73", "74", "75", "76", "77", "78", "79", "80", "81", "82", "83", "84", "85", "86", "87", "88", "89", "90", "91", "92", "93", "94", "95", "96",
    "97", "98", "99", "100"
};
inline constexpr Text fxmDepth{fxmDepthNames, 101};
inline constexpr const char* toneDelayModeNames[] = {
    "NORMAL", "HOLD", "K-OFF N", "K-OFF D", "PLAYMATE"
};
inline constexpr Text toneDelayMode{toneDelayModeNames, 5};
inline constexpr const char* toneDelayTimeNames[] = {
    "0 ms", "10 ms", "20 ms", "30 ms", "40 ms", "50 ms", "60 ms", "70 ms", "80 ms", "90 ms", "100 ms", "110 ms", "120 ms", "130 ms", "140 ms",
    "150 ms", "160 ms", "170 ms", "180 ms", "190 ms", "200 ms", "210 ms", "220 ms", "230 ms", "240 ms", "250 ms", "260 ms", "270 ms", "280 ms",
    "290 ms", "300 ms", "310 ms", "320 ms", "330 ms", "340 ms", "350 ms", "360 ms", "370 ms", "380 ms", "390 ms", "400 ms", "410 ms", "420 ms",
    "430 ms", "440 ms", "450 ms", "460 ms", "470 ms", "480 ms", "490 ms", "500 ms", "510 ms", "520 ms", "530 ms", "540 ms", "550 ms", "560 ms",
    "570 ms", "580 ms", "590 ms", "600 ms", "610 ms", "620 ms", "630 ms", "640 ms", "650 ms", "660 ms", "670 ms", "680 ms", "690 ms", "700 ms",
    "710 ms", "720 ms", "730 ms", "740 ms", "750 ms", "760 ms", "770 ms", "780 ms", "790 ms", "800 ms", "810 ms", "820 ms", "830 ms", "840 ms",
    "850 ms", "860 ms", "870 ms", "880 ms", "890 ms", "900 ms", "910 ms", "920 ms", "930 ms", "940 ms", "950 ms", "960 ms", "970 ms", "980 ms",
    "990 ms", "1.0 s", "1.1 s", "1.2 s", "1.3 s", "1.4 s", "1.5 s", "1.6 s", "1.7 s", "1.8 s", "1.9 s", "2.0 s", "2.1 s", "2.2 s", "2.3 s", "2.4 s",
    "2.5 s", "2.6 s", "2.7 s", "2.8 s", "2.9 s", "3.0 s", "3.2 s", "3.4 s", "3.6 s", "3.8 s", "4.0 s", "4.5 s", "5.0 s"
};
inline constexpr Text toneDelayTime{toneDelayTimeNames, 128};
inline constexpr const char* pitchKeyFollowNames[] = {
    "-100", "-50", "-20", "-10", "-5", "0", "+5", "+10", "+20", "+50", "+98", "+99", "+100", "+101", "+102", "+150", "+200"
};
inline constexpr Text pitchKeyFollow{pitchKeyFollowNames, 17};
inline constexpr const char* filterModeNames[] = {
    "HPF", "BPF", "LPF"
};
inline constexpr Text filterMode{filterModeNames, 3};
inline constexpr const char* tvfKeyFollowNames[] = {
    "-100", "-90", "-80", "-70", "-60", "-50", "-40", "-30", "-20", "-10", "0", "+5", "+10", "+15", "+20", "+25", "+30", "+35", "+40", "+45", "+50",
    "+55", "+60", "+65", "+70", "+75", "+80", "+85", "+90", "+95", "+100", "+105", "+110", "+115", "+120", "+125", "+130", "+135", "+140", "+145",
    "+150"
};
inline constexpr Text tvfKeyFollow{tvfKeyFollowNames, 41};
inline constexpr const char* biasDirectionNames[] = {
    "UPPER", "LOWER", "UP&LOW"
};
inline constexpr Text biasDirection{biasDirectionNames, 3};
inline constexpr const char* panKeyFollowNames[] = {
    "-100", "-70", "-50", "-40", "-30", "-20", "-10", "0", "+10", "+20", "+30", "+40", "+50", "+70", "+100"
};
inline constexpr Text panKeyFollow{panKeyFollowNames, 15};
inline constexpr const char* velocityCurveNames[] = {
    "1", "2", "3", "4", "5", "6", "7"
};
inline constexpr Text velocityCurve{velocityCurveNames, 7};
inline constexpr const char* lfoWaveformNames[] = {
    "TRI", "SIN", "SAW", "SQU", "TRP", "S&H", "RND", "CHS"
};
inline constexpr Text lfoWaveform{lfoWaveformNames, 8};
inline constexpr const char* lfoDelayNames[] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16", "17", "18", "19", "20", "21", "22", "23", "24", "25",
    "26", "27", "28", "29", "30", "31", "32", "33", "34", "35", "36", "37", "38", "39", "40", "41", "42", "43", "44", "45", "46", "47", "48", "49",
    "50", "51", "52", "53", "54", "55", "56", "57", "58", "59", "60", "61", "62", "63", "64", "65", "66", "67", "68", "69", "70", "71", "72", "73",
    "74", "75", "76", "77", "78", "79", "80", "81", "82", "83", "84", "85", "86", "87", "88", "89", "90", "91", "92", "93", "94", "95", "96", "97",
    "98", "99", "100", "REL"
};
inline constexpr Text lfoDelay{lfoDelayNames, 102};
inline constexpr const char* lfoOffsetNames[] = {
    "+", "0", "-"
};
inline constexpr Text lfoOffset{lfoOffsetNames, 3};
inline constexpr const char* ctrlDestNames[] = {
    "PITCH", "CUTOFF", "RES", "LEVEL", "P-LFO1", "P-LFO2", "F-LFO1", "F-LFO2", "A-LFO1", "A-LFO2", "LFO1-R", "LFO2-R"
};
inline constexpr Text ctrlDest{ctrlDestNames, 12};
inline constexpr int waveCount = 195;
inline constexpr const char* waveNames[waveCount] = {
    "Syn Saw 1", "Syn Saw 2", "FAT Saw", "FAT Square", "Syn Pulse1", "Syn Pulse2", "Syn Pulse3", "Syn Pulse4", "Syn Pulse5", "Pulse Mod", "Triangle",
    "Syn Sine", "Soft Pad", "Wire Str", "MIDI Clav", "Spark Vox1", "Spark Vox2", "Syn Sax", "Clav Wave", "Cello Wave", "BrightDigi", "Cutters",
    "Syn Bass", "Rad Hose", "Vocal Wave", "Wally Wave", "Brusky lp", "Digiwave", "Can Wave 1", "Can Wave 2", "EML 5th", "Wave Scan", "Nasty",
    "Wave Table", "Fine Wine", "Funk Bass1", "Funk Bass2", "Strat Sust", "Harp Harm", "Full Organ", "Full Draw", "Doo", "ZZZ Vox", "Org Vox",
    "Male Vox", "Kalimba", "Xylo", "Marim Wave", "Log Drum", "AgogoBells", "Bottle Hit", "Gamelan 1", "Gamelan 2", "Gamelan 3", "Tabla", "Pole lp",
    "Pluck Harp", "Nylon Str", "Hooky", "Muters", "Klack Wave", "Crystal", "Digi Bell", "FingerBell", "Digi Chime", "Bell Wave", "Org Bell",
    "Scrape Gut", "Start Atk", "Hellow Bs", "Piano Atk", "EP Hard", "Clear Keys", "EP Distone", "Flute Push", "Shami", "Wood Crak", "Klmba Atk",
    "Block", "Org Atk 1", "Org Atk 2", "Cowbell", "Sm Metal", "StrikePole", "Pizz", "Switch", "Tuba Slap", "Plink", "Plunk", "EP Atk", "TVF_Trig",
    "Flute Tone", "Pan Pipe", "BottleBlow", "Shaku Atk", "FlugelWave", "French", "WhiteNoise", "Pink Noise", "Pitch Wind", "Vox Noise1",
    "Vox Noise2", "CrunchWind", "ThroatWind", "Metal Wind", "Windago", "Anklungs", "Wind Chime", "Ac Piano 1", "SA Rhodes 1", "SA Rhodes 2",
    "E.Piano 1", "E.Piano 2", "Clav 1", "Organ 1", "Jazz Organ", "Pipe Organ", "Nylton GTR", "6STR GTR", "GTR HARM", "Mute GTR 1", "Pop Strat",
    "Stratus", "SYN GTR", "Harp 1", "Pick Bass", "E.Bass", "Fretless 1", "Upright BS", "Slap Bass 1", "Slap & Pop", "Slap Bass 2", "Slap Bass 3",
    "Flute 1", "Trumpet 1", "Trombone 1", "Harmon Mute1", "Alto Sax 1", "Tenor Sax 1", "Blow Pipe", "Trumpet SECT", "Strings", "SYN VOX 1",
    "SYN VOX 2", "Org Vox 2", "Pop Voice", "Fantasynth", "Fanta Bell", "Vibes", "Steel Drums", "MMM Vox", "Lead Wave", "Feedbackwave", "Rattles",
    "Tin Wave", "Spectrum 1", "Solid Kick", "Room Kick", "808 K Long", "Hard SN", "808 SN", "90's SN", "Bigshot SN", "Power SN", "Power Tom",
    "Closed HH1", "Closed HH2", "Open HH", "Crash Cym", "Ride Cym", "808 Claps", "Maraca", "Cabasa Up", "CabasaDown", "Slpa Cga", "Mute Cga 1",
    "Mute Cga 2", "Hi Conga", "Lo Conga", "Snaps", "Tambourine", "Cowbell 2", "Saw +DC", "Sqr +DC", "Pulse1 +DC", "Pulse2 +DC", "Pulse3 +DC",
    "Pulse4 +DC", "Pulse5 +DC", "Triangle +DC", "Sine +DC", "Loop 1", "Loop 2", "Loop 3", "Loop 4"
};

}  // namespace jd
