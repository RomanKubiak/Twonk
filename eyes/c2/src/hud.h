// The stats overlay: a box of text in the top-right corner of the screen, for finding out why the
// picture is slow. Twice a second it reads the frame times (measured by main.c), the CPU (/proc),
// the GPU's clock (devfreq), the temperature, memory, the grabber's frame rate and the core's OSC
// traffic, and redraws the text into a small texture; every frame that texture is blended over the
// finished picture (one quad, its own viewport). It is drawn after the scaling, at the screen's
// size, so it stays sharp; the core's HDMI grabber sees it too.
//
// On with ZEROAPP_HUD=1 (zeroapp.service on the C2 sets it), or from the core: /zero/hud ,f 1 / 0.
//
//   FPS 41.7  FRAME 24.0 MAX 39.1     frames drawn a second; ms per frame, mean and worst
//   DRAW 20.3  FLIP 3.7 MS            ms until eglSwapBuffers returned; ms waiting for the flip
//   CPU 38% (CORE 71%) SELF 27%       all cores; the busiest one; zeroapp itself (of one core)
//   LOAD 1.09  1536 MHZ  48 C         load average; CPU clock; SoC temperature
//   GPU 744 MHZ (MAX 744)  MEM 1450M  the Mali's clock (devfreq) and its top; memory available
//                                     (lima reports no GPU busy time: DRAW high while the CPU
//                                     is idle and the clock is at its top means the GPU is full)
//   CAM 8.3 FPS 640X480 MICROSCOPE    the camera's frames a second (OFF without one; what is wrong
//                                     when it will not start)
//   OSC 120/S  LAST 0.0 S             messages from the core a second; since the last one
//   HEX.FRAG 512X300 FX VHS           the shader, the size it is drawn at, the post effects
#pragma once
#include <ctype.h>

#define HUD_COLS 34
#define HUD_ROWS 8
#define HUD_CW 6           // a glyph's cell: 5 x 7 and a pixel's gap
#define HUD_CH 9
#define HUD_PAD 4
#define HUD_W (HUD_COLS * HUD_CW + 2 * HUD_PAD)
#define HUD_H (HUD_ROWS * HUD_CH + 2 * HUD_PAD)

