// shot: compile shaders on the C2's GPU, time them, and save a picture of each, without the screen.
//
//   gcc -O2 -o shot shot.c -lEGL -lGLESv2 -lgbm -lm
//   ./shot [-p] [-s WxH] [-t seconds,...] [-u name=value]... [-n frames] file.frag...
//
// Draws at 512x300 (c2app's size) into a texture. For each file: "ok" or the compiler's words, the mean time of a
// frame at the times given, and file.<time>.ppm. Stop c2app for the timing: both share the GPU.
// -p: without a GPU's node, for a PC (Mesa draws; true 32-bit floats: how the shader was meant to look).
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <fcntl.h>
#include <gbm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *s = malloc(n + 1);
    if (fread(s, 1, n, f) != (size_t)n) n = 0;
    s[n] = 0;
    fclose(f);
    return s;
}

static GLuint part(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok) return s;
    char log[4000] = "";
    glGetShaderInfoLog(s, sizeof log, NULL, log);
    printf("  DOES NOT COMPILE\n%s\n", log);
    return 0;
}

int main(int argc, char **argv)
{
    int w = 512, h = 300, frames = 6, times = 1, uniforms = 0, soft = 0;
    double at[16] = {3.0};
    char *names[32];
    float values[32];
    int c;
    while ((c = getopt(argc, argv, "ps:t:u:n:")) != -1) {
        if (c == 's') sscanf(optarg, "%dx%d", &w, &h);
        if (c == 'p') soft = 1;
        if (c == 'n') frames = atoi(optarg);
        if (c == 't') { times = 0; for (char *p = strtok(optarg, ","); p && times < 16; p = strtok(NULL, ",")) at[times++] = atof(p); }
        if (c == 'u' && uniforms < 32) { char *e = strchr(optarg, '='); if (e) *e = 0, names[uniforms] = optarg, values[uniforms++] = atof(e + 1); }
    }
    int fd = soft ? -1 : open("/dev/dri/renderD128", O_RDWR);
    struct gbm_device *gbm = fd < 0 ? NULL : gbm_create_device(fd);
    EGLDisplay d = soft ? EGL_NO_DISPLAY : eglGetDisplay((EGLNativeDisplayType)gbm);
    if (soft) d = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL), gbm = gbm ? gbm : (void *)1;
    if (!gbm || !eglInitialize(d, NULL, NULL)) { fprintf(stderr, "no GPU\n"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint want[] = {EGL_SURFACE_TYPE, soft ? EGL_PBUFFER_BIT : EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE}, two[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLConfig config;
    EGLint n = 0;
    eglChooseConfig(d, want, &config, 1, &n);
    EGLContext context = eglCreateContext(d, config, EGL_NO_CONTEXT, two);
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) { fprintf(stderr, "no context\n"); return 1; }
    printf("%s, %dx%d\n", glGetString(GL_RENDERER), w, h);
    GLuint tex, fbo;
    glGenTextures(1, &tex), glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glGenFramebuffers(1, &fbo), glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glViewport(0, 0, w, h);
    static const float quad[] = {-1, -1, 3, -1, -1, 3};
    glEnableVertexAttribArray(0), glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, quad);
    unsigned char *px = malloc(w * h * 4);
    int bad = 0;
    for (int i = optind; i < argc; i++) {
        char *src = slurp(argv[i]);
        printf("%s\n", argv[i]), fflush(stdout);
        if (!src) { printf("  cannot be read\n"), bad = 1; continue; }
        const double begun = now();
        GLuint vs = part(GL_VERTEX_SHADER, "attribute vec2 pos; void main(){ gl_Position = vec4(pos, 0.0, 1.0); }"), fs = part(GL_FRAGMENT_SHADER, src), prog = glCreateProgram();
        if (!fs) { bad = 1; continue; }
        glAttachShader(prog, vs), glAttachShader(prog, fs), glBindAttribLocation(prog, 0, "pos"), glLinkProgram(prog);
        GLint ok = 0;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) { char log[4000] = ""; glGetProgramInfoLog(prog, sizeof log, NULL, log); printf("  DOES NOT LINK\n%s\n", log), bad = 1; continue; }
        glUseProgram(prog);
        for (char *p = src; (p = strstr(p, "uniform float ")); p++) {   // the @param defaults
            char name[64];
            float lo, hi, def;
            if (sscanf(p, "uniform float %63[A-Za-z0-9_] ; // @param %f %f %f", name, &lo, &hi, &def) == 4) glUniform1f(glGetUniformLocation(prog, name), def);
        }
        for (int u = 0; u < uniforms; u++) glUniform1f(glGetUniformLocation(prog, names[u]), values[u]);
        glUniform2f(glGetUniformLocation(prog, "u_resolution"), w, h);
        const GLint time = glGetUniformLocation(prog, "u_time");
        for (int t = 0; t < times; t++) {
            glUniform1f(time, at[t]);
            glDrawArrays(GL_TRIANGLES, 0, 3), glFinish();
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
            if (t == 0) printf("  ok, compiled in %.1f s\n", now() - begun);
            const double from = now();
            int k = 0;
            while (k < frames && now() - from < 6.0) { glDrawArrays(GL_TRIANGLES, 0, 3), glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px + (w * h - 1) * 4); k++; }
            const double ms = (now() - from) / k * 1000.0;
            long sum = 0;
            for (int q = 0; q < w * h * 4 - 4; q++) if (q % 4 != 3) sum += px[q];
            printf("  t %.2f: %.0f ms a frame, %.0f fps, mean level %.0f, gl %x\n", at[t], ms, 1000.0 / ms, sum / (w * h * 3.0), glGetError()), fflush(stdout);
            char out[600];
            snprintf(out, sizeof out, "%s.%g.ppm", argv[i], at[t]);
            FILE *f = fopen(out, "wb");
            if (!f) continue;
            fprintf(f, "P6 %d %d 255\n", w, h);
            for (int y = h - 1; y >= 0; y--) for (int x = 0; x < w; x++) fwrite(px + (y * w + x) * 4, 1, 3, f);
            fclose(f);
        }
        glDeleteProgram(prog), free(src);
    }
    return bad;
}
