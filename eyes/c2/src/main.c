// twonk zero visualizer - fullscreen GLSL fragment-shader player.
//
// Renders a fragment shader to the Pi Zero's composite output via KMS/DRM + GBM +
// EGL + OpenGL ES 2.0 (no X, no SDL - the appliance has only libdrm + Mesa/vc4).
// Everything else comes from the RPi3B over OSC/UDP (see core OscSender / VideoControl):
//
//   3B -> Zero   /<uniform> ,f v      set any float uniform by name (u_hit, u_trk0, p_speed, ...)
//                /zero/list           ask for the shader catalog (also the 3B's keep-alive ping)
//                /zero/shader ,s f    switch to shader file f (the old one stays if f fails)
//                /zero/fx ,s "a b"    post effects over the shader, in this order ("" = none)
//                /zero/hud ,f on      the stats overlay in the top-right corner (hud.h) on / off
//                /zero/watch ,ii p s  for the next 3 s: stream the picture (p) and the stats (s) back
//   Zero -> 3B   /zero/begin ,ii      n shaders, index of the running one (-1 if none)
//                /zero/item ,isif     index, file name, parameter count, average fps (0: not run yet)
//                /zero/param ,iisfffs shader, param index, uniform, min, max, default, label
//                /zero/size ,ii       the picture's width and height (with the catalog)
//                /zero/end ,i         n shaders (the catalog is complete)
//                /zero/current ,s     the running shader (reply to /zero/shader)
//                /zero/error ,s       why the last /zero/shader failed
//                /zero/hello          "here I am" to the core (twonk.core= on the kernel command
//                                     line, port 8001) while it has been quiet for 5 s
//                /zero/touch ,fff     the touch screen: x, y (0..1, y up), down (1/0); not while the
//                                     game runs (the screen is the game's then)
//                /zero/sfx ,ifff      NEON SIEGE (game.cpp, over a shader with "@game" in it) wants a
//                                     sound: Sound's index, pan -1..1, pitch, gain - the core plays it
//                /zero/pv ,iiiib      while watched: frame, width, height, first row, rows of the
//                                     picture shrunk to PV_W x PV_H as RGB565 (big-endian), top row first
//                /zero/stats ,ssssssss while watched, twice a second: the overlay's 8 lines
//
// A shader declares its tunable parameters inline, one per float uniform:
//   uniform float p_speed;   // @param 0.0 4.0 1.0 Speed
// (min max default label). The 3B turns them into knobs and modulation targets.
//
// Usage: zeroapp [shader.frag]   (default hex.frag in the shader dir)
// Env:   ZEROAPP_OSC_PORT (default 8000), ZEROAPP_SHADER_DIR (default /usr/share/zeroapp)
//        ZEROAPP_HUD=1: the stats overlay (hud.h) from the start
//        ZEROAPP_FPS_FILE: where each shader's average frame rate is kept (default
//        /var/lib/zeroapp/fps; "" keeps it in memory only)
//        ZEROAPP_OUTPUT: auto (default: HDMI when a monitor is on it, else composite),
//        composite or hdmi. On the Zero both share one pixel valve, so only one shows at a
//        time; in auto the app exits when a monitor comes or goes and zeroapp-run starts it
//        again on the other output.

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/select.h>
#include <sys/socket.h>

#include <xf86drm.h>
#include <xf86drmMode.h>
#include <gbm.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include "camera.h"
#include "touch.h"
#include "hud.h"
#include "game.h"

// ---- uniforms ------------------------------------------------------------
// Every float uniform the 3B has sent, by name. Locations are re-resolved whenever the
// program changes, so a value set before a shader switch carries over to the new shader.
#define MAX_UNIFORMS 192
#define NAME_LEN 32
struct uniform { char name[NAME_LEN]; float value; GLint loc, fxloc; };   // loc: the shader, fxloc: the post pass
static struct uniform g_uniforms[MAX_UNIFORMS];
static int g_uniform_count;

static GLuint g_prog;
static bool g_game;      // the running shader asks for the game ("@game" in its source): game.cpp draws over it
static bool g_game_ok;   // its drawing program built
static GLint u_time_loc = -1, u_res_loc = -1;
#define TIME_WRAP (8.0 * 3.14159265358979323846)   // u_time wraps here: see the frame loop
static GLuint g_fxprog;   // the post effects (0 = none: the shader draws straight to the screen)
static GLint fx_time_loc = -1, fx_res_loc = -1, fx_scene_loc = -1;
static GLint u_camon_loc = -1, fx_camon_loc = -1;   // u_cam_on: 1 while the grabber delivers
static int g_width, g_height;   // the picture (the output's mode), for /zero/size

static struct uniform *uniform_get(const char *name) {
    for (int i = 0; i < g_uniform_count; i++)
        if (strcmp(g_uniforms[i].name, name) == 0) return &g_uniforms[i];
    if (g_uniform_count >= MAX_UNIFORMS || strlen(name) >= NAME_LEN) return NULL;
    struct uniform *u = &g_uniforms[g_uniform_count++];
    snprintf(u->name, sizeof u->name, "%s", name);
    u->value = 0.0f;
    u->loc = g_prog ? glGetUniformLocation(g_prog, name) : -1;
    u->fxloc = g_fxprog ? glGetUniformLocation(g_fxprog, name) : -1;
    return u;
}

static void uniforms_resolve(void) {
    for (int i = 0; i < g_uniform_count; i++)
        g_uniforms[i].loc = glGetUniformLocation(g_prog, g_uniforms[i].name);
    u_time_loc = glGetUniformLocation(g_prog, "u_time");
    u_res_loc = glGetUniformLocation(g_prog, "u_resolution");
    u_camon_loc = glGetUniformLocation(g_prog, "u_cam_on");
    const GLint cam = glGetUniformLocation(g_prog, "u_cam");   // shaders may use the camera too
    if (cam >= 0) glUniform1i(cam, 1);
}

// ---- shader catalog ------------------------------------------------------
#define MAX_SHADERS 32
#define MAX_PARAMS 8
#define FILE_LEN 64
#define LABEL_LEN 32
struct param { char uniform[NAME_LEN]; char label[LABEL_LEN]; float min, max, def; };
struct shader { char file[FILE_LEN]; int nparams; struct param params[MAX_PARAMS]; };
static struct shader g_shaders[MAX_SHADERS];
static int g_shader_count;
static char g_dir[256];
static char g_current[FILE_LEN];   // file name of the running shader ("" = none)

// ---- each shader's frame rate ----------------------------------------------
// Averaged over the time it has been on screen, as drawn (post effects, scale and vsync
// included), and kept in a file across restarts. The first seconds after a switch are left out
// (the compile and the first frames). Past FPS_WINDOW seconds the old time weighs less and less, so
// an edited shader's figure follows it. Sent with the catalog for the core's shader list.
#define FPS_KEEP 64
#define FPS_SETTLE 2.0
#define FPS_WINDOW 600.0
struct fps_rec { char file[FILE_LEN]; double frames, seconds; };
static struct fps_rec g_fps[FPS_KEEP];
static int g_fps_count;
static char g_fps_path[256];
static bool g_fps_dirty;

static struct fps_rec *fps_find(const char *file, bool add) {
    for (int i = 0; i < g_fps_count; i++)
        if (strcmp(g_fps[i].file, file) == 0) return &g_fps[i];
    if (!add || !file[0]) return NULL;
    struct fps_rec *r = g_fps_count < FPS_KEEP ? &g_fps[g_fps_count++] : &g_fps[FPS_KEEP - 1];
    snprintf(r->file, sizeof r->file, "%s", file);
    r->frames = r->seconds = 0.0;
    return r;
}

