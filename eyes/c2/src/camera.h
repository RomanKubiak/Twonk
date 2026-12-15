// The cameras: the analog grabber (stk1160, em28xx, usbtv), the USB microscope, any UVC camera.
// One at a time - each takes most of the one USB bus's isochronous time, so two cannot stream -
// the one the core picked (/zero/camera), else the first there is. V4L2 YUYV frames, uploaded as
// an RGBA texture half as wide (Y0 U Y1 V per texel) and turned into RGB by a small pass into
// cam_tex. Shaders and post effects read it as `uniform sampler2D u_cam` (texture unit 1, the
// right way up in uv like u_scene); u_cam_on is 1 while frames arrive. No camera: a black
// texel and u_cam_on 0; they are looked for every 2 s, so one can be plugged in at any time.
#pragma once
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>

#define CAM_BUFS 4
static struct {
    int fd;
    int w, h;                       // the frame (the driver may change what is asked)
    void *buf[CAM_BUFS];
    size_t len[CAM_BUFS];
    int nbuf;
    GLuint yuyv, tex, fbo, prog;    // tex: the RGB picture shaders see
    int texw, texh;                 // tex's size (0 = still the black texel)
    float last_try, last_frame;
    int frames;                     // pictures taken so far (the overlay's frame rate)
    char id[64];                    // the open one's id ("" = none)
    char want[64];                  // "auto", "off" or an id (cam_select)
    char error[96];                 // why the picked one is not running ("" = nothing wrong)
    unsigned changes;               // counts changes of the list, the open one and the error
} g_cam = {.fd = -1, .want = "auto"};

// The cameras connected now.
#define CAM_MAX 6
static struct camera {
    char node[16];                  // "video3"
    struct timespec made;           // /dev/video3's ctime: another one after a replug
    char id[64];                    // what the driver calls it, "#2" after a second of the same
    char name[40];                  // for people: "MICROSCOPE", "GRABBER", else the id
    float failed;                   // when it last failed to start (0 = it has not)
} g_cams[CAM_MAX];
static int g_cam_count;

static const char *CAM_FRAG =
    "precision mediump float;\n"
    "uniform sampler2D u_yuyv;\nuniform vec2 u_size;\n"
    "void main() {\n"
    "  vec2 f = gl_FragCoord.xy;\n"
    "  vec4 t = texture2D(u_yuyv, vec2((floor(f.x * 0.5) + 0.5) / (u_size.x * 0.5), 1.0 - f.y / u_size.y));\n"
    "  float y = mod(floor(f.x), 2.0) < 0.5 ? t.r : t.b;\n"
    "  float u = t.g - 0.5, v = t.a - 0.5; y = 1.164 * (y - 0.0627);\n"
    "  gl_FragColor = vec4(y + 1.596 * v, y - 0.392 * u - 0.813 * v, y + 2.017 * u, 1.0);\n"
    "}\n";

static void cam_tex_params(void) {
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

// GL side; call once with a current context.
static void cam_init_gl(GLuint (*build)(const char *)) {
    static const unsigned char black[4] = {0, 0, 0, 255};
    glGenTextures(1, &g_cam.tex);
    glBindTexture(GL_TEXTURE_2D, g_cam.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
    cam_tex_params();
    glGenTextures(1, &g_cam.yuyv);
    glBindTexture(GL_TEXTURE_2D, g_cam.yuyv);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g_cam.prog = build(CAM_FRAG);
    if (!g_cam.prog) fprintf(stderr, "zeroapp: camera shader failed - no camera\n");
}

static void cam_stop(void) {
    if (g_cam.fd < 0) return;
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    ioctl(g_cam.fd, VIDIOC_STREAMOFF, &type);
    for (int i = 0; i < g_cam.nbuf; i++) munmap(g_cam.buf[i], g_cam.len[i]);
    g_cam.nbuf = 0;
    close(g_cam.fd);
    g_cam.fd = -1;
}

static void cam_close(void) {
    if (g_cam.fd < 0) return;
    cam_stop();
    printf("zeroapp: camera %s closed\n", g_cam.id);
    g_cam.id[0] = 0;
    g_cam.changes++;
}

static void cam_error(const char *text) {
    if (strcmp(text, g_cam.error) == 0) return;
    snprintf(g_cam.error, sizeof g_cam.error, "%s", text);
    g_cam.changes++;
    if (text[0]) fprintf(stderr, "zeroapp: camera: %s\n", text);
}

// One line of a file in sysfs, without its newline; "" when there is none.
static void cam_sysfs(const char *node, const char *file, char *out, size_t size) {
    char p[128];
    out[0] = 0;
    snprintf(p, sizeof p, "/sys/class/video4linux/%s/%s", node, file);
    FILE *f = fopen(p, "r");
    if (!f) return;
    if (!fgets(out, (int)size, f)) out[0] = 0;
    fclose(f);
    size_t n = strlen(out);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == ' ')) out[--n] = 0;
}

