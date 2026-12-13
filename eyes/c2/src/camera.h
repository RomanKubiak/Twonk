// The analog grabber (stk1160, em28xx, usbtv or any UVC camera): V4L2 YUYV frames, uploaded as
// an RGBA texture half as wide (Y0 U Y1 V per texel) and turned into RGB by a small pass into
// cam_tex. Shaders and post effects read it as `uniform sampler2D u_cam` (texture unit 1, the
// right way up in uv like u_scene); u_cam_on is 1 while frames arrive. No grabber: a black
// texel and u_cam_on 0; it is looked for every 2 s, so it can be plugged in at any time.
#pragma once
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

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
} g_cam = {.fd = -1};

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

static void cam_close(void) {
    if (g_cam.fd < 0) return;
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    ioctl(g_cam.fd, VIDIOC_STREAMOFF, &type);
    for (int i = 0; i < g_cam.nbuf; i++) munmap(g_cam.buf[i], g_cam.len[i]);
    g_cam.nbuf = 0;
    close(g_cam.fd);
    g_cam.fd = -1;
    printf("zeroapp: camera gone\n");
}

static bool cam_try(const char *dev) {
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) return false;
    struct v4l2_capability cap = {0};
    const unsigned need = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
    unsigned caps = 0;
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0)
        caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ? cap.device_caps : cap.capabilities;
    if ((caps & need) != need) { close(fd); return false; }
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
    if (g_cam.nbuf < 2 || ioctl(fd, VIDIOC_STREAMON, &type)) { cam_close(); return false; }
    g_cam.w = f.fmt.pix.width;
    g_cam.h = f.fmt.pix.height;
    printf("zeroapp: camera %s (%s) %dx%d\n", dev, (const char *)cap.card, g_cam.w, g_cam.h);
    return true;
}

// Take the newest frame, if one came, into cam_tex. Restores the viewport to @p vw x @p vh,
// the framebuffer to 0 and texture unit 0.
static void cam_poll(float now, int vw, int vh) {
    if (!g_cam.prog) return;
    if (g_cam.fd < 0) {
        if (now - g_cam.last_try < 2.0f) return;
        g_cam.last_try = now;
        char dev[32];
        for (int i = 0; i < 10 && g_cam.fd < 0; i++) {
            snprintf(dev, sizeof dev, "/dev/video%d", i);
            cam_try(dev);
        }
        if (g_cam.fd < 0) return;
    }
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