static float fps_of(const char *file) {
    const struct fps_rec *r = fps_find(file, false);
    return r && r->seconds >= 1.0 ? (float)(r->frames / r->seconds) : 0.0f;
}

static void fps_load(void) {
    const char *env = getenv("ZEROAPP_FPS_FILE");
    snprintf(g_fps_path, sizeof g_fps_path, "%s", env ? env : "/var/lib/zeroapp/fps");
    if (!g_fps_path[0]) return;
    FILE *f = fopen(g_fps_path, "r");
    if (!f) return;
    char file[FILE_LEN];
    double frames, seconds;
    while (g_fps_count < FPS_KEEP && fscanf(f, "%63s %lf %lf", file, &frames, &seconds) == 3) {
        struct fps_rec *r = fps_find(file, true);
        r->frames = frames, r->seconds = seconds;
    }
    fclose(f);
}

static void fps_save(void) {
    if (!g_fps_path[0] || !g_fps_dirty) return;
    char dir[256], tmp[300];
    snprintf(dir, sizeof dir, "%s", g_fps_path);
    char *slash = strrchr(dir, '/');
    if (slash && slash != dir) { *slash = 0; mkdir(dir, 0755); }
    snprintf(tmp, sizeof tmp, "%s.new", g_fps_path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    for (int i = 0; i < g_fps_count; i++)
        fprintf(f, "%s %.0f %.1f\n", g_fps[i].file, g_fps[i].frames, g_fps[i].seconds);
    if (fclose(f) == 0 && rename(tmp, g_fps_path) == 0) g_fps_dirty = false;
}

// once a frame, after it is shown: counts it for the running shader
static void fps_frame(double t) {
    static char shown[FILE_LEN];
    static double since, last;
    if (strcmp(shown, g_current) != 0) {
        snprintf(shown, sizeof shown, "%s", g_current);
        since = last = t;
        return;
    }
    const double dt = t - last;
    last = t;
    if (t - since < FPS_SETTLE || dt <= 0.0) return;
    struct fps_rec *r = fps_find(g_current, true);
    if (!r) return;
    r->frames += 1.0;
    r->seconds += dt;
    if (r->seconds > FPS_WINDOW) {   // the older time fades out
        const double k = FPS_WINDOW / r->seconds;
        r->frames *= k, r->seconds *= k;
    }
    g_fps_dirty = true;
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "open shader %s: %s\n", path, strerror(errno)); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = malloc(n + 1);
    if (!buf || fread(buf, 1, n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    buf[n] = 0;
    fclose(f);
    return buf;
}

// Collect "uniform float NAME; // @param MIN MAX DEFAULT LABEL" lines from a shader source.
static void parse_params(const char *src, struct shader *s) {
    s->nparams = 0;
    for (const char *line = src; line && *line && s->nparams < MAX_PARAMS;) {
        const char *eol = strchr(line, '\n');
        size_t len = eol ? (size_t)(eol - line) : strlen(line);
        char buf[256];
        if (len >= sizeof buf) len = sizeof buf - 1;
        memcpy(buf, line, len);
        buf[len] = 0;
        line = eol ? eol + 1 : NULL;

        const char *tag = strstr(buf, "@param");
        struct param p = {0};
        if (!tag || sscanf(buf, " uniform float %31[A-Za-z0-9_]", p.uniform) != 1) continue;
        int used = 0;
        if (sscanf(tag + 6, " %f %f %f %n", &p.min, &p.max, &p.def, &used) < 3) continue;
        const char *label = tag + 6 + used;
        snprintf(p.label, sizeof p.label, "%s", *label ? label : p.uniform);
        for (char *e = p.label + strlen(p.label); e > p.label && (e[-1] == ' ' || e[-1] == '\r'); ) *--e = 0;
        if (p.max <= p.min) p.max = p.min + 1.0f;
        s->params[s->nparams++] = p;
    }
}

static int cmp_shader(const void *a, const void *b) {
    return strcmp(((const struct shader *)a)->file, ((const struct shader *)b)->file);
}

// Rescan the shader dir: called on every catalog request, so shaders pushed with
// `os.sh app` show up on the 3B without restarting anything.
static void catalog_scan(void) {
    g_shader_count = 0;
    DIR *d = opendir(g_dir);
    if (!d) { fprintf(stderr, "shader dir %s: %s\n", g_dir, strerror(errno)); return; }
    struct dirent *e;
    while ((e = readdir(d)) && g_shader_count < MAX_SHADERS) {
        size_t n = strlen(e->d_name);
        if (n < 6 || n >= FILE_LEN || strcmp(e->d_name + n - 5, ".frag") != 0) continue;
        char path[512];
        snprintf(path, sizeof path, "%s/%s", g_dir, e->d_name);
        char *src = read_file(path);
        if (!src) continue;
        struct shader *s = &g_shaders[g_shader_count++];
        snprintf(s->file, sizeof s->file, "%.63s", e->d_name);
        parse_params(src, s);
        free(src);
    }
    closedir(d);
    qsort(g_shaders, g_shader_count, sizeof g_shaders[0], cmp_shader);
}

static int catalog_find(const char *file) {
    for (int i = 0; i < g_shader_count; i++)
        if (strcmp(g_shaders[i].file, file) == 0) return i;
    return -1;
}

// ---- GL helpers ----------------------------------------------------------
static char g_gl_error[256];

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {0};
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "shader compile failed:\n%s\n", log);
        snprintf(g_gl_error, sizeof g_gl_error, "compile: %.200s", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static const char *VERT =
    "attribute vec2 pos;\n"
    "void main(){ gl_Position = vec4(pos, 0.0, 1.0); }\n";

// Build vertex + fragment into a program. Returns 0 (and leaves the running one alone) on error.
static GLuint build_program(const char *frag) {
    GLuint vs = compile(GL_VERTEX_SHADER, VERT);
    GLuint fs = vs ? compile(GL_FRAGMENT_SHADER, frag) : 0;
    if (!vs || !fs) { if (vs) glDeleteShader(vs); return 0; }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glBindAttribLocation(prog, 0, "pos");
    glLinkProgram(prog);
    glDeleteShader(vs);   // flagged; freed with the program
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {0};
        glGetProgramInfoLog(prog, sizeof log, NULL, log);
        fprintf(stderr, "link failed:\n%s\n", log);
        snprintf(g_gl_error, sizeof g_gl_error, "link: %.200s", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

// Load a shader from @p path and make it current. On success its @param defaults are applied,
// so a shader looks right on its own before the 3B starts streaming values.
static bool load_shader(const char *path) {
    char *frag = read_file(path);
    if (!frag) { snprintf(g_gl_error, sizeof g_gl_error, "cannot read %s", path); return false; }
    GLuint prog = build_program(frag);
    struct shader meta;
    parse_params(frag, &meta);
    const bool game = strstr(frag, "@game") != NULL;
    free(frag);
    if (!prog) return false;
    if (g_game && !game) game_leave();
    g_game = game;

    if (g_prog) glDeleteProgram(g_prog);
    g_prog = prog;
    glUseProgram(g_prog);
    uniforms_resolve();
    for (int i = 0; i < meta.nparams; i++) {
        struct uniform *u = uniform_get(meta.params[i].uniform);
        if (u) u->value = meta.params[i].def;
    }
    const char *base = strrchr(path, '/');
    snprintf(g_current, sizeof g_current, "%s", base ? base + 1 : path);
    printf("zeroapp: shader %s (%d params)\n", g_current, meta.nparams);
    return true;
}

// ---- post effects --------------------------------------------------------
// Each effect is a function of the picture before it: PREV(uv) is that picture at uv. The post
// shader is generated from the chain: fx0 reads the shader's frame, fx1 is the first effect
// over fx0, and so on - so only the effects that are on cost anything, and with none on there
// is no post pass at all. Ids and uniforms (fx_<id>_<key>) match the core's VideoControl.
// PREV more than once (VHS) re-runs the effects before it per sample: keep those few.
struct effect { const char *id; const char *uniforms; const char *body; };
static const struct effect g_effects[] = {
    {"pixelate", "fx_pixelate_size",
     "vec2 c = u_resolution / max(fx_pixelate_size, 1.0); return PREV((floor(uv * c) + 0.5) / c);"},
    {"kaleido", "fx_kaleido_segments fx_kaleido_turn",
     "float asp = u_resolution.x / u_resolution.y; vec2 p = uv - 0.5; p.x *= asp;"
     " float seg = 6.2831853 / max(floor(fx_kaleido_segments), 2.0);"
     " float a = mod(atan(p.y, p.x) + fx_kaleido_turn * 6.2831853, seg); a = abs(a - 0.5 * seg);"
     " p = length(p) * vec2(cos(a), sin(a)); p.x /= asp; return PREV(p + 0.5);"},
    {"mirror", "fx_mirror_axis",
     "vec2 q = uv; float m = floor(fx_mirror_axis);"
     " if (m != 1.0) q.x = 0.5 - abs(q.x - 0.5); if (m >= 1.0) q.y = 0.5 - abs(q.y - 0.5); return PREV(q);"},
    {"zoom", "fx_zoom_amount fx_zoom_turn",
     "float asp = u_resolution.x / u_resolution.y; vec2 p = uv - 0.5; p.x *= asp;"
     " float a = fx_zoom_turn * 6.2831853; p = mat2(cos(a), sin(a), -sin(a), cos(a)) * p / max(fx_zoom_amount, 0.05);"
     " p.x /= asp; p += 0.5; return PREV(1.0 - abs(mod(p, 2.0) - 1.0));"},   /* mirrored tiles past the edge */
    {"wave", "fx_wave_amount fx_wave_freq",
     "vec2 q = uv + fx_wave_amount * vec2(sin(uv.y * fx_wave_freq * 6.2831853 + u_time * 2.0),"
     " sin(uv.x * fx_wave_freq * 6.2831853 + u_time * 1.7)); return PREV(q);"},
    {"vhs", "fx_vhs_wear fx_vhs_lines",
     "float w = fx_vhs_wear;"
     " float band = 1.0 - smoothstep(0.0, 0.05, abs(fract(uv.y - u_time * 0.07) - 0.5));"   /* the rolling tracking band */
     " float jit = (fract(sin(floor(uv.y * 240.0) * 12.9898 + floor(u_time * 25.0) * 78.233) * 43758.5453) - 0.5) * 0.004;"
     " vec2 q = vec2(uv.x + w * (jit + band * 0.03), uv.y); float o = 0.006 * w;"
     " vec3 c = vec3(PREV(q + vec2(o, 0.0)).r, PREV(q).g, PREV(q - vec2(o, 0.0)).b);"
     " c *= 1.0 - fx_vhs_lines * 0.4 * (0.5 + 0.5 * sin(gl_FragCoord.y * 3.14159));"
     " return c + band * 0.12 * w;"},
    {"noise", "fx_noise_amount",
     "float n = fract(sin(dot(gl_FragCoord.xy + floor(u_time * 30.0) * vec2(37.0, 17.0), vec2(12.9898, 78.233))) * 43758.5453);"
     " return PREV(uv) + (n - 0.5) * fx_noise_amount;"},
    {"solarize", "fx_solarize_threshold",
     "vec3 c = PREV(uv); return mix(c, 1.0 - c, step(vec3(fx_solarize_threshold), c));"},
    {"negative", "fx_negative_mix",
     "vec3 c = PREV(uv); return mix(c, 1.0 - c, fx_negative_mix);"},
    {"posterize", "fx_posterize_levels",
     "float l = max(floor(fx_posterize_levels), 2.0) - 1.0; return floor(clamp(PREV(uv), 0.0, 1.0) * l + 0.5) / l;"},
    {"hue", "fx_hue_shift",
     "vec3 c = PREV(uv); float a = fx_hue_shift * 6.2831853; vec3 k = vec3(0.57735);"
     " return c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));"},
    {"levels", "fx_levels_bright fx_levels_contrast",
     "return (PREV(uv) - 0.5) * fx_levels_contrast + 0.5 + fx_levels_bright;"},
    {"camera", "fx_camera_mix fx_camera_key",   /* the analog camera over the picture; KEY > 0: only where it is brighter */
     "vec3 p = PREV(uv); vec3 c = texture2D(u_cam, uv).rgb; float l = dot(c, vec3(0.299, 0.587, 0.114));"
     " float k = fx_camera_key > 0.0 ? smoothstep(fx_camera_key - 0.05, fx_camera_key + 0.05, l) : 1.0;"
     " return mix(p, c, clamp(fx_camera_mix, 0.0, 1.0) * k * u_cam_on);"},
};
#define EFFECT_COUNT ((int)(sizeof g_effects / sizeof g_effects[0]))
#define MAX_CHAIN 12
static char g_chain[256];   // what runs ("" = no post pass)
static GLuint g_fbo, g_fbo_tex;     // the shader's frame (for the effects, or to be scaled up)
// ZEROAPP_SCALE < 1: the shader and the effects run on a smaller picture (g_rw x g_rh), drawn
// to the screen stretched by one cheap pass - a quarter of the GPU's work at 0.5. The output
// mode stays the screen's own (a 1024x600 LCD is not rescaled by the monitor).
static float g_scale = 1.0f;
static int g_rw, g_rh;
static GLuint g_fbo2, g_fbo2_tex, g_blit;   // the effects' frame, and the stretching pass

// The core's preview: while it asks (/zero/watch), the finished picture shrunk on the GPU, read
// back and sent as /zero/pv, PV_ROWS rows a packet, and the stats overlay's text as /zero/stats.
#define PV_W 192
#define PV_H 112
#define PV_ROWS 3                 // 3 x 192 x 2 bytes: one packet under the network's 1500
#define PV_PERIOD 0.1f            // 10 frames a second at most
#define WATCH_SPAN 3.0f           // a /zero/watch lasts this long; the core repeats it every second
static float g_watch_pv_until = -1.0f, g_watch_stats_until = -1.0f;
static GLuint g_pv_fbo, g_pv_tex;
static int32_t g_pv_frame;
static bool g_pv_failed;          // the GPU refused the small target: no preview

// The core: who last spoke to us, else twonk.core from the kernel command line (port 8001).
static struct sockaddr_in g_peer;
static bool g_have_peer;
static float g_last_rx = -100.0f, g_last_hello = -100.0f, g_now;
static unsigned g_osc_count;   // messages from the core so far (the overlay's rate)

// A framebuffer drawing into a new w x h texture. False (and g_gl_error) if the GPU refuses it.
static bool make_target(GLuint *fbo, GLuint *tex, int w, int h) {
    glGenTextures(1, tex);
    glBindTexture(GL_TEXTURE_2D, *tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, *fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, *tex, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status == GL_FRAMEBUFFER_COMPLETE) return true;
    snprintf(g_gl_error, sizeof g_gl_error, "framebuffer incomplete (0x%x)", status);
    glDeleteFramebuffers(1, fbo); glDeleteTextures(1, tex); *fbo = *tex = 0;
    return false;
}

// The post shader for @p chain ("pixelate vhs"), or NULL (and g_gl_error) for an unknown id.
static char *fx_source(const char *chain) {
    size_t cap = 16384, n = 0;
    char *src = malloc(cap);
    if (!src) return NULL;
    n += snprintf(src + n, cap - n,
        "#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n"
        "uniform sampler2D u_scene;\nuniform sampler2D u_cam;\nuniform float u_cam_on;\n"
        "uniform vec2 u_resolution;\nuniform float u_time;\n"
        "vec3 fx0(vec2 uv) { return texture2D(u_scene, uv).rgb; }\n");
    char list[256];
    snprintf(list, sizeof list, "%s", chain);
    int k = 0;
    for (char *save = NULL, *id = strtok_r(list, " ", &save); id; id = strtok_r(NULL, " ", &save)) {
        const struct effect *e = NULL;
        for (int i = 0; i < EFFECT_COUNT; i++) if (strcmp(g_effects[i].id, id) == 0) e = &g_effects[i];
        if (!e || k >= MAX_CHAIN) { snprintf(g_gl_error, sizeof g_gl_error, "unknown effect %s", id); free(src); return NULL; }
        char names[128];
        snprintf(names, sizeof names, "%s", e->uniforms);
        for (char *s2 = NULL, *u = strtok_r(names, " ", &s2); u; u = strtok_r(NULL, " ", &s2))
            n += snprintf(src + n, cap - n, "uniform float %s;\n", u);
        k++;
        n += snprintf(src + n, cap - n, "#define PREV fx%d\nvec3 fx%d(vec2 uv) { %s }\n#undef PREV\n", k - 1, k, e->body);
        if (n >= cap - 64) { free(src); return NULL; }
    }
    snprintf(src + n, cap - n, "void main() { gl_FragColor = vec4(clamp(fx%d(gl_FragCoord.xy / u_resolution), 0.0, 1.0), 1.0); }\n", k);
    return src;
}

// Run @p chain from now on. "" turns the post pass off. On an error the running chain stays.
static bool fx_load(const char *chain, int w, int h) {
    (void)w, (void)h;   // the frame is g_rw x g_rh (the picture, or smaller: ZEROAPP_SCALE)
    if (strcmp(chain, g_chain) == 0) return true;
    GLuint prog = 0;
    if (chain[0]) {
        char *src = fx_source(chain);
        if (!src) return false;
        prog = build_program(src);
        free(src);
        if (!prog) return false;
        if (!g_fbo && !make_target(&g_fbo, &g_fbo_tex, g_rw, g_rh)) {   // the shader's frame, as a texture the post pass reads
            glDeleteProgram(prog);
            return false;
        }
    }
    if (g_fxprog) glDeleteProgram(g_fxprog);
    g_fxprog = prog;
    if (g_fxprog) {
        glUseProgram(g_fxprog);
        fx_time_loc = glGetUniformLocation(g_fxprog, "u_time");
        fx_res_loc = glGetUniformLocation(g_fxprog, "u_resolution");
        fx_scene_loc = glGetUniformLocation(g_fxprog, "u_scene");
        if (fx_scene_loc >= 0) glUniform1i(fx_scene_loc, 0);
        const GLint cam = glGetUniformLocation(g_fxprog, "u_cam");
        if (cam >= 0) glUniform1i(cam, 1);
        fx_camon_loc = glGetUniformLocation(g_fxprog, "u_cam_on");
    }
    for (int i = 0; i < g_uniform_count; i++)
        g_uniforms[i].fxloc = g_fxprog ? glGetUniformLocation(g_fxprog, g_uniforms[i].name) : -1;
    glUseProgram(g_prog);
    snprintf(g_chain, sizeof g_chain, "%s", chain);
    printf("zeroapp: effects \"%s\"\n", g_chain);
    return true;
}

// ---- DRM / GBM -----------------------------------------------------------
struct drm {
    int fd;
    drmModeModeInfo mode;
    uint32_t conn_id, crtc_id;
    int type;                     // DRM_MODE_CONNECTOR_* driven
    drmModeCrtc *saved_crtc;
};

// Which output: ZEROAPP_OUTPUT = composite, hdmi or auto (HDMI when connected, else composite).
static int wanted_type(int fd, drmModeRes *res) {
    const char *want = getenv("ZEROAPP_OUTPUT");
    if (want && strcmp(want, "composite") == 0) return DRM_MODE_CONNECTOR_Composite;
    if (want && strcmp(want, "hdmi") == 0) return DRM_MODE_CONNECTOR_HDMIA;
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnector *c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c) continue;
        const bool hdmi = c->connector_type == DRM_MODE_CONNECTOR_HDMIA && c->connection == DRM_MODE_CONNECTED && c->count_modes > 0;
        drmModeFreeConnector(c);
        if (hdmi) return DRM_MODE_CONNECTOR_HDMIA;
    }
    return DRM_MODE_CONNECTOR_Composite;
}

// A mode for the connector: composite's own; on HDMI the preferred one if it is no bigger than
// 1280x720 (the Zero's GPU fills that at frame rate; 1080p it does not), else the largest that is.
static drmModeModeInfo pick_mode(drmModeConnector *c) {
    // ZEROAPP_MODE=1024x600 (or 1024x600@60) picks that mode if the output has it
    const char *want = getenv("ZEROAPP_MODE");
    unsigned ww = 0, wh = 0, wr = 0;
    if (want && sscanf(want, "%ux%u@%u", &ww, &wh, &wr) >= 2)
        for (int i = 0; i < c->count_modes; i++)
            if (c->modes[i].hdisplay == ww && c->modes[i].vdisplay == wh && (!wr || c->modes[i].vrefresh == wr)) return c->modes[i];
    // a mode from the kernel command line (video=HDMI-A-1:1024x600@60e) is what was asked for:
    // a screen whose EDID does not offer its own size (the 7" 1024x600 behind the HDMI splitter)
    for (int i = 0; i < c->count_modes; i++)
        if (c->modes[i].type & DRM_MODE_TYPE_USERDEF) return c->modes[i];
    if (c->connector_type != DRM_MODE_CONNECTOR_HDMIA) return c->modes[0];
    int best = -1;
    for (int i = 0; i < c->count_modes; i++) {
        const drmModeModeInfo *m = &c->modes[i];
        if (m->hdisplay > 1280 || m->vdisplay > 720 || (m->flags & DRM_MODE_FLAG_INTERLACE)) continue;
        if (m->type & DRM_MODE_TYPE_PREFERRED) return *m;
        if (best < 0 || (uint32_t)m->hdisplay * m->vdisplay > (uint32_t)c->modes[best].hdisplay * c->modes[best].vdisplay ||
            ((uint32_t)m->hdisplay * m->vdisplay == (uint32_t)c->modes[best].hdisplay * c->modes[best].vdisplay && m->vrefresh > c->modes[best].vrefresh))
            best = i;
    }
    return best >= 0 ? c->modes[best] : c->modes[0];
}

static int drm_open(struct drm *d) {
    // The first DRM device with outputs: on the Zero card0 (vc4); on the ODROID-C2 the Mali
    // (lima) is a render-only device of its own and meson-drm, the one with HDMI, may come second.
    drmModeRes *res = NULL;
    d->fd = -1;
    for (int n = 0; n < 4 && !res; n++) {
        char dev[32];
        snprintf(dev, sizeof dev, "/dev/dri/card%d", n);
        const int fd = open(dev, O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        drmModeRes *r = drmModeGetResources(fd);
        if (r && r->count_connectors > 0 && r->count_crtcs > 0) { d->fd = fd; res = r; break; }
        if (r) drmModeFreeResources(r);
        close(fd);
    }
    if (!res) { fprintf(stderr, "no DRM device with outputs\n"); return -1; }

    const int type = wanted_type(d->fd, res);
    d->type = type;
    drmModeConnector *conn = NULL;
    for (int pass = 0; pass < 2 && !conn; pass++)   // the wanted kind, else anything connected
        for (int i = 0; i < res->count_connectors; i++) {
            conn = drmModeGetConnector(d->fd, res->connectors[i]);
            if (conn && conn->connection == DRM_MODE_CONNECTED && conn->count_modes > 0 &&
                (pass == 1 || (int)conn->connector_type == type)) break;
            if (conn) { drmModeFreeConnector(conn); conn = NULL; }
        }
    if (!conn) { fprintf(stderr, "no connected connector\n"); drmModeFreeResources(res); return -1; }

    d->mode = pick_mode(conn);
    d->conn_id = conn->connector_id;
    d->type = (int)conn->connector_type;

    // The CRTC: the one its encoder drives now, else the first that encoder can drive (HDMI
    // and composite share pixel valve 2 on the Zero - CRTC 0 drives neither).
    d->crtc_id = 0;
    drmModeEncoder *enc = conn->encoder_id ? drmModeGetEncoder(d->fd, conn->encoder_id) : NULL;
    if (enc && enc->crtc_id) d->crtc_id = enc->crtc_id;
    if (enc) drmModeFreeEncoder(enc);
    for (int e = 0; e < conn->count_encoders && !d->crtc_id; e++) {
        drmModeEncoder *pe = drmModeGetEncoder(d->fd, conn->encoders[e]);
        if (!pe) continue;
        for (int c = 0; c < res->count_crtcs; c++)
            if (pe->possible_crtcs & (1u << c)) { d->crtc_id = res->crtcs[c]; break; }
        drmModeFreeEncoder(pe);
    }
    if (!d->crtc_id) d->crtc_id = res->crtcs[0];
    d->saved_crtc = drmModeGetCrtc(d->fd, d->crtc_id);

    printf("zeroapp: %s %s %ux%u@%u (connector %u, crtc %u)\n", type == DRM_MODE_CONNECTOR_HDMIA ? "HDMI" : "composite",
           d->mode.name, d->mode.hdisplay, d->mode.vdisplay, d->mode.vrefresh, d->conn_id, d->crtc_id);
    drmModeFreeConnector(conn);
    drmModeFreeResources(res);
    return 0;
}

// Auto: whether a monitor came or went on HDMI since the output was picked (the kernel's own
// state, no probe, so it costs nothing to ask now and then).
static bool output_changed(struct drm *d) {
    const char *want = getenv("ZEROAPP_OUTPUT");
    if (want && strcmp(want, "auto") != 0) return false;
    drmModeRes *res = drmModeGetResources(d->fd);
    if (!res) return false;
    bool hdmi = false;
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnector *c = drmModeGetConnectorCurrent(d->fd, res->connectors[i]);
        if (!c) continue;
        if (c->connector_type == DRM_MODE_CONNECTOR_HDMIA && c->connection == DRM_MODE_CONNECTED) hdmi = true;
        drmModeFreeConnector(c);
    }
    drmModeFreeResources(res);
    return hdmi != (d->type == DRM_MODE_CONNECTOR_HDMIA);
}

// Per-bo framebuffer, cached on the gbm_bo so we add it to DRM only once.
struct fb { uint32_t id; };
static void fb_destroy(struct gbm_bo *bo, void *data) {
    struct fb *fb = data;
    if (fb) {
        if (fb->id) drmModeRmFB(gbm_device_get_fd(gbm_bo_get_device(bo)), fb->id);
        free(fb);
    }
}
static uint32_t fb_for_bo(int fd, struct gbm_bo *bo) {
    struct fb *fb = gbm_bo_get_user_data(bo);
    if (fb) return fb->id;
    fb = calloc(1, sizeof *fb);
    uint32_t w = gbm_bo_get_width(bo), h = gbm_bo_get_height(bo);
    uint32_t stride = gbm_bo_get_stride(bo), handle = gbm_bo_get_handle(bo).u32;
    if (drmModeAddFB(fd, w, h, 24, 32, stride, handle, &fb->id)) {
        fprintf(stderr, "drmModeAddFB: %s\n", strerror(errno));
        free(fb);
        return 0;
    }
    gbm_bo_set_user_data(bo, fb, fb_destroy);
    return fb->id;
}

static void page_flip_handler(int fd, unsigned frame, unsigned sec, unsigned usec, void *data) {
    (void)fd; (void)frame; (void)sec; (void)usec;
    *(int *)data = 0;   // clear the caller's "waiting" flag
}

// ---- OSC ----------------------------------------------------------------
static int osc_open(int port) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    // read once a frame: the core's uniforms (32 partials, 8 tracks ...) pile up in between, and each
    // small packet holds a whole network buffer, so the default 208 KB dropped some
    const int rcvbuf = 1 << 20;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof rcvbuf);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((uint16_t)port);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0) { close(fd); return -1; }
    return fd;
}