// Whether /dev/@p node gives pictures this can use (YUYV, streamed); its driver's name in @p driver.
static bool cam_usable(const char *node, char *driver, size_t size) {
    char dev[32];
    snprintf(dev, sizeof dev, "/dev/%s", node);
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) return false;
    struct v4l2_capability cap = {0};
    unsigned caps = 0;
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0)
        caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
    const unsigned need = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
    bool yuyv = false;
    for (unsigned i = 0; (caps & need) == need && !yuyv; i++) {
        struct v4l2_fmtdesc f = {.index = i, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE};
        if (ioctl(fd, VIDIOC_ENUM_FMT, &f)) break;
        yuyv = f.pixelformat == V4L2_PIX_FMT_YUYV;
    }
    close(fd);
    snprintf(driver, size, "%s", (const char *)cap.driver);
    return yuyv;
}

// Look at what is connected. A device is opened only when it is new, not at every look.
static void cam_scan(void) {
    static struct { char node[16]; struct timespec made; } useless[16];   // looked at, no camera
    static int nuseless;
    struct camera found[CAM_MAX];
    int n = 0;
    for (int i = 0; i < 32 && n < CAM_MAX; i++) {
        char node[16], dev[32];
        snprintf(node, sizeof node, "video%d", i);
        snprintf(dev, sizeof dev, "/dev/%s", node);
        struct stat st;
        if (stat(dev, &st)) continue;
        #define SAME(e) (strcmp((e).node, node) == 0 && (e).made.tv_sec == st.st_ctim.tv_sec && (e).made.tv_nsec == st.st_ctim.tv_nsec)
        int k;
        for (k = 0; k < g_cam_count && !SAME(g_cams[k]); k++) {}
        if (k < g_cam_count) { found[n++] = g_cams[k]; continue; }
        for (k = 0; k < nuseless && !SAME(useless[k]); k++) {}
        if (k < nuseless) continue;
        #undef SAME
        struct camera c = {0};
        char driver[32] = "", card[40], vid[8], pid[8];
        if (!cam_usable(node, driver, sizeof driver)) {
            k = nuseless < 16 ? nuseless++ : i % 16;
            snprintf(useless[k].node, sizeof useless[k].node, "%s", node);
            useless[k].made = st.st_ctim;
            continue;
        }
        snprintf(c.node, sizeof c.node, "%s", node);
        c.made = st.st_ctim;
        cam_sysfs(node, "name", card, sizeof card);
        cam_sysfs(node, "device/../idVendor", vid, sizeof vid);
        cam_sysfs(node, "device/../idProduct", pid, sizeof pid);
        snprintf(c.id, sizeof c.id, "%s", card[0] ? card : node);
        for (int twin = 2, again = 1; again; twin++) {   // a second one of the same make
            again = 0;
            for (int j = 0; j < n; j++) again |= strcmp(found[j].id, c.id) == 0;
            for (int j = 0; j < g_cam_count; j++) again |= strcmp(g_cams[j].id, c.id) == 0 && strcmp(g_cams[j].node, node) != 0;
            if (again) snprintf(c.id, sizeof c.id, "%s#%d", card, twin);
        }
        const char *suffix = strrchr(c.id, '#');
        if (strcmp(vid, "05e3") == 0 && strcmp(pid, "0510") == 0) snprintf(c.name, sizeof c.name, "MICROSCOPE%s", suffix ? suffix : "");
        else if (strcmp(driver, "uvcvideo") != 0) snprintf(c.name, sizeof c.name, "GRABBER%s", suffix ? suffix : "");
        else snprintf(c.name, sizeof c.name, "%.39s", c.id);
        printf("zeroapp: camera found: %s (%s, %s)\n", c.name, c.id, dev);
        found[n++] = c;
    }
    bool same = n == g_cam_count;
    for (int i = 0; same && i < n; i++) same = strcmp(found[i].id, g_cams[i].id) == 0;
    memcpy(g_cams, found, sizeof found[0] * (size_t)n);
    g_cam_count = n;
    if (!same) g_cam.changes++;
}

