// evo_play: send a timed list of MIDI messages to raw MIDI ports, for evo_compare.py.
//
//   evo_play SCHEDULE PORT0 [PORT1 ...]      ports as ALSA names, e.g. hw:2,0,0 hw:5,0,1
//
// SCHEDULE has one message a line: "<ms from start> <port index> <hex bytes...>". Each
// message goes out at its time (CLOCK_MONOTONIC, absolute), whole - a SysEx dump included.
//
//   gcc -O2 -Wall -o evo_play evo_play.c -lasound
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void at(const struct timespec* start, long ms)
{
    struct timespec t = *start;
    t.tv_sec += ms / 1000;
    t.tv_nsec += (ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) t.tv_sec++, t.tv_nsec -= 1000000000L;
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) != 0) {}
}

int main(int argc, char** argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: %s SCHEDULE PORT0 [PORT1 ...]\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "r");
    if (!f) { perror(argv[1]); return 1; }
    int ports = argc - 2;
    snd_rawmidi_t* out[8] = {0};
    for (int p = 0; p < ports && p < 8; p++)
        if (snd_rawmidi_open(NULL, &out[p], argv[2 + p], 0) < 0) {
            fprintf(stderr, "evo_play: cannot open %s\n", argv[2 + p]);
            return 1;
        }
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    char line[4096];
    long sent = 0;
    while (fgets(line, sizeof line, f)) {
        char* s = line;
        long ms = strtol(s, &s, 10);
        int port = (int)strtol(s, &s, 10);
        unsigned char bytes[1024];
        int n = 0;
        for (;;) {
            char* e;
            long b = strtol(s, &e, 16);
            if (e == s || n >= (int)sizeof bytes) break;
            bytes[n++] = (unsigned char)b;
            s = e;
        }
        if (n == 0 || port < 0 || port >= ports) continue;
        at(&start, ms);
        snd_rawmidi_write(out[port], bytes, n);
        snd_rawmidi_drain(out[port]);
        sent++;
    }
    for (int p = 0; p < ports; p++) snd_rawmidi_close(out[p]);
    fprintf(stderr, "evo_play: %ld messages sent\n", sent);
    return 0;
}
