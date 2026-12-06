// SPDX-License-Identifier: GPL-3.0-or-later
/// @file
/// @brief The touch panel (Panel.hpp), core 1. Immediate mode: every frame draws the page into
/// the 8-bit framebuffer and notes where its touchable parts are; the next touch is matched
/// against those. Only the 8-line bands that changed go to the screen.
#include "Panel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/time.h"
#include "pico/util/queue.h"
#include "provs/engine.h"
#include "vs_params.h"

extern "C" {
#include "gfx.h"
#include "lcd.h"
#include "touch.h"
}

namespace prophet::panel {

namespace {

static_assert(fieldCount == provs::Engine::kVsFields, "the edit buffer's size");

// ---- core 0 <-> core 1 ------------------------------------------------------------------------
State slots[2];
volatile std::uint32_t seq = 0;
struct Msg { std::uint8_t b[3]; std::uint8_t n; };
queue_t queue;
volatile bool running = false;

State latest() {
    State s;
    for (;;) {
        const std::uint32_t a = seq;
        __dmb();
        s = slots[a & 1];
        __dmb();
        if (seq == a) return s;
    }
}

std::uint32_t nowMs() { return to_ms_since_boot(get_absolute_time()); }

// ---- what the panel shows and holds -------------------------------------------------------------
enum Page { pgJoy, pgOsc, pgEnv, pgFilt, pgLfo, pgCount };
const char* const kPageName[pgCount] = {"JOY", "OSC", "ENV", "FILT", "LFO"};

// colours beyond gfx.h's
constexpr std::uint8_t C_AMBER = 16, C_AMBER_DIM = 17, C_GREEN_DIM = 18, C_CURVE_FILL = 19, C_REC = 20;

State st;
std::uint8_t fields[fieldCount];        // the edit buffer as the panel shows it
std::uint32_t lastEditMs = 0;           // a local edit wins over core 0's copy for a moment
int page = pgJoy;
int envSel = 0;                         // 0 filter, 1 amp, 2 mix

void send(std::uint8_t a, std::uint8_t b, std::uint8_t c, int n = 3) {
    Msg m{{a, b, c}, static_cast<std::uint8_t>(n)};
    queue_try_add(&queue, &m);
}
void sendNrpn(int number, int msb7, int lsb7 = -1) {
    const std::uint8_t cc = static_cast<std::uint8_t>(0xB0 | (st.channel & 15));
    send(cc, 99, static_cast<std::uint8_t>(number >> 7));
    send(cc, 98, static_cast<std::uint8_t>(number & 127));
    if (lsb7 >= 0) send(cc, 38, static_cast<std::uint8_t>(lsb7));
    send(cc, 6, static_cast<std::uint8_t>(msb7));
}
void sendParam(const vs::ParamDef& p) {
    const int n = vs::paramMidiNumber(p);
    if (n < 0) return;
    const int pos = vs::paramSlider(p, fields);
    sendNrpn(n, pos >> 1, (pos & 1) << 6);
    lastEditMs = nowMs();
}
void sendSetting(int n, int v) { sendNrpn((16 << 7) | n, v); }
void sendProgram(int bank, int program) {
    send(static_cast<std::uint8_t>(0xB0 | (st.channel & 15)), 32, static_cast<std::uint8_t>(bank));
    send(static_cast<std::uint8_t>(0xC0 | (st.channel & 15)), static_cast<std::uint8_t>(program), 0, 2);
}

// ---- parameters by group and name ---------------------------------------------------------------
int findParam(const char* group, const char* name) {
    for (int g = 0; g < vs::groupCount(); ++g) {
        if (std::strcmp(vs::groupName(g), group) != 0) continue;
        const int end = g + 1 < vs::groupCount() ? vs::groupFirst(g + 1) : vs::paramCount();
        for (int i = vs::groupFirst(g); i < end; ++i)
            if (vs::param(i).name && std::strcmp(vs::param(i).name, name) == 0) return i;
    }
    return -1;
}

int value(int index) {          // the parameter's value in its own units (min..max)
    if (index < 0) return 0;
    const vs::ParamDef& p = vs::param(index);
    const std::uint8_t f = fields[p.field];
    switch (p.kind) {
    case vs::Kind::Bit: return (f & p.bit) ? 1 : 0;
    case vs::Kind::Signed7: return static_cast<int>(static_cast<std::int8_t>(static_cast<std::uint8_t>(f << 1))) >> 1;
    case vs::Kind::Signed8: return static_cast<std::int8_t>(f);
    default: return f;
    }
}

void setValue(int index, int v) {
    if (index < 0) return;
    const vs::ParamDef& p = vs::param(index);
    v = v < p.min ? p.min : v > p.max ? p.max : v;
    const int d = v - value(index);
    if (d && vs::paramStep(p, fields, d)) sendParam(p);
}

struct Ids {
    int wave[4], coarse[4], fine[4];
    int cutoff, reso, envAmt, keyAmt, keyFilt, velFenv, lfo1Filt, lfo2Filt, presFilt;
    int envRate[3][5], envLevel[3][5], envLoop[3], envRepeat[3], vcaLevel;
    int mixX[5], mixY[5];
    int lfoShape[2], lfoRate[2], lfoAmount[2], lfoDest[2][10];
} id;

void findIds() {
    const char* abcd = "ABCD";
    for (int i = 0; i < 4; ++i) {
        char n[12];
        std::snprintf(n, sizeof n, "Wave %c", abcd[i]);
        id.wave[i] = findParam("OSC", n);
        std::snprintf(n, sizeof n, "Coarse %c", abcd[i]);
        id.coarse[i] = findParam("OSC", n);
        std::snprintf(n, sizeof n, "Fine %c", abcd[i]);
        id.fine[i] = findParam("OSC", n);
    }
    id.cutoff = findParam("FILTER", "Cutoff");
    id.reso = findParam("FILTER", "Reso");
    id.envAmt = findParam("FILTER", "Env Amt");
    id.keyAmt = findParam("KEYBOARD", "Amount");
    id.keyFilt = findParam("KEYBOARD", "Filter");
    id.velFenv = findParam("VELOCITY", "Filt Env");
    id.lfo1Filt = findParam("LFO 1", "Filter");
    id.lfo2Filt = findParam("LFO 2", "Filter");
    id.presFilt = findParam("PRESSURE", "Filter");
    const char* envGroup[3] = {"FILTER ENV", "AMP ENV", "MIX ENV"};
    const char* rates[5] = {"Rate 1", "Rate 2", "Rate 3", "Rate 4", "Rate 4A"};
    for (int e = 0; e < 3; ++e) {
        for (int k = 0; k < 5; ++k) {
            id.envRate[e][k] = findParam(envGroup[e], rates[k]);
            char n[12];
            std::snprintf(n, sizeof n, "Level %d", k);
            id.envLevel[e][k] = findParam(envGroup[e], n);
        }
        id.envLoop[e] = findParam(envGroup[e], "Loop");
        id.envRepeat[e] = findParam(envGroup[e], "Repeat");
    }
    id.vcaLevel = findParam("AMP ENV", "VCA Lvl");
    for (int k = 0; k < 5; ++k) {
        char n[8];
        std::snprintf(n, sizeof n, "X %d", k);
        id.mixX[k] = findParam("MIX ENV", n);
        std::snprintf(n, sizeof n, "Y %d", k);
        id.mixY[k] = findParam("MIX ENV", n);
    }
    const char* dests[10] = {"Freq A", "Freq B", "Freq C", "Freq D", "Filter",
                             "Mix A-C", "Mix B-D", nullptr, nullptr, "Pan"};
    for (int l = 0; l < 2; ++l) {
        const char* g = l ? "LFO 2" : "LFO 1";
        id.lfoShape[l] = findParam(g, "Shape");
        id.lfoRate[l] = findParam(g, "Rate");
        id.lfoAmount[l] = findParam(g, "Amount");
        for (int k = 0; k < 10; ++k) id.lfoDest[l][k] = dests[k] ? findParam(g, dests[k]) : -1;
        id.lfoDest[l][7] = findParam(g, l ? "LFO1 Rate" : "LFO2 Rate");
        id.lfoDest[l][8] = findParam(g, l ? "LFO1 Amt" : "LFO2 Amt");
    }
}

// ---- touchable parts --------------------------------------------------------------------------
enum HitKind { hNone, hParam, hButton, hPad, hEnvPoint, hMixPoint, hTab };
struct Hit { short x, y, w, h; HitKind kind; int a; };
Hit hits[96];
int hitCount = 0;
void hit(int x, int y, int w, int h, HitKind k, int a) {
    if (hitCount < static_cast<int>(sizeof hits / sizeof hits[0]))
        hits[hitCount++] = Hit{static_cast<short>(x), static_cast<short>(y), static_cast<short>(w),
                               static_cast<short>(h), k, a};
}

enum Button {
    bPrev, bNext, bBank, bRec, bPlay, bMode, bLen, bCentre, bEnvSel0, bEnvSel1, bEnvSel2,
};

// ---- drawing helpers ----------------------------------------------------------------------------
void pixel(int x, int y, std::uint8_t c) {
    if (x >= 0 && x < LCD_W && y >= 0 && y < LCD_H) gfx_fb[y][x] = c;
}
void line(int x0, int y0, int x1, int y1, std::uint8_t c) {
    int dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void dashed(int x0, int y0, int x1, int y1, std::uint8_t c) {
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    for (int i = 0; i <= n; ++i)
        if ((i / 3) % 2 == 0) pixel(x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1), c);
}
void dot(int x, int y, int r, std::uint8_t c) { gfx_fill(x - r, y - r, 2 * r + 1, 2 * r + 1, c); }

void button(int x, int y, int w, int h, const char* label, int action, std::uint8_t bg = C_KEY,
            std::uint8_t fg = C_TEXT) {
    gfx_fill(x, y, w, h, bg);
    gfx_rect(x, y, w, h, C_GRID);
    const int s = gfx_text_w(label, 2) <= w - 6 && h >= 22 ? 2 : 1;
    gfx_text_center(x, y + (h - 7 * s) / 2, w, label, fg, s);
    hit(x, y, w, h, hButton, action);
}

int grabbedParam = -1;

/// A parameter: name, value, a bar for a position. Drag up and down to change, tap an enum or
/// a switch to step it.
void paramBox(int x, int y, int w, int h, int index, const char* label = nullptr) {
    if (index < 0) return;
    const vs::ParamDef& p = vs::param(index);
    char text[16];
    float norm = -1.f;
    vs::paramFormat(p, fields, text, sizeof text, &norm);
    const bool on = p.kind == vs::Kind::Bit && value(index);
    const std::uint8_t bg = grabbedParam == index ? C_SEL : on ? C_OK : C_PANEL;
    gfx_fill(x, y, w, h, bg);
    gfx_rect(x, y, w, h, C_GRID);
    const char* name = label ? label : p.name;
    if (p.kind == vs::Kind::Bit) {
        gfx_text_center(x, y + (h - 7) / 2, w, name, on ? C_BG : C_DIM, 1);
    } else {
        gfx_text(x + 3, y + 3, name, C_DIM, 1);
        const int s = h >= 26 && gfx_text_w(text, 2) <= w - 4 ? 2 : 1;
        gfx_text_center(x, y + h - 4 - 7 * s - (norm >= 0.f ? 2 : 0), w, text, C_TEXT, s);
        if (norm >= 0.f) gfx_fill(x + 2, y + h - 4, static_cast<int>(norm * static_cast<float>(w - 4)), 2, C_ACCENT);
    }
    hit(x, y, w, h, hParam, index);
}

// ---- waves --------------------------------------------------------------------------------------
std::int16_t waveCache[4][provs::Engine::kWaveSamples];
int waveCached[4] = {-1, -1, -1, -1};
const std::int16_t* waveOf(int osc) {
    const int w = value(id.wave[osc]);
    if (waveCached[osc] != w) {
        provs::Engine::waveSamples(w, waveCache[osc]);
        waveCached[osc] = w;
    }
    return waveCache[osc];
}
void drawWave(int x, int y, int w, int h, int osc, std::uint8_t c) {
    const int mid = y + h / 2;
    gfx_hline(x, mid, w, C_GRID);
    if (value(id.wave[osc]) == provs::kNoiseWave) {
        std::uint32_t r = 12345;
        for (int i = 0; i < w; ++i) {
            r = r * 1103515245u + 12345u;
            gfx_vline(x + i, mid, mid + static_cast<int>((r >> 16) % static_cast<unsigned>(h)) - h / 2, c);
        }
        return;
    }
    const std::int16_t* s = waveOf(osc);
    int py = 0;
    for (int i = 0; i < w; ++i) {
        const int v = s[i * provs::Engine::kWaveSamples / w];
        int yy = mid - v * (h / 2 - 1) / 2048;
        yy = yy < y ? y : yy >= y + h ? y + h - 1 : yy;
        if (i) line(x + i - 1, py, x + i, yy, c);
        py = yy;
    }
}

// ---- the joystick and its recorder -------------------------------------------------------------
constexpr int padX = 4, padY = 26, padS = 180;
constexpr int recMax = 512;              // free: 20 ms a point, 10.24 s; sync: a point a clock
constexpr int recFreeMs = 20;
struct Recorder {
    std::int8_t x[recMax], y[recMax];
    int len = 0;
    bool sync = false;
    int bars = 1;                        // sync: 1, 2 or 4 bars of 96 clocks
    enum { idle, armed, recording } state = idle;
    bool playing = false;
    std::uint32_t t0 = 0;                // free: ms at index 0; sync: the clock at index 0
    int filled = 0;                      // recording: points written
} rec;

bool fingerOnPad = false;
int fingerX = 0, fingerY = 0;            // -64..+64
int outX = 0, outY = 0, sentX = 1000, sentY = 1000;
std::uint32_t sentMs = 0;

void recUpdate(std::uint32_t now) {
    const std::uint32_t clk = midiClock;
    if (rec.state == Recorder::armed) {
        if (!rec.sync && fingerOnPad) {
            rec.state = Recorder::recording;
            rec.t0 = now;
            rec.filled = 0;
        } else if (rec.sync && midiRunning && clk % 96u == 0u) {     // the next bar
            rec.state = Recorder::recording;
            rec.t0 = clk;
            rec.filled = 0;
        }
    }
    if (rec.state == Recorder::recording) {
        // catch up with the points that came due while the screen was being drawn
        const int due = rec.sync ? static_cast<int>(clk - rec.t0) + 1
                                 : static_cast<int>((now - rec.t0) / recFreeMs) + 1;
        const int limit = rec.sync ? rec.bars * 96 : recMax;
        while (rec.filled < due && rec.filled < limit) {
            rec.x[rec.filled] = static_cast<std::int8_t>(outX);
            rec.y[rec.filled] = static_cast<std::int8_t>(outY);
            ++rec.filled;
        }
        if (rec.filled >= limit) {
            rec.len = limit;
            rec.state = Recorder::idle;
            rec.playing = true;
        }
    }
    // what the joystick is: the finger, else the recording, else where it was left
    if (fingerOnPad) {
        outX = fingerX;
        outY = fingerY;
    } else if (rec.playing && rec.len > 0 && rec.state == Recorder::idle) {
        const int i = rec.sync ? static_cast<int>((clk - rec.t0) % static_cast<std::uint32_t>(rec.len))
                               : static_cast<int>(((now - rec.t0) / recFreeMs) % static_cast<std::uint32_t>(rec.len));
        outX = rec.x[i];
        outY = rec.y[i];
    }
    if ((outX != sentX || outY != sentY) && now - sentMs >= 15) {
        if (outX != sentX) sendSetting(12, outX + 64 > 127 ? 127 : outX + 64);
        if (outY != sentY) sendSetting(13, outY + 64 > 127 ? 127 : outY + 64);
        sentX = outX;
        sentY = outY;
        sentMs = now;
    }
}

void recStop() {
    if (rec.state == Recorder::recording) {
        rec.len = rec.filled;
        rec.playing = rec.len > 0;
        if (!rec.sync) rec.t0 = nowMs();
    }
    rec.state = Recorder::idle;
}

// tempo from the clock: counted over a second
float bpm = 0.f;
std::uint32_t bpmClock = 0, bpmMs = 0;

// ---- pages --------------------------------------------------------------------------------------
void drawJoy() {
    const int cx = padX + padS / 2, cy = padY + padS / 2, half = padS / 2 - 8;
    gfx_fill(padX, padY, padS, padS, C_PANEL);
    gfx_rect(padX, padY, padS, padS, C_GRID);
    dashed(cx - half, cy, cx, cy - half, C_GRID);
    dashed(cx, cy - half, cx + half, cy, C_GRID);
    dashed(cx + half, cy, cx, cy + half, C_GRID);
    dashed(cx, cy + half, cx - half, cy, C_GRID);
    gfx_hline(cx - 4, cy, 9, C_GRID);
    gfx_vline(cx, cy - 4, cy + 4, C_GRID);
    // the four waves at their corners of the diamond: A left, B top, C right, D bottom
    const int wx[4] = {padX + 4, cx - 20, padX + padS - 44, cx - 20};
    const int wy[4] = {cy - 30, padY + 4, cy - 30, padY + padS - 22};
    for (int i = 0; i < 4; ++i) {
        char t[8];
        std::snprintf(t, sizeof t, "%c%d", "ABCD"[i], value(id.wave[i]));
        gfx_text(wx[i], wy[i] + (i == 3 ? -9 : 20), t, C_AMBER, 1);
        drawWave(wx[i], wy[i], 40, 18, i, C_AMBER_DIM);
    }
    // the recording's path, then the stick
    if (rec.len > 1 && rec.state == Recorder::idle)
        for (int i = 1; i < rec.len; ++i)
            pixel(cx + rec.x[i] * half / 64, cy + rec.y[i] * half / 64, C_GREEN_DIM);
    const int jx = cx + outX * half / 64, jy = cy + outY * half / 64;
    line(cx, cy, jx, jy, C_AMBER);
    dot(jx, jy, 5, fingerOnPad ? C_WHITE : C_AMBER);
    hit(padX, padY, padS, padS, hPad, 0);

    // the recorder
    const int bx = 192, bw = 124;
    const bool blink = (nowMs() / 250) & 1;
    const char* recLabel = rec.state == Recorder::recording ? "REC  *"
                           : rec.state == Recorder::armed ? (rec.sync ? "ARMED: BAR" : "ARMED: TOUCH")
                                                          : "REC";
    button(bx, 26, bw, 28, recLabel, bRec,
           rec.state == Recorder::recording ? C_REC : rec.state == Recorder::armed && blink ? C_REC : C_KEY);
    button(bx, 58, bw, 28, rec.playing ? "STOP" : "PLAY", bPlay, rec.playing ? C_OK : C_KEY,
           rec.playing ? C_BG : C_TEXT);
    button(bx, 90, bw, 28, rec.sync ? "MIDI SYNC" : "FREE", bMode);
    char len[20];
    if (rec.sync)
        std::snprintf(len, sizeof len, "%d BAR%s", rec.bars, rec.bars > 1 ? "S" : "");
    else
        std::snprintf(len, sizeof len, "%d.%02d S", rec.len * recFreeMs / 1000, rec.len * recFreeMs / 10 % 100);
    button(bx, 122, bw, 28, len, bLen);
    button(bx, 154, bw, 28, "CENTRE", bCentre);
    char clk[24];
    if (midiRunning && bpm > 0.f)
        std::snprintf(clk, sizeof clk, "CLOCK %d BPM", static_cast<int>(bpm + 0.5f));
    else
        std::snprintf(clk, sizeof clk, midiRunning ? "CLOCK" : "NO CLOCK");
    gfx_text(bx + 2, 188, clk, midiRunning ? C_OK : C_DIM, 1);
    char pos[24];
    std::snprintf(pos, sizeof pos, "X %+d  Y %+d", outX, outY);
    gfx_text(bx + 2, 200, pos, C_DIM, 1);
}

void drawOsc() {
    for (int i = 0; i < 4; ++i) {
        const int y = 26 + i * 47;
        char l[2] = {"ABCD"[i], 0};
        gfx_text(4, y + 13, l, C_AMBER, 3);
        gfx_fill(24, y, 130, 43, C_PANEL);
        gfx_rect(24, y, 130, 43, C_GRID);
        drawWave(25, y + 1, 128, 41, i, C_AMBER);
        hit(24, y, 130, 43, hParam, id.wave[i]);        // drag the picture: the wave number
        paramBox(158, y, 52, 43, id.wave[i], "WAVE");
        paramBox(212, y, 52, 43, id.coarse[i], "COARSE");
        paramBox(266, y, 52, 43, id.fine[i], "FINE");
    }
}

// The time a rate stands for, drawn: wider for a higher rate, all segments squeezed to fit.
int segW(int rate) { return 6 + rate * rate / 60; }

int envPointX[5], envPointY[5];

void drawEnv() {
    const char* names[3] = {"FILTER", "AMP", "MIX"};
    for (int e = 0; e < 3; ++e)
        button(4 + e * 105, 26, 102, 20, names[e], bEnvSel0 + e, envSel == e ? C_SEL : C_KEY);
    const int gx = 4, gy = 50, gw = 312, gh = 92;
    gfx_fill(gx, gy, gw, gh, C_PANEL);
    gfx_rect(gx, gy, gw, gh, C_GRID);

    if (envSel < 2) {
        int lv[5];
        for (int k = 0; k < 5; ++k) lv[k] = id.envLevel[envSel][k] >= 0 ? value(id.envLevel[envSel][k]) : 0;
        int w[4];
        for (int k = 0; k < 4; ++k) w[k] = segW(value(id.envRate[envSel][k]));
        const int hold = 36;
        int total = w[0] + w[1] + w[2] + hold + w[3];
        const float sc = total > gw - 12 ? static_cast<float>(gw - 12) / static_cast<float>(total) : 1.f;
        int x = gx + 6;
        const auto Y = [&](int level) { return gy + gh - 6 - level * (gh - 12) / 99; };
        envPointX[0] = x;
        for (int k = 1; k <= 3; ++k) envPointX[k] = envPointX[k - 1] + static_cast<int>(static_cast<float>(w[k - 1]) * sc);
        const int holdEnd = envPointX[3] + static_cast<int>(hold * sc);
        envPointX[4] = holdEnd + static_cast<int>(static_cast<float>(w[3]) * sc);
        for (int k = 0; k < 5; ++k) envPointY[k] = Y(lv[k]);
        for (int k = 0; k < 3; ++k) line(envPointX[k], envPointY[k], envPointX[k + 1], envPointY[k + 1], C_AMBER);
        line(envPointX[3], envPointY[3], holdEnd, envPointY[3], C_AMBER);
        dashed(holdEnd, gy + 2, holdEnd, gy + gh - 2, C_GRID);       // key up
        // the release falls exponentially toward level 4
        int px = holdEnd, py = envPointY[3];
        for (int i = 1; i <= envPointX[4] - holdEnd; ++i) {
            const float f = 1.f - std::exp(-4.f * static_cast<float>(i) / static_cast<float>(envPointX[4] - holdEnd));
            const int yy = envPointY[3] + static_cast<int>(static_cast<float>(envPointY[4] - envPointY[3]) * f);
            line(px, py, holdEnd + i, yy, C_AMBER);
            px = holdEnd + i;
            py = yy;
        }
        for (int k = 0; k < 5; ++k) {
            if (envSel == 1 && k == 4) break;           // the amp's level 4 is silence
            dot(envPointX[k], envPointY[k], 3, C_WHITE);
            char t[2] = {static_cast<char>('0' + k), 0};
            gfx_text(envPointX[k] + 5, envPointY[k] - 9 < gy + 2 ? envPointY[k] + 4 : envPointY[k] - 9, t, C_DIM, 1);
            hit(envPointX[k] - 10, gy, 20, gh, hEnvPoint, k);
        }
    } else {
        // the mix envelope: its path over the joystick's plane
        const int s = gh - 8, ox = gx + (gw - s) / 2, oy = gy + 4, cx = ox + s / 2, cy = oy + s / 2;
        gfx_rect(ox, oy, s, s, C_GRID);
        dashed(cx - s / 2, cy, cx, cy - s / 2, C_GRID);
        dashed(cx, cy - s / 2, cx + s / 2, cy, C_GRID);
        dashed(cx + s / 2, cy, cx, cy + s / 2, C_GRID);
        dashed(cx, cy + s / 2, cx - s / 2, cy, C_GRID);
        gfx_text(ox - 10, cy - 3, "A", C_DIM, 1);
        gfx_text(cx - 2, oy + 2, "B", C_DIM, 1);
        gfx_text(ox + s + 4, cy - 3, "C", C_DIM, 1);
        gfx_text(cx - 2, oy + s - 9, "D", C_DIM, 1);
        for (int k = 0; k < 5; ++k) {
            envPointX[k] = cx + value(id.mixX[k]) * (s / 2) / 64;
            envPointY[k] = cy + value(id.mixY[k]) * (s / 2) / 64;
        }
        for (int k = 0; k < 3; ++k) line(envPointX[k], envPointY[k], envPointX[k + 1], envPointY[k + 1], C_AMBER);
        dashed(envPointX[3], envPointY[3], envPointX[4], envPointY[4], C_AMBER);
        for (int k = 0; k < 5; ++k) {
            dot(envPointX[k], envPointY[k], 3, C_WHITE);
            char t[2] = {static_cast<char>('0' + k), 0};
            gfx_text(envPointX[k] + 5, envPointY[k] - 9, t, C_DIM, 1);
        }
        hit(ox, oy, s, s, hMixPoint, 0);
    }
    if (const int loop = value(id.envLoop[envSel])) {
        char t[40];
        char v[16];
        float n;
        vs::paramFormat(vs::param(id.envLoop[envSel]), fields, v, sizeof v, &n);
        std::snprintf(t, sizeof t, "LOOP %s x%d", v, value(id.envRepeat[envSel]));
        gfx_text(gx + gw - gfx_text_w(t, 1) - 4, gy + 3, t, C_ACCENT, 1);
        (void)loop;
    }
    // the values
    const int w = 52, h = 32;
    for (int k = 0; k < 5; ++k) paramBox(2 + k * 53, 146, w, h, id.envRate[envSel][k]);
    paramBox(2 + 5 * 53, 146, w, h, id.envLoop[envSel]);
    if (envSel < 2) {
        for (int k = 0; k < 4; ++k) paramBox(2 + k * 53, 180, w, h, id.envLevel[envSel][k]);
        paramBox(2 + 4 * 53, 180, w, h, envSel == 0 ? id.envLevel[0][4] : id.vcaLevel);
    } else {
        gfx_text_center(2, 192, 4 * 53 + 52, "DRAG THE POINTS", C_DIM, 1);
    }
    paramBox(2 + 5 * 53, 180, w, h, id.envRepeat[envSel]);
}

float cutoffHz(float cv) { return provs::kVcfHzAt0 * std::exp((cv * provs::kVcfSpanMv - provs::kVcfOffsetMv) / provs::kVcfVtMv); }

void drawFilt() {
    const int gx = 4, gy = 26, gw = 312, gh = 104;
    gfx_fill(gx, gy, gw, gh, C_PANEL);
    gfx_rect(gx, gy, gw, gh, C_GRID);
    const float lo = std::log(20.f), hi = std::log(20000.f);
    const auto X = [&](float hz) { return gx + static_cast<int>((std::log(hz) - lo) / (hi - lo) * static_cast<float>(gw - 1)); };
    const auto Y = [&](float db) {   // +24 .. -48 dB
        int y = gy + static_cast<int>((24.f - db) / 72.f * static_cast<float>(gh - 1));
        return y < gy ? gy : y >= gy + gh ? gy + gh - 1 : y;
    };
    const float marks[] = {100.f, 1000.f, 10000.f};
    const char* markText[] = {"100", "1K", "10K"};
    for (int i = 0; i < 3; ++i) {
        dashed(X(marks[i]), gy + 1, X(marks[i]), gy + gh - 2, C_GRID);
        gfx_text(X(marks[i]) + 2, gy + gh - 9, markText[i], C_GRID, 1);
    }
    dashed(gx + 1, Y(0.f), gx + gw - 2, Y(0.f), C_GRID);

    // four poles with feedback, as the CEM3379: H = 1 / ((1 + s)^4 + k), k = 4 at self-oscillation
    const float k = static_cast<float>(value(id.reso)) / 99.f * 3.9f;
    const auto curve = [&](float fc, std::uint8_t c, bool fill) {
        int py = 0;
        for (int i = 0; i < gw; ++i) {
            const float hz = std::exp(lo + (hi - lo) * static_cast<float>(i) / static_cast<float>(gw - 1));
            const float w = hz / fc;
            // (1 + jw)^4 = (1 - 6w^2 + w^4) + j(4w - 4w^3)
            const float re = 1.f - 6.f * w * w + w * w * w * w + k, im = 4.f * w - 4.f * w * w * w;
            const float db = -10.f * std::log10(re * re + im * im);
            const int y = Y(db);
            if (fill) gfx_vline(gx + i, y, gy + gh - 2, C_CURVE_FILL);
            if (i) line(gx + i - 1, py, gx + i, y, c);
            py = y;
        }
    };
    const float cv = static_cast<float>(value(id.cutoff)) / 99.f;
    const float cvEnv = cv + static_cast<float>(value(id.envAmt)) / 99.f * 0.5f;
    if (value(id.envAmt) > 0) curve(cutoffHz(cvEnv > 1.f ? 1.f : cvEnv), C_AMBER_DIM, false);
    const float fc = cutoffHz(cv);
    curve(fc, C_AMBER, true);
    char t[24];
    if (fc >= 1000.f)
        std::snprintf(t, sizeof t, "FC %d.%d KHZ", static_cast<int>(fc / 1000.f), static_cast<int>(fc / 100.f) % 10);
    else
        std::snprintf(t, sizeof t, "FC %d HZ", static_cast<int>(fc));
    gfx_text(gx + 4, gy + 3, t, C_TEXT, 1);
    if (value(id.envAmt) > 0) gfx_text(gx + 4, gy + 13, "- - ENV PEAK (APPROX)", C_AMBER_DIM, 1);

    paramBox(2, 136, 104, 36, id.cutoff, "CUTOFF");
    paramBox(108, 136, 104, 36, id.reso, "RESONANCE");
    paramBox(214, 136, 104, 36, id.envAmt, "ENV AMOUNT");
    paramBox(2, 176, 52, 34, id.keyAmt, "KEY AMT");
    paramBox(55, 176, 52, 34, id.keyFilt, "KEY>F");
    paramBox(108, 176, 52, 34, id.velFenv, "VEL>FE");
    paramBox(161, 176, 52, 34, id.lfo1Filt, "LFO1>F");
    paramBox(214, 176, 52, 34, id.lfo2Filt, "LFO2>F");
    paramBox(267, 176, 51, 34, id.presFilt, "PRES>F");
}

void drawLfoShape(int x, int y, int w, int h, int shape, std::uint8_t c) {
    gfx_hline(x, y + h / 2, w, C_GRID);
    int py = 0;
    std::uint32_t r = 777;
    int held = 0;
    for (int i = 0; i < w; ++i) {
        const float ph = std::fmod(static_cast<float>(i) * 2.f / static_cast<float>(w), 1.f);   // two cycles
        float v = 0.f;                                                                        // -1..1
        switch (shape) {
        case 0: v = ph < 0.5f ? ph * 4.f - 1.f : 3.f - ph * 4.f; break;
        case 1: v = ph < 0.5f ? 1.f : -1.f; break;
        case 2: v = 1.f - ph * 2.f; break;
        case 3: v = ph * 2.f - 1.f; break;
        default:
            if (i % (w / 8) == 0) {
                r = r * 1103515245u + 12345u;
                held = static_cast<int>((r >> 16) % 200u) - 100;
            }
            v = static_cast<float>(held) / 100.f;
        }
        const int yy = y + h / 2 - static_cast<int>(v * static_cast<float>(h / 2 - 2));
        if (i) line(x + i - 1, py, x + i, yy, c);
        py = yy;
    }
}

void drawLfo() {
    const char* dest[10] = {"FREQ A", "FREQ B", "FREQ C", "FREQ D", "FILTER",
                            "MIX A-C", "MIX B-D", nullptr, nullptr, "PAN"};
    for (int l = 0; l < 2; ++l) {
        const int x = l ? 162 : 2;
        gfx_text(x + 2, 27, l ? "LFO 2" : "LFO 1", C_AMBER, 1);
        gfx_fill(x, 36, 156, 42, C_PANEL);
        gfx_rect(x, 36, 156, 42, C_GRID);
        drawLfoShape(x + 2, 38, 152, 38, value(id.lfoShape[l]), C_AMBER);
        hit(x, 36, 156, 42, hParam, id.lfoShape[l]);
        paramBox(x, 81, 51, 30, id.lfoShape[l], "SHAPE");
        paramBox(x + 52, 81, 51, 30, id.lfoRate[l], "RATE");
        paramBox(x + 104, 81, 52, 30, id.lfoAmount[l], "AMOUNT");
        for (int k = 0; k < 10; ++k) {
            const char* name = dest[k] ? dest[k] : k == 7 ? (l ? "LFO1 RATE" : "LFO2 RATE") : (l ? "LFO1 AMT" : "LFO2 AMT");
            paramBox(x + (k % 2) * 79, 114 + (k / 2) * 19, 77, 17, id.lfoDest[l][k], name);
        }
    }
}

void drawTop() {
    gfx_fill(0, 0, LCD_W, 22, C_BG);
    button(0, 0, 26, 21, "<", bPrev);
    button(28, 0, 26, 21, ">", bNext);
    char t[32];
    std::snprintf(t, sizeof t, "%02u %s%s", st.program, st.name, st.edited ? "*" : "");
    gfx_text(60, 4, t, C_TEXT, 2);
    button(214, 0, 38, 21, st.bank ? "MINI" : "VS", bBank, C_KEY, C_AMBER);
    for (int v = 0; v < 8; ++v) gfx_fill(256 + v * 4, 4, 3, 14, v < st.voices ? C_OK : C_KEY);
    std::snprintf(t, sizeof t, "%u%%", st.load);
    gfx_text(290, 3, t, st.load >= 90 ? C_RED : st.load >= 75 ? C_WARN : C_DIM, 1);
    gfx_text(290, 12, st.usb ? "USB" : "---", st.usb ? C_OK : C_RED, 1);
    gfx_hline(0, 22, LCD_W, C_GRID);
}

void drawTabs() {
    const int y = 216, w = LCD_W / pgCount;
    for (int p = 0; p < pgCount; ++p) {
        gfx_fill(p * w, y, w - 1, LCD_H - y, p == page ? C_AMBER : C_KEY);
        gfx_text_center(p * w, y + 6, w, kPageName[p], p == page ? C_BG : C_TEXT, 2);
        hit(p * w, y, w, LCD_H - y, hTab, p);
    }
}

void draw() {
    std::memset(gfx_fb, C_BG, sizeof gfx_fb);
    hitCount = 0;
    drawTop();
    switch (page) {
    case pgJoy: drawJoy(); break;
    case pgOsc: drawOsc(); break;
    case pgEnv: drawEnv(); break;
    case pgFilt: drawFilt(); break;
    default: drawLfo(); break;
    }
    drawTabs();
}

// ---- only what changed to the screen -------------------------------------------------------------
std::uint32_t bandSum[LCD_H / 8];
void present(bool all) {
    int from = -1;
    for (int b = 0; b <= LCD_H / 8; ++b) {
        bool changed = false;
        if (b < LCD_H / 8) {
            std::uint32_t h = 2166136261u;
            const std::uint32_t* p = reinterpret_cast<const std::uint32_t*>(gfx_fb[b * 8]);
            for (int i = 0; i < LCD_W * 8 / 4; ++i) h = (h ^ p[i]) * 16777619u;
            changed = all || h != bandSum[b];
            bandSum[b] = h;
        }
        if (changed && from < 0) from = b;
        if (!changed && from >= 0) {
            lcd_push_rows(&gfx_fb[0][0], gfx_pal, from * 8, b * 8);
            from = -1;
        }
    }
}

// ---- touch ----------------------------------------------------------------------------------------
Hit grab{0, 0, 0, 0, hNone, 0};
int lastX = 0, lastY = 0, acc = 0, travel = 0;

void action(int a) {
    const int count = st.count > 0 ? st.count : 1;
    switch (a) {
    case bPrev: sendProgram(st.bank, (st.program + count - 1) % count); break;
    case bNext: sendProgram(st.bank, (st.program + 1) % count); break;
    case bBank: sendProgram(st.bank ? 0 : 1, 0); break;
    case bRec:
        if (rec.state == Recorder::idle) {
            rec.state = Recorder::armed;
            rec.playing = false;
        } else {
            recStop();
        }
        break;
    case bPlay:
        rec.playing = !rec.playing && rec.len > 0;
        if (rec.playing && !rec.sync) rec.t0 = nowMs();
        break;
    case bMode:
        if (rec.state == Recorder::idle) {
            rec.sync = !rec.sync;
            rec.len = 0;
            rec.playing = false;
        }
        break;
    case bLen:
        if (rec.sync && rec.state == Recorder::idle) {
            rec.bars = rec.bars >= 4 ? 1 : rec.bars * 2;
            rec.len = 0;
            rec.playing = false;
        }
        break;
    case bCentre:
        rec.playing = false;
        outX = outY = 0;
        break;
    case bEnvSel0: case bEnvSel1: case bEnvSel2: envSel = a - bEnvSel0; break;
    }
}

void padFinger(int x, int y) {
    const int cx = padX + padS / 2, cy = padY + padS / 2, half = padS / 2 - 8;
    int jx = (x - cx) * 64 / half, jy = (y - cy) * 64 / half;
    fingerX = jx < -64 ? -64 : jx > 64 ? 64 : jx;
    fingerY = jy < -64 ? -64 : jy > 64 ? 64 : jy;
}

void envPointDrag(int k, int x, int y) {
    if (envSel < 2) {
        if (envSel == 1 && k == 4) return;
        const int gy = 50, gh = 92;
        const int level = (gy + gh - 6 - y) * 99 / (gh - 12);
        setValue(id.envLevel[envSel][k], level);
    } else {
        const int s = 92 - 8, cx = 4 + (312 - s) / 2 + s / 2, cy = 54 + s / 2;
        setValue(id.mixX[k], (x - cx) * 64 / (s / 2));
        setValue(id.mixY[k], (y - cy) * 64 / (s / 2));
    }
}

void touchDown(int x, int y) {
    grab = Hit{0, 0, 0, 0, hNone, 0};
    for (int i = hitCount - 1; i >= 0; --i) {
        const Hit& h = hits[i];
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) {
            grab = h;
            break;
        }
    }
    lastX = x;
    lastY = y;
    acc = travel = 0;
    switch (grab.kind) {
    case hButton: action(grab.a); break;
    case hTab: page = grab.a; break;
    case hParam: grabbedParam = grab.a; break;
    case hPad:
        fingerOnPad = true;
        padFinger(x, y);
        break;
    case hMixPoint: {                   // the point nearest the finger
        int best = 0, bestD = 1 << 30;
        for (int k = 0; k < 5; ++k) {
            const int d = (envPointX[k] - x) * (envPointX[k] - x) + (envPointY[k] - y) * (envPointY[k] - y);
            if (d < bestD) { bestD = d; best = k; }
        }
        grab.a = best;
        envPointDrag(best, x, y);
        break;
    }
    case hEnvPoint: envPointDrag(grab.a, x, y); break;
    default: break;
    }
}

void touchMove(int x, int y) {
    switch (grab.kind) {
    case hParam: {
        const vs::ParamDef& p = vs::param(grab.a);
        const int dy = lastY - y;
        travel += std::abs(dy) + std::abs(x - lastX);
        const int range = p.max - p.min;
        const int pxPerStep = range > 40 ? 3 : 6;
        acc += std::abs(dy) > 8 ? dy * 3 : dy;          // a fast stroke goes further
        const int steps = acc / pxPerStep;
        if (steps) {
            acc -= steps * pxPerStep;
            if (vs::paramStep(p, fields, steps)) sendParam(p);
        }
        break;
    }
    case hPad: padFinger(x, y); break;
    case hEnvPoint: case hMixPoint: envPointDrag(grab.a, x, y); break;
    default: break;
    }
    lastX = x;
    lastY = y;
}

void touchUp() {
    if (grab.kind == hParam && travel < 6) {            // a tap steps an enum, flips a switch
        const vs::ParamDef& p = vs::param(grab.a);
        if (p.kind == vs::Kind::Bit) {
            setValue(grab.a, value(grab.a) ? 0 : 1);
        } else if (p.kind == vs::Kind::Enum) {
            const int v = value(grab.a);
            setValue(grab.a, v >= p.max ? p.min : v + 1);
        }
    }
    fingerOnPad = false;
    grabbedParam = -1;
    grab.kind = hNone;
}

// ---- core 1 ---------------------------------------------------------------------------------------
void core1() {
    multicore_lockout_victim_init();
    gfx_init();
    const auto rgb = [](int r, int g, int b) {
        return static_cast<std::uint16_t>((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3));
    };
    gfx_pal[C_AMBER] = rgb(255, 176, 40);
    gfx_pal[C_AMBER_DIM] = rgb(150, 100, 30);
    gfx_pal[C_GREEN_DIM] = rgb(40, 120, 60);
    gfx_pal[C_CURVE_FILL] = rgb(60, 48, 30);
    gfx_pal[C_REC] = rgb(200, 30, 30);
    lcd_init();
    touch_init();
    findIds();
    running = true;

    bool touched = false, first = true;
    std::uint32_t lastDraw = 0;
    for (;;) {
        const std::uint32_t now = nowMs();
        int x = 0, y = 0;
        const bool t = touch_read(&x, &y);
        if (t && !touched) touchDown(x, y);
        else if (t) touchMove(x, y);
        else if (touched) touchUp();
        touched = t;

        recUpdate(now);
        if (now - bpmMs >= 1000) {
            const std::uint32_t c = midiClock;
            bpm = static_cast<float>(c - bpmClock) * 60.f / 24.f * 1000.f / static_cast<float>(now - bpmMs);
            bpmClock = c;
            bpmMs = now;
        }
        if (now - lastDraw >= 40) {
            lastDraw = now;
            st = latest();
            if (grab.kind == hNone && now - lastEditMs > 500) std::memcpy(fields, st.fields, sizeof fields);
            if (!fingerOnPad && !rec.playing && rec.state != Recorder::recording && now - sentMs > 500) {
                outX = sentX = st.joyX;     // the joystick moved from MIDI: follow it
                outY = sentY = st.joyY;
            }
            draw();
            present(first);
            first = false;
        }
        sleep_us(500);
    }
}

}  // namespace

void start() {
    queue_init(&queue, sizeof(Msg), 192);
    multicore_launch_core1(core1);
    while (!running) tight_loop_contents();
}

void pause() {
    if (running) multicore_lockout_start_blocking();
}

void resume() {
    if (running) multicore_lockout_end_blocking();
}

void publish(const State& s) {
    const std::uint32_t n = seq + 1;
    slots[n & 1] = s;
    __dmb();
    seq = n;
}

bool takeMidi(std::uint8_t msg[3], int& length) {
    Msg m;
    if (!queue_try_remove(&queue, &m)) return false;
    std::memcpy(msg, m.b, 3);
    length = m.n;
    return true;
}

}  // namespace prophet::panel