// The core's choice: "auto" (the first there is), "off" or a camera's id. One that is not
// connected is waited for, the first there is shown meanwhile.
static void cam_select(const char *want) {
    if (!want[0]) want = "auto";
    if (strcmp(want, g_cam.want) == 0) return;
    snprintf(g_cam.want, sizeof g_cam.want, "%s", want);
    g_cam.last_try = -10.0f;   // now, not at the next look
    for (int i = 0; i < g_cam_count; i++) g_cams[i].failed = 0.0f;
    g_cam.changes++;
}

// Which of g_cams is to run: an index, or -1.
static int cam_choice(float now) {
    if (strcmp(g_cam.want, "off") == 0) return -1;
    for (int i = 0; i < g_cam_count; i++)
        if (strcmp(g_cams[i].id, g_cam.want) == 0) return i;
    for (int i = 0; i < g_cam_count; i++)   // one that would not start gives way to the next for 10 s
        if (g_cams[i].failed == 0.0f || now - g_cams[i].failed > 10.0f) return i;
    return g_cam_count > 0 ? 0 : -1;
}

static bool cam_try(const struct camera *c) {
    char dev[32];
    snprintf(dev, sizeof dev, "/dev/%.15s", c->node);
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) return false;
    v4l2_std_id std = V4L2_STD_PAL;   // analog grabbers: PAL first (NTSC cameras still sync on most)
    ioctl(fd, VIDIOC_S_STD, &std);
    struct v4l2_format f = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE};
    f.fmt.pix.width = 720;
    f.fmt.pix.height = 576;
    f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
    f.fmt.pix.field = V4L2_FIELD_ANY;
    if (ioctl(fd, VIDIOC_S_FMT, &f) || f.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV
        || f.fmt.pix.width < 2 || f.fmt.pix.bytesperline != f.fmt.pix.width * 2) { close(fd); return false; }
    struct v4l2_requestbuffers rb = {.count = CAM_BUFS, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP};
    if (ioctl(fd, VIDIOC_REQBUFS, &rb) || rb.count < 2) { close(fd); return false; }
    g_cam.fd = fd;
    g_cam.nbuf = 0;
    for (unsigned i = 0; i < rb.count && i < CAM_BUFS; i++) {
        struct v4l2_buffer b = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE, .memory = V4L2_MEMORY_MMAP, .index = i};
        if (ioctl(fd, VIDIOC_QUERYBUF, &b)) break;
        void *p = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, b.m.offset);
        if (p == MAP_FAILED) break;
        g_cam.buf[i] = p;
        g_cam.len[i] = b.length;
        g_cam.nbuf++;
        ioctl(fd, VIDIOC_QBUF, &b);
    }
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (g_cam.nbuf < 2 || ioctl(fd, VIDIOC_STREAMON, &type)) {
        const int e = errno;   // ENOSPC: no isochronous time left on the bus
        cam_stop();
        errno = e;
        return false;
    }
    g_cam.w = f.fmt.pix.width;
    g_cam.h = f.fmt.pix.height;
    snprintf(g_cam.id, sizeof g_cam.id, "%s", c->id);
    g_cam.changes++;
    printf("zeroapp: camera %s (%s, %s) %dx%d\n", c->name, c->id, dev, g_cam.w, g_cam.h);
    return true;
}

