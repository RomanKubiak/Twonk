// The C2's touch screen (any evdev device with BTN_TOUCH and absolute X/Y, multitouch or not):
// the first finger, as 0..1 with y up (the core's X/Y pad's way round). It is looked for every
// 2 s, so the screen can be plugged in at any time.
#pragma once
#include <dirent.h>
#include <linux/input.h>

static struct {
    int fd;
    int minx, maxx, miny, maxy;
    bool mt;                  // multitouch: slot 0 is the finger that counts
    int slot;
    float x, y;
    bool down, changed;
    float last_try;
} g_touch = {.fd = -1};

#define BIT_SET(a, b) ((a[(b) / (8 * sizeof(long))] >> ((b) % (8 * sizeof(long)))) & 1)

static bool touch_try(const char *dev) {
    int fd = open(dev, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return false;
    unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = {0}, abs_[ABS_MAX / (8 * sizeof(long)) + 1] = {0};
    ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
    ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs_), abs_);
    const bool mt = BIT_SET(abs_, ABS_MT_POSITION_X) && BIT_SET(abs_, ABS_MT_POSITION_Y);
    if (!BIT_SET(keys, BTN_TOUCH) || !(mt || (BIT_SET(abs_, ABS_X) && BIT_SET(abs_, ABS_Y)))) { close(fd); return false; }
    struct input_absinfo ax = {0}, ay = {0};
    ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_X : ABS_X), &ax);
    ioctl(fd, EVIOCGABS(mt ? ABS_MT_POSITION_Y : ABS_Y), &ay);
    if (ax.maximum <= ax.minimum || ay.maximum <= ay.minimum) { close(fd); return false; }
    g_touch.fd = fd;
    g_touch.mt = mt;
    g_touch.minx = ax.minimum; g_touch.maxx = ax.maximum;
    g_touch.miny = ay.minimum; g_touch.maxy = ay.maximum;
    g_touch.slot = 0;
    g_touch.down = false;
    char name[64] = "?";
    ioctl(fd, EVIOCGNAME(sizeof name), name);
    printf("zeroapp: touch %s (%s)%s\n", dev, name, mt ? " multitouch" : "");
    return true;
}

// Read what came. True when the finger moved, landed or lifted since the last call.
static bool touch_poll(float now) {
    if (g_touch.fd < 0) {
        if (now - g_touch.last_try < 2.0f) return false;
        g_touch.last_try = now;
        DIR *d = opendir("/dev/input");
        if (!d) return false;
        for (struct dirent *e; g_touch.fd < 0 && (e = readdir(d));) {
            if (strncmp(e->d_name, "event", 5)) continue;
            char dev[288];
            snprintf(dev, sizeof dev, "/dev/input/%s", e->d_name);
            touch_try(dev);
        }
        closedir(d);
        if (g_touch.fd < 0) return false;
    }
    struct input_event ev[32];
    ssize_t n;
    bool report = false;
    while ((n = read(g_touch.fd, ev, sizeof ev)) > 0) {
        for (int i = 0; i < (int)(n / sizeof ev[0]); i++) {
            const struct input_event *e = &ev[i];
            if (e->type == EV_ABS) {
                if (e->code == ABS_MT_SLOT) g_touch.slot = e->value;
                const bool ours = g_touch.mt ? g_touch.slot == 0 : true;
                const int cx = g_touch.mt ? ABS_MT_POSITION_X : ABS_X, cy = g_touch.mt ? ABS_MT_POSITION_Y : ABS_Y;
                if (ours && e->code == cx) {
                    g_touch.x = (float)(e->value - g_touch.minx) / (g_touch.maxx - g_touch.minx);
                    g_touch.changed = true;
                } else if (ours && e->code == cy) {
                    g_touch.y = 1.0f - (float)(e->value - g_touch.miny) / (g_touch.maxy - g_touch.miny);
                    g_touch.changed = true;
                }
            } else if (e->type == EV_KEY && e->code == BTN_TOUCH) {
                g_touch.down = e->value != 0;
                g_touch.changed = true;
            } else if (e->type == EV_SYN && e->code == SYN_REPORT && g_touch.changed) {
                g_touch.changed = false;
                report = true;
            }
        }
    }
    if (n < 0 && errno != EAGAIN && errno != EINTR) {   // unplugged
        close(g_touch.fd);
        g_touch.fd = -1;
        printf("zeroapp: touch gone\n");
        if (g_touch.down) { g_touch.down = false; return true; }
    }
    if (g_touch.x < 0.0f) g_touch.x = 0.0f; else if (g_touch.x > 1.0f) g_touch.x = 1.0f;
    if (g_touch.y < 0.0f) g_touch.y = 0.0f; else if (g_touch.y > 1.0f) g_touch.y = 1.0f;
    return report;
}
