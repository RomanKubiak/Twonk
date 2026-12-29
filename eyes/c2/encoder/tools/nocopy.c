// nocopy: a shader drawn, turned into NV12 by the GPU in a buffer the encoder reads itself, and encoded. No CPU copy.
//
//   gcc -O2 -o nocopy nocopy.c -lEGL -lGLESv2 -lgbm
//   echo N | sudo tee /sys/module/amvenc_v4l2/parameters/copy_in      # Y afterwards: ffmpeg is faster with it
//   sudo ./nocopy /dev/videoN seconds file.frag...                    # c2app stopped: both share the GPU
//
// Writes file.frag.h264; only the first holds the stream header, so join them with cat to play the others.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <fcntl.h>
#include <gbm.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#define W 1280
#define H 720
#define N 3
#define DIE(x) do { perror(x); return 1; } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static double cpu(void) { struct timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static char *slurp(const char *p) { FILE *f = fopen(p, "rb"); if (!f) exit(3); fseek(f, 0, 2); long n = ftell(f); rewind(f); char *s = malloc(n + 1); n = fread(s, 1, n, f); s[n] = 0; fclose(f); return s; }
static GLuint prog(const char *v, const char *f)
{
    GLuint p = glCreateProgram(); const char *s[2] = {v, f};
    for (int i = 0; i < 2; i++) { GLuint k = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); glShaderSource(k, 1, &s[i], 0), glCompileShader(k); char l[2000] = ""; glGetShaderInfoLog(k, 2000, 0, l); if (*l) puts(l); glAttachShader(p, k); }
    glBindAttribLocation(p, 0, "pos"), glLinkProgram(p); GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) puts("no link"), exit(4); return p;
}
#define VS(o) "attribute vec2 pos; varying vec2 a,b,c,d; void main(){ gl_Position=vec4(pos,0.,1.); vec2 u=vec2(pos.x*.5+.5,.5-pos.y*.5);" o "}"
int main(int argc, char **argv)
{
    int fd = open("/dev/dri/card0", O_RDWR), v = open(argv[1], O_RDWR | O_NONBLOCK); double secs = atof(argv[2]);
    if (fd < 0 || v < 0) DIE("open");
    struct gbm_device *g = gbm_create_device(fd); EGLDisplay d = eglGetDisplay((EGLNativeDisplayType)g);
    if (!eglInitialize(d, 0, 0)) return puts("no EGL"), 1;
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint want[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE}, two[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}, n; EGLConfig cf;
    eglChooseConfig(d, want, &cf, 1, &n); eglMakeCurrent(d, 0, 0, eglCreateContext(d, cf, 0, two));
    printf("%s\n", glGetString(GL_RENDERER));
    PFNEGLCREATEIMAGEKHRPROC mk = (void *)eglGetProcAddress("eglCreateImageKHR"); PFNGLEGLIMAGETARGETTEXTURE2DOESPROC tt = (void *)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    GLuint t2[N], f2[N], tex, fbo; int dfd[N]; glGenTextures(N, t2), glGenFramebuffers(N, f2);
    for (int i = 0; i < N; i++) {
        struct gbm_bo *bo = gbm_bo_create(g, W / 4, H * 3 / 2, GBM_FORMAT_ABGR8888, GBM_BO_USE_SCANOUT | GBM_BO_USE_LINEAR | GBM_BO_USE_RENDERING);
        if (!bo) DIE("bo");
        dfd[i] = gbm_bo_get_fd(bo); if (!i) printf("stride %u, fd %d, %ld bytes\n", gbm_bo_get_stride(bo), dfd[i], (long)lseek(dfd[i], 0, SEEK_END));
        if (gbm_bo_get_stride(bo) != W) return puts("stride does not fit"), 1;
        EGLint at[] = {EGL_WIDTH, W / 4, EGL_HEIGHT, H * 3 / 2, EGL_LINUX_DRM_FOURCC_EXT, GBM_FORMAT_ABGR8888, EGL_DMA_BUF_PLANE0_FD_EXT, dfd[i], EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0, EGL_DMA_BUF_PLANE0_PITCH_EXT, W, EGL_NONE};
        EGLImageKHR im = mk(d, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, 0, at); if (!im) return printf("no image %x\n", eglGetError()), 1;
        glBindTexture(GL_TEXTURE_2D, t2[i]), tt(GL_TEXTURE_2D, im); glBindFramebuffer(GL_FRAMEBUFFER, f2[i]), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t2[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return puts("fbo incomplete"), 1;
    }
    glGenTextures(1, &tex), glBindTexture(GL_TEXTURE_2D, tex), glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 512, 300, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo), glBindFramebuffer(GL_FRAMEBUFFER, fbo), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    static const float q[] = {-1, -1, 3, -1, -1, 3}; glEnableVertexAttribArray(0), glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, q);
    GLuint py = prog(VS("float s=1./1280.; a=u+vec2(-1.5*s,0.); b=u+vec2(-.5*s,0.); c=u+vec2(.5*s,0.); d=u+vec2(1.5*s,0.);"),
        "precision mediump float; uniform sampler2D s; varying vec2 a,b,c,d; const vec3 k=vec3(.183,.614,.062); void main(){ gl_FragColor=vec4(dot(texture2D(s,a).rgb,k),dot(texture2D(s,b).rgb,k),dot(texture2D(s,c).rgb,k),dot(texture2D(s,d).rgb,k))+.0627; }");
    GLuint pc = prog(VS("float s=1./1280.; a=u-vec2(s,0.); b=u+vec2(s,0.); c=a; d=b;"),
        "precision mediump float; uniform sampler2D s; varying vec2 a,b,c,d; const vec3 U=vec3(-.101,-.339,.439),V=vec3(.439,-.399,-.040); void main(){ vec3 x=texture2D(s,a).rgb,y=texture2D(s,b).rgb; gl_FragColor=vec4(dot(x,U),dot(x,V),dot(y,U),dot(y,V))+.502; }");
    struct v4l2_format fo = {.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE}; fo.fmt.pix_mp = (struct v4l2_pix_format_mplane){.width = W, .height = H, .pixelformat = V4L2_PIX_FMT_NV12, .num_planes = 1}; if (ioctl(v, VIDIOC_S_FMT, &fo)) DIE("fmt");
    struct v4l2_streamparm sp = {.type = fo.type}; sp.parm.output.timeperframe.numerator = 1, sp.parm.output.timeperframe.denominator = 30; ioctl(v, VIDIOC_S_PARM, &sp);
    struct v4l2_control ct = {V4L2_CID_MPEG_VIDEO_BITRATE, 4500000}; if (ioctl(v, VIDIOC_S_CTRL, &ct)) perror("bitrate");
    struct v4l2_requestbuffers ro = {.count = N, .type = fo.type, .memory = V4L2_MEMORY_DMABUF}, rc = {.count = 4, .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, .memory = V4L2_MEMORY_MMAP};
    if (ioctl(v, VIDIOC_REQBUFS, &ro)) DIE("reqbufs dmabuf"); if (ioctl(v, VIDIOC_REQBUFS, &rc)) DIE("reqbufs out");
    void *mem[8]; struct v4l2_plane pl; struct v4l2_buffer b;