// The running camera's name; "" without one.
static const char *cam_name(void) {
    for (int i = 0; i < g_cam_count; i++)
        if (g_cam.fd >= 0 && strcmp(g_cams[i].id, g_cam.id) == 0) return g_cams[i].name;
    return "";
}

// Take the newest frame, if one came, into cam_tex. Restores the viewport to @p vw x @p vh,
// the framebuffer to 0 and texture unit 0.
static void cam_poll(float now, int vw, int vh) {
    if (!g_cam.prog) return;
    if (now - g_cam.last_try >= 2.0f) {   // what is connected, and whether another is to run
        g_cam.last_try = now;
        cam_scan();
        const int k = cam_choice(now);
        if (g_cam.fd >= 0 && (k < 0 || strcmp(g_cams[k].id, g_cam.id) != 0)) cam_close();
        if (k < 0) cam_error("");
        else if (g_cam.fd < 0) {
            errno = 0;
            if (cam_try(&g_cams[k])) {
                g_cams[k].failed = 0.0f;
                cam_error("");
            } else {
                g_cams[k].failed = now > 0.0f ? now : 0.001f;
                char text[96];
                snprintf(text, sizeof text, "%s: %s", g_cams[k].name, errno == ENOSPC ? "NO ROOM ON THE USB BUS" : "WILL NOT START");
                cam_error(text);
            }
        }
    }
    if (g_cam.fd < 0) return;
    // drain to the newest frame; the ones before it go straight back
    struct v4l2_buffer b, got;
    bool have = false;
    for (;;) {
        memset(&b, 0, sizeof b);
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.memory = V4L2_MEMORY_MMAP;
        if (ioctl(g_cam.fd, VIDIOC_DQBUF, &b)) {
            if (errno == EAGAIN || errno == EINTR) break;
            cam_close();   // unplugged (ENODEV) or broken
            return;
        }
        if (have) ioctl(g_cam.fd, VIDIOC_QBUF, &got);
        got = b;
        have = true;
    }
    if (!have) return;
    if (got.bytesused >= (unsigned)(g_cam.w * g_cam.h * 2)) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_cam.yuyv);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g_cam.w / 2, g_cam.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_cam.buf[got.index]);
        if (g_cam.texw != g_cam.w || g_cam.texh != g_cam.h) {   // (re)size the picture and its framebuffer
            glBindTexture(GL_TEXTURE_2D, g_cam.tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, g_cam.w, g_cam.h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
            if (!g_cam.fbo) glGenFramebuffers(1, &g_cam.fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, g_cam.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_cam.tex, 0);
            g_cam.texw = g_cam.w;
            g_cam.texh = g_cam.h;
            glBindTexture(GL_TEXTURE_2D, g_cam.yuyv);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, g_cam.fbo);
        glViewport(0, 0, g_cam.w, g_cam.h);
        glUseProgram(g_cam.prog);
        glUniform1i(glGetUniformLocation(g_cam.prog, "u_yuyv"), 0);
        glUniform2f(glGetUniformLocation(g_cam.prog, "u_size"), (float)g_cam.w, (float)g_cam.h);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, vw, vh);
        g_cam.last_frame = now;
        g_cam.frames++;
    }
    ioctl(g_cam.fd, VIDIOC_QBUF, &got);
}

// Frames are arriving (the last one is under half a second old).
static bool cam_live(float now) { return g_cam.fd >= 0 && g_cam.texw > 0 && now - g_cam.last_frame < 0.5f; }