static int pad4(int n) { return (n + 3) & ~3; }

// Outgoing message builder: osc_begin(path, types), then one osc_put_* per type tag.
struct osc_out { unsigned char buf[512]; int n; bool overflow; };

static void osc_put_raw(struct osc_out *m, const void *p, int len) {
    if (m->n + len > (int)sizeof m->buf) { m->overflow = true; return; }
    memcpy(m->buf + m->n, p, len);
    m->n += len;
}
static void osc_put_s(struct osc_out *m, const char *s) {
    int len = (int)strlen(s) + 1, padded = pad4(len);
    if (m->n + padded > (int)sizeof m->buf) { m->overflow = true; return; }
    memset(m->buf + m->n, 0, padded);
    memcpy(m->buf + m->n, s, len);
    m->n += padded;
}
static void osc_put_i(struct osc_out *m, int32_t v) {
    uint32_t be = htonl((uint32_t)v);
    osc_put_raw(m, &be, 4);
}
static void osc_put_f(struct osc_out *m, float f) {
    uint32_t v;
    memcpy(&v, &f, 4);
    osc_put_i(m, (int32_t)v);
}
static void osc_begin(struct osc_out *m, const char *path, const char *types) {
    m->n = 0;
    m->overflow = false;
    osc_put_s(m, path);
    char tt[24];
    snprintf(tt, sizeof tt, ",%s", types);
    osc_put_s(m, tt);
}
static void osc_send(int fd, const struct osc_out *m, const struct sockaddr_in *to) {
    if (!m->overflow) sendto(fd, m->buf, m->n, 0, (const struct sockaddr *)to, sizeof *to);
}