#define BUF(t, mm, i) memset(&pl, 0, sizeof pl), memset(&b, 0, sizeof b), b.type = t, b.memory = mm, b.index = i, b.length = 1, b.m.planes = &pl
    for (unsigned i = 0; i < rc.count; i++) { BUF(rc.type, V4L2_MEMORY_MMAP, i); if (ioctl(v, VIDIOC_QUERYBUF, &b)) DIE("query"); mem[i] = mmap(0, pl.length, PROT_READ, MAP_SHARED, v, pl.m.mem_offset); if (ioctl(v, VIDIOC_QBUF, &b)) DIE("qbuf out"); }
    if (ioctl(v, VIDIOC_STREAMON, &fo.type) || ioctl(v, VIDIOC_STREAMON, &rc.type)) DIE("streamon");
    int total = 0;
    for (int a = 3; a < argc; a++) {
        GLuint p = prog("attribute vec2 pos; void main(){ gl_Position=vec4(pos,0.,1.); }", slurp(argv[a])); glUseProgram(p); glUniform2f(glGetUniformLocation(p, "u_resolution"), 512, 300);
        for (char *s = slurp(argv[a]); (s = strstr(s, "uniform float ")); s++) { char nm[64]; float lo, hi, df; if (sscanf(s, "uniform float %63[A-Za-z0-9_] ; // @param %f %f %f", nm, &lo, &hi, &df) == 4) glUniform1f(glGetUniformLocation(p, nm), df); }
        GLint tm = glGetUniformLocation(p, "u_time"); char nm[300]; snprintf(nm, 300, "%s.h264", argv[a]); FILE *o = fopen(nm, "wb");
        double enc = 0, t0 = 0, c0 = 0; int k = 0, warm = 5; long bytes = 0;
        for (;;) {
            if (k == warm) t0 = now(), c0 = cpu(), enc = 0;
            if (k > warm && now() - t0 > secs) break;
            glBindTexture(GL_TEXTURE_2D, tex);
            glBindFramebuffer(GL_FRAMEBUFFER, fbo), glViewport(0, 0, 512, 300), glUseProgram(p), glUniform1f(tm, 3.f + k / 30.f), glDrawArrays(GL_TRIANGLES, 0, 3);
            int i = total % N; glBindFramebuffer(GL_FRAMEBUFFER, f2[i]);
            glViewport(0, 0, W / 4, H), glUseProgram(py), glDrawArrays(GL_TRIANGLES, 0, 3); glViewport(0, H, W / 4, H / 2), glUseProgram(pc), glDrawArrays(GL_TRIANGLES, 0, 3); glFinish();
            double e = now(); BUF(fo.type, V4L2_MEMORY_DMABUF, i); pl.m.fd = dfd[i], pl.length = pl.bytesused = W * H * 3 / 2; if (ioctl(v, VIDIOC_QBUF, &b)) DIE("qbuf dmabuf");
            struct pollfd pf = {v, POLLIN}; if (poll(&pf, 1, 2000) < 1) return puts("nothing came"), 1;
            BUF(rc.type, V4L2_MEMORY_MMAP, 0); if (ioctl(v, VIDIOC_DQBUF, &b)) DIE("dq"); fwrite(mem[b.index], 1, pl.bytesused, o), bytes += pl.bytesused; if (ioctl(v, VIDIOC_QBUF, &b)) DIE("requeue");
            pf.events = POLLOUT; poll(&pf, 1, 2000); BUF(fo.type, V4L2_MEMORY_DMABUF, 0); if (ioctl(v, VIDIOC_DQBUF, &b)) DIE("dq in");
            enc += now() - e; k++, total++;
        }
        double T = now() - t0; int m = k - warm; fclose(o); glBindFramebuffer(GL_FRAMEBUFFER, f2[(total - 1) % N]);
        printf("%s: %.1f ms a frame all in, encoding %.1f ms, cpu %.1f ms, %d frames, %.1f KB a frame, gl %x\n", argv[a], T / m * 1e3, enc / m * 1e3, (cpu() - c0) / m * 1e3, k, bytes / 1024. / k, glGetError());
    }
    return 0;
}
