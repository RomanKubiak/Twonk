/* osc_recv - tiny OSC-over-UDP monitor. Zero dependencies.
 *
 * Prints every OSC message arriving on a UDP port, so you can confirm the 3B's
 * sender (or `osc_send`) is reaching this machine before pointing glslViewer at it.
 *
 *   make            # build
 *   ./osc_recv 8000 # listen on port 8000 (glslViewer's default here)
 *
 * Handles the argument types the groovecan sender uses: f (float32) and i (int32).
 */
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* round up to the next multiple of 4 (OSC pads strings/blobs to 4 bytes) */
static int pad4(int n) { return (n + 3) & ~3; }

/* read a big-endian float32 at p */
static float be_float(const unsigned char *p) {
    uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                 ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

static int be_int(const unsigned char *p) {
    return (int)(((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                 ((uint32_t)p[2] << 8) | (uint32_t)p[3]);
}

int main(int argc, char **argv) {
    int port = (argc > 1) ? atoi(argv[1]) : 8000;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short)port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }
    printf("osc_recv: listening on udp/%d\n", port);

    unsigned char buf[2048];
    for (;;) {
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, NULL, NULL);
        if (n <= 0) continue;

        /* address pattern */
        int addr_len = (int)strnlen((char *)buf, (size_t)n);
        if (addr_len >= n) continue;
        const char *path = (char *)buf;
        int off = pad4(addr_len + 1);
        if (off >= n || buf[off] != ',') { printf("%s\n", path); continue; }

        /* type tag string */
        const char *tags = (char *)(buf + off + 1);
        int tag_len = (int)strnlen((char *)(buf + off), (size_t)(n - off));
        int args = off + pad4(tag_len + 1);

        printf("%-12s", path);
        for (const char *t = tags; *t && args + 4 <= n; ++t, args += 4) {
            if (*t == 'f')      printf(" %.4f", be_float(buf + args));
            else if (*t == 'i') printf(" %d", be_int(buf + args));
            else                printf(" <%c?>", *t);
        }
        printf("\n");
        fflush(stdout);
    }
}