// The finished picture (the texture @p tex, g_rw x g_rh) shrunk to PV_W x PV_H and sent to the core.
// The read-back waits for the GPU to finish the frame; at 10 a second it costs little.
static void preview_send(int fd, GLuint tex) {
    if (!g_pv_fbo && !make_target(&g_pv_fbo, &g_pv_tex, PV_W, PV_H)) {
        fprintf(stderr, "zeroapp: no preview: %s\n", g_gl_error);
        g_pv_failed = true;
        return;
    }
    static unsigned char rgba[PV_H][PV_W][4];
    glBindFramebuffer(GL_FRAMEBUFFER, g_pv_fbo);
    glViewport(0, 0, PV_W, PV_H);
    glUseProgram(g_blit);
    glUniform2f(glGetUniformLocation(g_blit, "u_size"), (float)PV_W, (float)PV_H);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glReadPixels(0, 0, PV_W, PV_H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glUniform2f(glGetUniformLocation(g_blit, "u_size"), (float)g_width, (float)g_height);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    ++g_pv_frame;
    static unsigned char pkt[64 + PV_ROWS * PV_W * 2];
    for (int row = 0; row < PV_H; row += PV_ROWS) {
        const int rows = row + PV_ROWS <= PV_H ? PV_ROWS : PV_H - row, bytes = rows * PV_W * 2;
        struct osc_out m;
        osc_begin(&m, "/zero/pv", "iiiib");
        osc_put_i(&m, g_pv_frame);
        osc_put_i(&m, PV_W);
        osc_put_i(&m, PV_H);
        osc_put_i(&m, row);
        osc_put_i(&m, bytes);
        memcpy(pkt, m.buf, m.n);
        unsigned char *o = pkt + m.n;
        for (int r = 0; r < rows; r++) {
            const unsigned char *px = rgba[PV_H - 1 - (row + r)][0];   // GL's rows run bottom up
            for (int x = 0; x < PV_W; x++, px += 4) {
                const unsigned v = ((px[0] >> 3) << 11) | ((px[1] >> 2) << 5) | (px[2] >> 3);
                *o++ = (unsigned char)(v >> 8);
                *o++ = (unsigned char)v;
            }
        }
        sendto(fd, pkt, (size_t)(o - pkt), 0, (const struct sockaddr *)&g_peer, sizeof g_peer);
    }
}

// The overlay's 8 lines, as the core's preview shows them.
static void stats_send(int fd) {
    struct osc_out m;
    osc_begin(&m, "/zero/stats", "ssssssss");
    for (int r = 0; r < 8; r++) osc_put_s(&m, g_hud_lines[r]);
    osc_send(fd, &m, &g_peer);
}

// The cameras, for the core's picker: the choice, the running one, what is wrong, then each
// one's id and name.
static void cams_send(int fd, const struct sockaddr_in *to) {
    struct osc_out m;
    char types[4 + 2 * CAM_MAX] = "sss";
    for (int i = 0; i < g_cam_count; i++) strcat(types, "ss");
    osc_begin(&m, "/zero/cams", types);
    osc_put_s(&m, g_cam.want);
    osc_put_s(&m, g_cam.id);
    osc_put_s(&m, g_cam.error);
    for (int i = 0; i < g_cam_count; i++) {
        osc_put_s(&m, g_cams[i].id);
        osc_put_s(&m, g_cams[i].name);
    }
    osc_send(fd, &m, to);
}

static void send_catalog(int fd, const struct sockaddr_in *to) {
    catalog_scan();
    struct osc_out m;
    osc_begin(&m, "/zero/begin", "ii");
    osc_put_i(&m, g_shader_count);
    osc_put_i(&m, catalog_find(g_current));
    osc_send(fd, &m, to);
    for (int i = 0; i < g_shader_count; i++) {
        const struct shader *s = &g_shaders[i];
        osc_begin(&m, "/zero/item", "isif");
        osc_put_i(&m, i);
        osc_put_s(&m, s->file);
        osc_put_i(&m, s->nparams);
        osc_put_f(&m, fps_of(s->file));
        osc_send(fd, &m, to);
        for (int p = 0; p < s->nparams; p++) {
            const struct param *pp = &s->params[p];
            osc_begin(&m, "/zero/param", "iisfffs");
            osc_put_i(&m, i);
            osc_put_i(&m, p);
            osc_put_s(&m, pp->uniform);
            osc_put_f(&m, pp->min);
            osc_put_f(&m, pp->max);
            osc_put_f(&m, pp->def);
            osc_put_s(&m, pp->label);
            osc_send(fd, &m, to);
        }
    }
    osc_begin(&m, "/zero/size", "ii");   // where the 3B's grabber looks for a shader's spots
    osc_put_i(&m, g_width);
    osc_put_i(&m, g_height);
    osc_send(fd, &m, to);
    osc_begin(&m, "/zero/end", "i");
    osc_put_i(&m, g_shader_count);
    osc_send(fd, &m, to);
}

static void send_string(int fd, const struct sockaddr_in *to, const char *path, const char *s) {
    struct osc_out m;
    osc_begin(&m, path, "s");
    osc_put_s(&m, s);
    osc_send(fd, &m, to);
}

// Handle one incoming OSC message. Bundles are not used by the 3B and are ignored.
static void osc_handle(int fd, const unsigned char *buf, int n, const struct sockaddr_in *from) {
    int alen = (int)strnlen((const char *)buf, n);
    if (alen >= n || buf[0] != '/') return;
    const char *path = (const char *)buf;
    int off = pad4(alen + 1);
    const char *types = "";
    if (off < n && buf[off] == ',') {
        int tlen = (int)strnlen((const char *)(buf + off), n - off);
        if (off + tlen >= n) return;
        types = (const char *)(buf + off + 1);
        off += pad4(tlen + 1);
    }

    if (strcmp(path, "/zero/hud") == 0) {
        if (types[0] != 'f' || off + 4 > n) return;
        const uint32_t v = ((uint32_t)buf[off] << 24) | ((uint32_t)buf[off + 1] << 16) | ((uint32_t)buf[off + 2] << 8) | buf[off + 3];
        float f;
        memcpy(&f, &v, sizeof f);
        g_hud.on = f > 0.5f;
        return;
    }
    if (strcmp(path, "/zero/list") == 0) {
        send_catalog(fd, from);
        cams_send(fd, from);
        return;
    }
    if (strcmp(path, "/zero/watch") == 0) {
        if (strncmp(types, "ii", 2) != 0 || off + 8 > n) return;
        const bool pv = buf[off + 3] || buf[off + 2] || buf[off + 1] || buf[off];
        const bool st = buf[off + 7] || buf[off + 6] || buf[off + 5] || buf[off + 4];
        g_watch_pv_until = pv ? g_now + WATCH_SPAN : -1.0f;
        g_watch_stats_until = st ? g_now + WATCH_SPAN : -1.0f;
        return;
    }
    if (strcmp(path, "/zero/camera") == 0) {
        if (types[0] != 's' || off >= n || (int)strnlen((const char *)(buf + off), n - off) >= n - off) return;
        cam_select((const char *)(buf + off));
        return;
    }
    if (strcmp(path, "/zero/fx") == 0) {
        if (types[0] != 's' || off >= n) return;
        char chain[256];
        int slen = (int)strnlen((const char *)(buf + off), n - off);
        if (slen >= n - off) return;
        snprintf(chain, sizeof chain, "%s", (const char *)(buf + off));
        g_gl_error[0] = 0;
        if (!fx_load(chain, g_width, g_height))
            send_string(fd, from, "/zero/error", g_gl_error[0] ? g_gl_error : "effects failed");
        return;
    }
    if (strcmp(path, "/zero/shader") == 0) {
        if (types[0] != 's' || off >= n) return;
        char file[FILE_LEN];
        int slen = (int)strnlen((const char *)(buf + off), n - off);
        if (slen >= n - off) return;
        snprintf(file, sizeof file, "%s", (const char *)(buf + off));
        // plain file names from the shader dir only - never a path from the network
        if (strchr(file, '/') || strstr(file, ".frag") == NULL) {
            send_string(fd, from, "/zero/error", "bad shader name");
        } else if (strcmp(file, g_current) != 0) {
            char p[512];
            snprintf(p, sizeof p, "%s/%s", g_dir, file);
            g_gl_error[0] = 0;
            if (!load_shader(p)) send_string(fd, from, "/zero/error", g_gl_error[0] ? g_gl_error : "load failed");
        }
        send_string(fd, from, "/zero/current", g_current);
        return;
    }

    // Anything else: a float uniform, "/u_hit ,f 0.8" -> uniform float u_hit.
    if (types[0] != 'f' || off + 4 > n) return;
    uint32_t v = ((uint32_t)buf[off] << 24) | ((uint32_t)buf[off + 1] << 16) | ((uint32_t)buf[off + 2] << 8) | buf[off + 3];
    float f;
    memcpy(&f, &v, sizeof f);
    struct uniform *u = uniform_get(path + 1);
    if (u) u->value = f;
}


static void core_default(void) {
    char line[1024] = {0}, ip[64] = {0};
    const char *env = getenv("ZEROAPP_CORE");
    FILE *f = fopen("/proc/cmdline", "r");
    if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
    const char *k = strstr(line, "twonk.core=");
    if (env) snprintf(ip, sizeof ip, "%s", env);
    else if (k) sscanf(k + 15, "%63[0-9.]", ip);
    memset(&g_peer, 0, sizeof g_peer);
    g_peer.sin_family = AF_INET;
    g_peer.sin_port = htons(8001);
    g_have_peer = ip[0] && inet_pton(AF_INET, ip, &g_peer.sin_addr) == 1;
    if (g_have_peer) printf("zeroapp: core %s\n", ip);
}

static void osc_drain(int fd) {
    unsigned char buf[1024];
    struct sockaddr_in from;
    socklen_t flen = sizeof from;
    ssize_t n;
    while ((n = recvfrom(fd, buf, sizeof buf - 1, 0, (struct sockaddr *)&from, &flen)) > 0) {
        buf[n] = 0;
        g_peer = from;   // the core sends from the port it listens on
        g_have_peer = true;
        g_last_rx = g_now;
        g_osc_count++;
        osc_handle(fd, buf, (int)n, &from);
        flen = sizeof from;
    }
}

// ---- main ----------------------------------------------------------------
static float seconds_since(const struct timespec *t0) {
    struct timespec n;
    clock_gettime(CLOCK_MONOTONIC, &n);
    return (float)(n.tv_sec - t0->tv_sec) + (float)(n.tv_nsec - t0->tv_nsec) * 1e-9f;
}

int main(int argc, char **argv) {
    const char *dir = getenv("ZEROAPP_SHADER_DIR");
    snprintf(g_dir, sizeof g_dir, "%s", dir ? dir : "/usr/share/zeroapp");
    const char *arg = argc > 1 ? argv[1] : "hex.frag";
    char path[512];
    if (strchr(arg, '/')) snprintf(path, sizeof path, "%s", arg);
    else snprintf(path, sizeof path, "%s/%s", g_dir, arg);

    setvbuf(stdout, NULL, _IOLBF, 0);   // its lines reach a log as they are printed
    fps_load();
    struct drm d = {0};
    if (drm_open(&d)) return 1;
    g_width = d.mode.hdisplay;
    g_height = d.mode.vdisplay;
    if (getenv("ZEROAPP_SCALE")) g_scale = (float)atof(getenv("ZEROAPP_SCALE"));
    if (!(g_scale > 0.1f && g_scale < 1.0f)) g_scale = 1.0f;
    g_rw = (int)(g_width * g_scale + 0.5f);
    g_rh = (int)(g_height * g_scale + 0.5f);

    struct gbm_device *gbm = gbm_create_device(d.fd);
    struct gbm_surface *gs = gbm_surface_create(
        gbm, d.mode.hdisplay, d.mode.vdisplay, GBM_FORMAT_XRGB8888,
        GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
    if (!gbm || !gs) { fprintf(stderr, "gbm init failed\n"); return 1; }

    EGLDisplay dpy = eglGetDisplay((EGLNativeDisplayType)gbm);
    eglInitialize(dpy, NULL, NULL);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint cfg_attr[] = {
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
    EGLConfig cfg;
    EGLint ncfg;
    // Prefer a config whose native visual matches our GBM format.
    EGLConfig cfgs[32];
    eglChooseConfig(dpy, cfg_attr, cfgs, 32, &ncfg);
    cfg = cfgs[0];
    for (int i = 0; i < ncfg; i++) {
        EGLint id;
        eglGetConfigAttrib(dpy, cfgs[i], EGL_NATIVE_VISUAL_ID, &id);
        if (id == GBM_FORMAT_XRGB8888) { cfg = cfgs[i]; break; }
    }
    EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
    EGLSurface surf = eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)gs, NULL);
    if (ctx == EGL_NO_CONTEXT || surf == EGL_NO_SURFACE) {
        fprintf(stderr, "EGL context/surface failed\n");
        return 1;
    }
    eglMakeCurrent(dpy, surf, surf, ctx);

    // The startup shader must work; later switches over OSC fall back to the running one.
    if (!load_shader(path)) return 1;

    // Fullscreen triangle (covers clip space; gl_FragCoord drives the shader).
    static const GLfloat tri[] = { -1.f, -1.f, 3.f, -1.f, -1.f, 3.f };
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
    glViewport(0, 0, d.mode.hdisplay, d.mode.vdisplay);

    int osc = osc_open(getenv("ZEROAPP_OSC_PORT") ? atoi(getenv("ZEROAPP_OSC_PORT")) : 8000);
    if (osc < 0) fprintf(stderr, "zeroapp: OSC disabled (bind failed)\n");
    core_default();
    cam_init_gl(build_program);
    hud_init(build_program);
    {
        char err[512] = {0};
        g_game_ok = game_init(err, sizeof err) == 0;
        if (!g_game_ok) fprintf(stderr, "zeroapp: no game: %s\n", err);
    }
    if (g_scale < 1.0f) {   // the smaller picture, and the pass that stretches it to the screen
        g_blit = build_program("precision mediump float;\nuniform sampler2D u_tex;\nuniform vec2 u_size;\n"
                               "void main() { gl_FragColor = texture2D(u_tex, gl_FragCoord.xy / u_size); }\n");
        if (!g_blit || !make_target(&g_fbo, &g_fbo_tex, g_rw, g_rh) || !make_target(&g_fbo2, &g_fbo2_tex, g_rw, g_rh)) {
            fprintf(stderr, "zeroapp: scaling failed (%s), drawing at full size\n", g_gl_error);
            g_scale = 1.0f, g_rw = g_width, g_rh = g_height;
        } else {
            glUseProgram(g_blit);
            glUniform1i(glGetUniformLocation(g_blit, "u_tex"), 0);
            glUniform2f(glGetUniformLocation(g_blit, "u_size"), (float)g_width, (float)g_height);
        }
    }
    printf("zeroapp: drawing %dx%d%s\n", g_rw, g_rh, g_scale < 1.0f ? ", stretched to the screen" : "");
    glUseProgram(g_prog);

    // First frame -> set the CRTC, then page-flip from here on.
    struct gbm_bo *bo = NULL, *prev = NULL;
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    bool first = true;
    float last_check = 0.0f;
    float fps_since = 0.0f;   // the frame rate, for the log every 30 s
    int fps_frames = 0;
    float frame_start = 0.0f;   // the last frame's start, for the overlay's frame times
    float pv_last = -1.0f;      // when the last preview frame went to the core
    while (1) {
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        float t = (now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) * 1e-9f;
        // The Mali-450 computes in 16-bit floats whatever the precision asked for: past a few
        // hundred seconds u_time would step by 0.25 s and more. The shaders get a time that wraps
        // at 8 pi s instead (steps of 1/64 s); sin(t), sin(2t), sin(t/2), sin(t/4) run on unbroken.
        const float shader_t = (float)fmod((now.tv_sec - t0.tv_sec) + (now.tv_nsec - t0.tv_nsec) * 1e-9, TIME_WRAP);
        g_now = t;
        if (osc >= 0) osc_drain(osc);

        // the core hasn't spoken for a while: tell it where we are (it may have restarted)
        if (osc >= 0 && g_have_peer && t - g_last_rx > 5.0f && t - g_last_hello > 2.0f) {
            g_last_hello = t;
            struct osc_out m;
            osc_begin(&m, "/zero/hello", "");
            osc_send(osc, &m, &g_peer);
        }
        static bool was_down, landed;   // a finger landing: the game fires there
        if (touch_poll(t)) {
            if (g_touch.down && !was_down) landed = true;
            was_down = g_touch.down;
            struct uniform *u;
            if ((u = uniform_get("u_touch_x"))) u->value = g_touch.x;
            if ((u = uniform_get("u_touch_y"))) u->value = g_touch.y;
            if ((u = uniform_get("u_touch"))) u->value = g_touch.down ? 1.0f : 0.0f;
            if (osc >= 0 && g_have_peer && !g_game) {   // the game's screen does not play the core's pad
                struct osc_out m;
                osc_begin(&m, "/zero/touch", "fff");
                osc_put_f(&m, g_touch.x);
                osc_put_f(&m, g_touch.y);
                osc_put_f(&m, g_touch.down ? 1.0f : 0.0f);
                osc_send(osc, &m, &g_peer);
            }
        }
        cam_poll(t, d.mode.hdisplay, d.mode.vdisplay);
        static unsigned cams_told;
        if (cams_told != g_cam.changes && osc >= 0 && g_have_peer) {
            cams_told = g_cam.changes;
            cams_send(osc, &g_peer);
        }
        const float camon = cam_live(t) ? 1.0f : 0.0f;
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_cam.tex);
        glActiveTexture(GL_TEXTURE0);

        // the shader: to the screen, or (effects on, or drawn smaller) into the texture the next pass reads
        const bool scaled = g_scale < 1.0f;
        const int pw = scaled ? g_rw : d.mode.hdisplay, ph = scaled ? g_rh : d.mode.vdisplay;
        glBindFramebuffer(GL_FRAMEBUFFER, g_fxprog || scaled ? g_fbo : 0);
        glViewport(0, 0, pw, ph);
        glUseProgram(g_prog);
        if (u_time_loc >= 0) glUniform1f(u_time_loc, shader_t);
        if (u_res_loc >= 0) glUniform2f(u_res_loc, (float)pw, (float)ph);
        if (u_camon_loc >= 0) glUniform1f(u_camon_loc, camon);
        for (int i = 0; i < g_uniform_count; i++)
            if (g_uniforms[i].loc >= 0) glUniform1f(g_uniforms[i].loc, g_uniforms[i].value);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        if (g_game && g_game_ok) {   // NEON SIEGE over the sky, before the effects take the picture
            static float game_last = -1.0f;
            game_frame(game_last < 0.0f ? 0.0f : t - game_last, pw, ph, g_touch.x, g_touch.y, g_touch.down, landed, tri);
            game_last = t;
            struct game_cue cue[32];
            const int n = game_take_cues(cue, 32);
            for (int i = 0; i < n && osc >= 0 && g_have_peer; i++) {
                struct osc_out m;
                osc_begin(&m, "/zero/sfx", "ifff");
                osc_put_i(&m, cue[i].sound);
                osc_put_f(&m, cue[i].pan);
                osc_put_f(&m, cue[i].pitch);
                osc_put_f(&m, cue[i].gain);
                osc_send(osc, &m, &g_peer);
            }
        }
        landed = false;
        if (g_fxprog) {
            glBindFramebuffer(GL_FRAMEBUFFER, scaled ? g_fbo2 : 0);
            glUseProgram(g_fxprog);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, g_fbo_tex);
            if (fx_time_loc >= 0) glUniform1f(fx_time_loc, shader_t);
            if (fx_res_loc >= 0) glUniform2f(fx_res_loc, (float)pw, (float)ph);
            if (fx_camon_loc >= 0) glUniform1f(fx_camon_loc, camon);
            for (int i = 0; i < g_uniform_count; i++)
                if (g_uniforms[i].fxloc >= 0) glUniform1f(g_uniforms[i].fxloc, g_uniforms[i].value);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        if (scaled) {   // the small picture, stretched to the screen
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, d.mode.hdisplay, d.mode.vdisplay);
            glUseProgram(g_blit);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, g_fxprog ? g_fbo2_tex : g_fbo_tex);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        // the core's preview: the picture before the overlay (the core draws its own), while it asks
        if (scaled && osc >= 0 && g_have_peer && t < g_watch_pv_until && !g_pv_failed &&
            t - pv_last >= PV_PERIOD) {
            pv_last = t;
            preview_send(osc, g_fxprog ? g_fbo2_tex : g_fbo_tex);
        }
        const bool stats_wanted = osc >= 0 && g_have_peer && t < g_watch_stats_until;
        if (g_hud.on || stats_wanted) {
            if (hud_update(t, g_osc_count, t - g_last_rx, pw, ph, g_current, g_chain) && stats_wanted) stats_send(osc);
            hud_draw(d.mode.hdisplay, d.mode.vdisplay);
        }
        eglSwapBuffers(dpy, surf);
        const float swapped = seconds_since(&t0);
        ++fps_frames;
        fps_frame(swapped);
        if (t - fps_since >= 30.0f) {
            printf("zeroapp: %.1f fps (%dx%d), %s on average %.1f\n", fps_frames / (t - fps_since), pw, ph, g_current,
                   fps_of(g_current));
            fps_since = t, fps_frames = 0;
            fps_save();
        }

        bo = gbm_surface_lock_front_buffer(gs);
        uint32_t fb = fb_for_bo(d.fd, bo);
        if (first) {
            if (drmModeSetCrtc(d.fd, d.crtc_id, fb, 0, 0, &d.conn_id, 1, &d.mode))
                fprintf(stderr, "zeroapp: drmModeSetCrtc: %s\n", strerror(errno));
            first = false;
        } else {
            int waiting = 1;
            if (drmModePageFlip(d.fd, d.crtc_id, fb, DRM_MODE_PAGE_FLIP_EVENT, &waiting) == 0) {
                drmEventContext ev = { .version = 2, .page_flip_handler = page_flip_handler };
                while (waiting) {
                    fd_set fds;
                    FD_ZERO(&fds);
                    FD_SET(d.fd, &fds);
                    if (select(d.fd + 1, &fds, NULL, NULL, NULL) <= 0) break;
                    drmHandleEvent(d.fd, &ev);   // calls page_flip_handler -> clears waiting
                }
            } else if (drmModeSetCrtc(d.fd, d.crtc_id, fb, 0, 0, &d.conn_id, 1, &d.mode)) {
                static int told = 0;
                if (!told++) fprintf(stderr, "zeroapp: page flip and drmModeSetCrtc failed: %s\n", strerror(errno));
            }
        }
        // a monitor plugged in or out: start again on the other output (zeroapp-run relaunches)
        if (t - last_check > 2.0f) {
            last_check = t;
            if (output_changed(&d)) { printf("zeroapp: output changed, restarting\n"); return 0; }
        }
        if (prev) gbm_surface_release_buffer(gs, prev);
        prev = bo;
        const float flipped = seconds_since(&t0);
        if (frame_start > 0.0f) hud_frame(t - frame_start, swapped - t, flipped - swapped);
        frame_start = t;
    }
    return 0;
}
