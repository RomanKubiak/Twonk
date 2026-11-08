/* osc_send - tiny OSC-over-UDP sender. Zero dependencies.
 *
 * Fires one OSC message with float arguments - enough to poke a shader uniform in
 * glslViewer (or osc_recv) without running the full groovecan app.
 *
 *   make
 *   ./osc_send 127.0.0.1 8000 /u_hit 1.0
 *   ./osc_send 127.0.0.1 8000 /u_color 1.0 0.0 0.5
 *
 * (The real sender is built into the core; this is for testing the link.)
 */
#include <arpa/inet.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void put(unsigned char **p, const void *src, int n) {
    memcpy(*p, src, (size_t)n);
    *p += n;
}
/* write an OSC string: bytes + NUL, padded with NULs to a 4-byte boundary */
static void put_str(unsigned char **p, const char *s) {
    int len = (int)strlen(s);
    put(p, s, len);
    int total = (len + 4) & ~3;      /* len+1 NUL, then pad to 4 */
    while (len < total) { *(*p)++ = 0; ++len; }
}
static void put_be32(unsigned char **p, uint32_t v) {
    unsigned char b[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 8), (unsigned char)v};
    put(p, b, 4);
}

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s <host> <port> <path> <float> [float...]\n", argv[0]);
        return 2;
    }
    const char *host = argv[1];
    const char *port = argv[2];
    const char *path = argv[3];
    int nargs = argc - 4;

    unsigned char buf[2048], *p = buf;
    put_str(&p, path);

    char tags[256];
    tags[0] = ',';
    for (int i = 0; i < nargs && i < 254; ++i) tags[1 + i] = 'f';
    tags[1 + nargs] = 0;
    put_str(&p, tags);

    for (int i = 0; i < nargs; ++i) {
        float f = strtof(argv[4 + i], NULL);
        uint32_t bits;
        memcpy(&bits, &f, sizeof(bits));
        put_be32(&p, bits);
    }

    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, port, &hints, &res) != 0 || !res) {
        fprintf(stderr, "cannot resolve %s:%s\n", host, port);
        return 1;
    }
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { perror("socket"); return 1; }
    if (sendto(fd, buf, (size_t)(p - buf), 0, res->ai_addr, res->ai_addrlen) < 0)
        perror("sendto");
    freeaddrinfo(res);
    close(fd);
    return 0;
}
