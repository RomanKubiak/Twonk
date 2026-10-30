/*
 * fbanim - a simple moving test animation on the Linux framebuffer.
 *
 * Draws to /dev/fb0, which on the groovecan Zero 2 W is the composite (PAL)
 * output via vc4 KMS fbdev emulation. It is a quick "is the TV output alive"
 * test: a scrolling colour-bar background with a bouncing white box and a
 * blinking corner marker, so both colour and motion are obvious on the screen.
 *
 *   fbanim [-d /dev/fb0] [-f fps]
 *
 * Works for 16/24/32 bpp visuals by packing pixels from the fb_var_screeninfo
 * colour bitfields, so it does not care about the exact RGB layout.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/fb.h>

static volatile sig_atomic_t stop;
static void on_signal(int sig) { (void)sig; stop = 1; }

static inline uint32_t pack(const struct fb_var_screeninfo *v,
                            uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t pr = (uint32_t)(r >> (8 - v->red.length))   << v->red.offset;
    uint32_t pg = (uint32_t)(g >> (8 - v->green.length)) << v->green.offset;
    uint32_t pb = (uint32_t)(b >> (8 - v->blue.length))  << v->blue.offset;
    return pr | pg | pb;
}

static inline void put(uint8_t *line, uint32_t x, uint32_t bytespp, uint32_t px)
{
    uint8_t *p = line + (size_t)x * bytespp;
    switch (bytespp) {
    case 4: p[0] = px; p[1] = px >> 8; p[2] = px >> 16; p[3] = px >> 24; break;
    case 3: p[0] = px; p[1] = px >> 8; p[2] = px >> 16; break;
    default: p[0] = px; p[1] = px >> 8; break; /* 16 bpp */
    }
}

int main(int argc, char **argv)
{
    const char *dev = "/dev/fb0";
    int fps = 25;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-d") && i + 1 < argc) dev = argv[++i];
        else if (!strcmp(argv[i], "-f") && i + 1 < argc) fps = atoi(argv[++i]);
    }
    if (fps < 1) fps = 1;

    int fd = open(dev, O_RDWR);
    if (fd < 0) { perror(dev); return 1; }

    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &var) < 0 ||
        ioctl(fd, FBIOGET_FSCREENINFO, &fix) < 0) {
        perror("ioctl FBIOGET_*SCREENINFO");
        close(fd);
        return 1;
    }
    if (var.bits_per_pixel < 16) {
        fprintf(stderr, "fbanim: need >= 16 bpp, got %u\n", var.bits_per_pixel);
        close(fd);
        return 1;
    }

    uint32_t w = var.xres, h = var.yres;
    uint32_t bytespp = var.bits_per_pixel / 8;
    size_t maplen = fix.smem_len;
    uint8_t *fb = mmap(NULL, maplen, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); close(fd); return 1; }

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    /* a draw buffer one screen wide, reused per row */
    uint8_t *row = malloc((size_t)w * bytespp);
    if (!row) { fprintf(stderr, "fbanim: out of memory\n"); return 1; }

    const uint32_t box = h / 5;            /* bouncing box size */
    int32_t bx = 0, by = 0, dx = 3, dy = 2;
    struct timespec frame = { 0, (long)(1000000000L / fps) };

    for (uint32_t t = 0; !stop; t++) {
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t x = 0; x < w; x++) {
                /* scrolling diagonal colour bars */
                uint8_t v = (uint8_t)(x + y + t * 4);
                uint8_t r = v;
                uint8_t g = (uint8_t)(v + 85);
                uint8_t b = (uint8_t)(v + 170);
                /* bouncing white box */
                if (x >= (uint32_t)bx && x < (uint32_t)bx + box &&
                    y >= (uint32_t)by && y < (uint32_t)by + box)
                    r = g = b = 255;
                /* blinking corner marker (top-left 16x16) */
                if (x < 16 && y < 16)
                    r = g = b = (t & 8) ? 255 : 0;
                put(row, x, bytespp, pack(&var, r, g, b));
            }
            memcpy(fb + (size_t)(y + var.yoffset) * fix.line_length
                      + (size_t)var.xoffset * bytespp,
                   row, (size_t)w * bytespp);
        }
        bx += dx; by += dy;
        if (bx < 0 || bx + (int32_t)box >= (int32_t)w) { dx = -dx; bx += dx; }
        if (by < 0 || by + (int32_t)box >= (int32_t)h) { dy = -dy; by += dy; }
        nanosleep(&frame, NULL);
    }

    free(row);
    munmap(fb, maplen);
    close(fd);
    return 0;
}