// 5 x 7 glyphs, a row a string ('#' lit). Lower case is drawn as upper case; anything else as '?'.
static const struct { char c; const char *rows[7]; } HUD_FONT[] = {
    {'0', {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
    {'1', {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'2', {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
    {'3', {"#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."}},
    {'4', {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
    {'5', {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
    {'6', {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."}},
    {'7', {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
    {'8', {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
    {'9', {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."}},
    {'A', {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'B', {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
    {'C', {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
    {'D', {"###..", "#..#.", "#...#", "#...#", "#...#", "#..#.", "###.."}},
    {'E', {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
    {'F', {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
    {'G', {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"}},
    {'H', {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
    {'I', {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
    {'J', {"..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."}},
    {'K', {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
    {'L', {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
    {'M', {"#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"}},
    {'N', {"#...#", "#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#"}},
    {'O', {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'P', {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
    {'Q', {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
    {'R', {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
    {'S', {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
    {'T', {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
    {'U', {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
    {'V', {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
    {'W', {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."}},
    {'X', {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
    {'Y', {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
    {'Z', {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
    {'.', {".....", ".....", ".....", ".....", ".....", ".##..", ".##.."}},
    {',', {".....", ".....", ".....", ".....", ".##..", "..#..", ".#..."}},
    {':', {".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."}},
    {'%', {"##...", "##..#", "...#.", "..#..", ".#...", "#..##", "...##"}},
    {'/', {".....", "....#", "...#.", "..#..", ".#...", "#....", "....."}},
    {'-', {".....", ".....", ".....", "#####", ".....", ".....", "....."}},
    {'+', {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
    {'=', {".....", ".....", "#####", ".....", "#####", ".....", "....."}},
    {'_', {".....", ".....", ".....", ".....", ".....", ".....", "#####"}},
    {'(', {"...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."}},
    {')', {".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."}},
    {'?', {".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."}},
};
#define HUD_GLYPHS ((int)(sizeof HUD_FONT / sizeof HUD_FONT[0]))

static struct {
    bool on;
    GLuint tex, prog;
    GLint origin_loc, size_loc;
    unsigned char pix[HUD_H][HUD_W][2];   // luminance, alpha; row 0 at the top
    float last;                           // when the text was last made
    // frame times since the last text, from main.c (hud_frame)
    int frames;
    float frame_sum, frame_max, draw_sum, flip_sum;
    // /proc/stat and /proc/self/stat at the last text
    unsigned long long cpu_total[5], cpu_idle[5];   // [0] all, [1..4] the cores
    unsigned long long self_ticks;
    float self_at;
    int cam_frames;                       // g_cam.frames at the last text
    unsigned osc_count;                   // OSC messages at the last text
    char gpu_dir[300];                    // the GPU's devfreq directory ("" = none)
} g_hud;

static void hud_put(int col, int row, char c) {
    if (c == ' ') return;
    const char *const *rows = NULL;
    c = (char)toupper((unsigned char)c);
    for (int i = 0; i < HUD_GLYPHS && !rows; i++)
        if (HUD_FONT[i].c == c) rows = HUD_FONT[i].rows;
    if (!rows) rows = HUD_FONT[HUD_GLYPHS - 1].rows;   // '?'
    const int x0 = HUD_PAD + col * HUD_CW, y0 = HUD_PAD + row * HUD_CH + 1;
    for (int y = 0; y < 7; y++)
        for (int x = 0; x < 5; x++)
            if (rows[y][x] == '#') {
                g_hud.pix[y0 + y][x0 + x][0] = 255;
                g_hud.pix[y0 + y][x0 + x][1] = 255;
            }
}

// One number from a file (sysfs), or @p dflt.
static long long hud_read_ll(const char *path, long long dflt) {
    FILE *f = fopen(path, "r");
    if (!f) return dflt;
    long long v = dflt;
    if (fscanf(f, "%lld", &v) != 1) v = dflt;
    fclose(f);
    return v;
}

static void hud_init(GLuint (*build)(const char *)) {
    const char *env = getenv("ZEROAPP_HUD");
    g_hud.on = env && atoi(env) != 0;
    g_hud.prog = build("precision mediump float;\nuniform sampler2D u_tex;\nuniform vec2 u_origin, u_size;\n"
                       "void main() { vec2 p = (gl_FragCoord.xy - u_origin) / u_size;\n"
                       "  gl_FragColor = texture2D(u_tex, vec2(p.x, 1.0 - p.y)); }\n");
    if (!g_hud.prog) { fprintf(stderr, "zeroapp: overlay shader failed - no overlay\n"); return; }
    g_hud.origin_loc = glGetUniformLocation(g_hud.prog, "u_origin");
    g_hud.size_loc = glGetUniformLocation(g_hud.prog, "u_size");
    glUseProgram(g_hud.prog);
    glUniform1i(glGetUniformLocation(g_hud.prog, "u_tex"), 0);
    glGenTextures(1, &g_hud.tex);
    glBindTexture(GL_TEXTURE_2D, g_hud.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, HUD_W, HUD_H, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // the GPU's devfreq: the first device named like one
    DIR *dir = opendir("/sys/class/devfreq");
    if (dir) {
        for (struct dirent *e; (e = readdir(dir));)
            if (strstr(e->d_name, "gpu") || strstr(e->d_name, "mali")) {
                snprintf(g_hud.gpu_dir, sizeof g_hud.gpu_dir, "/sys/class/devfreq/%s", e->d_name);
                break;
            }
        closedir(dir);
    }
}

// One frame's times, in seconds: from start to start, drawing (until eglSwapBuffers returned), the
// wait for the page flip.
// Always, the overlay on or not: the core's preview shows the same numbers (/zero/stats).
static void hud_frame(float frame, float draw, float flip) {
    g_hud.frames++;
    g_hud.frame_sum += frame;
    if (frame > g_hud.frame_max) g_hud.frame_max = frame;
    g_hud.draw_sum += draw;
    g_hud.flip_sum += flip;
}

// CPU use since the last call: all cores (0) and each core, in percent; -1 where unknown.
static void hud_cpu(float pct[5]) {
    for (int i = 0; i < 5; i++) pct[i] = -1.0f;
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "cpu", 3) != 0) break;
        const int k = line[3] == ' ' ? 0 : atoi(line + 3) + 1;   // "cpu " all, "cpuN" core N
        if (k < 0 || k > 4) continue;
        unsigned long long v[8] = {0};
        if (sscanf(line, "%*s %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) < 4)
            continue;
        unsigned long long total = 0;
        for (int i = 0; i < 8; i++) total += v[i];
        const unsigned long long idle = v[3] + v[4];
        const unsigned long long dt = total - g_hud.cpu_total[k], di = idle - g_hud.cpu_idle[k];
        if (g_hud.cpu_total[k] && dt > 0) pct[k] = 100.0f * (float)(dt - di) / (float)dt;
        g_hud.cpu_total[k] = total;
        g_hud.cpu_idle[k] = idle;
    }
    fclose(f);
}

// zeroapp's own CPU since the last call, in percent of one core; -1 the first time.
static float hud_self(float now) {
    FILE *f = fopen("/proc/self/stat", "r");
    if (!f) return -1.0f;
    char buf[1024];
    const size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    const char *p = strrchr(buf, ')');   // the name may hold spaces; the fields follow it
    unsigned long long ut = 0, st = 0;
    if (!p || sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &ut, &st) != 2) return -1.0f;
    const unsigned long long ticks = ut + st;
    float pct = -1.0f;
    if (g_hud.self_at > 0.0f && now > g_hud.self_at)
        pct = 100.0f * (float)(ticks - g_hud.self_ticks) / (float)sysconf(_SC_CLK_TCK) / (now - g_hud.self_at);
    g_hud.self_ticks = ticks;
    g_hud.self_at = now;
    return pct;
}

// Make the text again (every 0.5 s). @p osc_count: the OSC messages so far; @p osc_age: seconds
// since the last; @p pw x @p ph: the size the shader is drawn at.
// The text last made, for the core's preview too (main.c sends it as /zero/stats).
static char g_hud_lines[HUD_ROWS][128];

// Twice a second: the text from the numbers since the last time, and the overlay's texture from it
// when the overlay is on. True when it made new text.
static bool hud_update(float now, unsigned osc_count, float osc_age, int pw, int ph, const char *shader, const char *chain) {
    if (!g_hud.prog || now - g_hud.last < 0.5f) return false;
    const float span = g_hud.last > 0.0f ? now - g_hud.last : 0.0f;
    g_hud.last = now;

    char lines[HUD_ROWS][128];   // longer than a row: what does not fit is not drawn
    memset(lines, 0, sizeof lines);
    const int n = g_hud.frames;
    const float fps = span > 0.0f ? (float)n / span : 0.0f;
    snprintf(lines[0], sizeof lines[0], "FPS %.1f  FRAME %.1f MAX %.1f", fps, n ? 1000.0f * g_hud.frame_sum / (float)n : 0.0f,
             1000.0f * g_hud.frame_max);
    snprintf(lines[1], sizeof lines[1], "DRAW %.1f  FLIP %.1f MS", n ? 1000.0f * g_hud.draw_sum / (float)n : 0.0f,
             n ? 1000.0f * g_hud.flip_sum / (float)n : 0.0f);
    g_hud.frames = 0;
    g_hud.frame_sum = g_hud.frame_max = g_hud.draw_sum = g_hud.flip_sum = 0.0f;

    float cpu[5];
    hud_cpu(cpu);
    float busiest = 0.0f;
    for (int i = 1; i < 5; i++) if (cpu[i] > busiest) busiest = cpu[i];
    const float self = hud_self(now);
    snprintf(lines[2], sizeof lines[2], "CPU %.0f%% (CORE %.0f%%) SELF %.0f%%", cpu[0] < 0 ? 0.0f : cpu[0], busiest, self < 0 ? 0.0f : self);

    double load = 0.0;
    FILE *f = fopen("/proc/loadavg", "r");
    if (f) { if (fscanf(f, "%lf", &load) != 1) load = 0.0; fclose(f); }
    const long long mhz = hud_read_ll("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", 0) / 1000;
    const long long temp = hud_read_ll("/sys/class/thermal/thermal_zone0/temp", 0);
    snprintf(lines[3], sizeof lines[3], "LOAD %.2f  %lld MHZ  %lld C", load, mhz, temp / 1000);

    long long gpu = -1, gpumax = -1;
    if (g_hud.gpu_dir[0]) {
        char p[sizeof g_hud.gpu_dir + 16];
        snprintf(p, sizeof p, "%s/cur_freq", g_hud.gpu_dir);
        gpu = hud_read_ll(p, -1);
        snprintf(p, sizeof p, "%s/max_freq", g_hud.gpu_dir);
        gpumax = hud_read_ll(p, -1);
    }
    long long avail = 0;
    f = fopen("/proc/meminfo", "r");
    if (f) {
        char l[128];
        while (fgets(l, sizeof l, f)) if (sscanf(l, "MemAvailable: %lld", &avail) == 1) break;
        fclose(f);
    }
    if (gpu >= 0) snprintf(lines[4], sizeof lines[4], "GPU %lld MHZ (MAX %lld)  MEM %lldM", gpu / 1000000, gpumax / 1000000, avail / 1024);
    else snprintf(lines[4], sizeof lines[4], "GPU ?  MEM %lldM", avail / 1024);

    const int cf = g_cam.frames - g_hud.cam_frames;
    g_hud.cam_frames = g_cam.frames;
    if (g_cam.fd >= 0) snprintf(lines[5], sizeof lines[5], "CAM %.1f FPS %dX%d %s", span > 0.0f ? (float)cf / span : 0.0f, g_cam.w, g_cam.h, cam_name());
    else if (g_cam.error[0]) snprintf(lines[5], sizeof lines[5], "CAM %s", g_cam.error);
    else snprintf(lines[5], sizeof lines[5], "CAM OFF");

    const unsigned oc = osc_count - g_hud.osc_count;
    g_hud.osc_count = osc_count;
    snprintf(lines[6], sizeof lines[6], "OSC %.0f/S  LAST %.1f S", span > 0.0f ? (float)oc / span : 0.0f, osc_age);
    snprintf(lines[7], sizeof lines[7], "%.20s %dX%d%s%.20s", shader, pw, ph, chain[0] ? " FX " : "", chain);
    memcpy(g_hud_lines, lines, sizeof g_hud_lines);
    if (!g_hud.on) return true;

    memset(g_hud.pix, 0, sizeof g_hud.pix);
    for (int y = 0; y < HUD_H; y++)
        for (int x = 0; x < HUD_W; x++) g_hud.pix[y][x][1] = 170;   // the box: black, mostly opaque
    for (int r = 0; r < HUD_ROWS; r++)
        for (int c = 0; c < HUD_COLS && lines[r][c]; c++) hud_put(c, r, lines[r][c]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_hud.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, HUD_W, HUD_H, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, g_hud.pix);
    return true;
}

// Over the finished picture on the screen (framebuffer 0, @p sw x @p sh): the box in the top-right
// corner, each texel 2 x 2 pixels on a screen 800 or more wide.
static void hud_draw(int sw, int sh) {
    if (!g_hud.on || !g_hud.prog) return;
    const int k = sw >= 800 ? 2 : 1, w = HUD_W * k, h = HUD_H * k, x = sw - w - 8, y = sh - h - 8;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(x, y, w, h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_hud.prog);
    glUniform2f(g_hud.origin_loc, (float)x, (float)y);
    glUniform2f(g_hud.size_loc, (float)w, (float)h);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_hud.tex);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glViewport(0, 0, sw, sh);
}
