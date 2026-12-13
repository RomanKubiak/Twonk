// xiao-midi-bridge: an ALSA sequencer port, "XIAO Synth", whose MIDI goes out as bytes to the
// XIAO MIDI Synthesizer's USB serial port (the ESP32-C3 passes them on to the SAM2695).
//
//   xiao-midi-bridge [TTY]     default: the first /dev/serial/by-id/usb-Espressif_*
//
// The port is there from the start, so the core can be set to send to it whether or not the
// synth is plugged in; the serial port is (re)opened whenever it appears, and what arrives while
// it is away is dropped.
//
//   gcc -O2 -Wall -o xiao-midi-bridge xiao-midi-bridge.c -lasound
#include <alsa/asoundlib.h>
#include <errno.h>
#include <fcntl.h>
#include <glob.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static const char* fixedPath = NULL;
static int tty = -1;
static time_t lastTry = 0;

static const char* findTty(void)
{
    static char path[512];
    if (fixedPath) return access(fixedPath, F_OK) == 0 ? fixedPath : NULL;
    glob_t g;
    const char* found = NULL;
    if (glob("/dev/serial/by-id/usb-Espressif_*", 0, NULL, &g) == 0 && g.gl_pathc > 0) {
        snprintf(path, sizeof path, "%s", g.gl_pathv[0]);
        found = path;
    }
    globfree(&g);
    return found;
}

static void openTty(void)
{
    const time_t now = time(NULL);
    if (tty >= 0 || now == lastTry) return;   // at most once a second while it is away
    lastTry = now;
    const char* path = findTty();
    if (!path) return;
    const int fd = open(path, O_WRONLY | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return;
    struct termios t;
    if (tcgetattr(fd, &t) == 0) {
        cfmakeraw(&t);
        t.c_cflag &= ~HUPCL;   // closing must not toggle the lines (DTR/RTS can reset an ESP32)
        t.c_cflag |= CLOCAL;
        tcsetattr(fd, TCSANOW, &t);
    }
    fcntl(fd, F_SETFL, 0);     // blocking writes from here: USB keeps up with any MIDI
    tty = fd;
    fprintf(stderr, "xiao-midi-bridge: sending to %s\n", path);
}

static void writeAll(const unsigned char* p, long n)
{
    openTty();
    while (tty >= 0 && n > 0) {
        const ssize_t w = write(tty, p, (size_t)n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) {
            fprintf(stderr, "xiao-midi-bridge: the synth went away (%s)\n", strerror(errno));
            close(tty);
            tty = -1;
            return;
        }
        p += w;
        n -= w;
    }
}

int main(int argc, char** argv)
{
    if (argc > 1) fixedPath = argv[1];
    signal(SIGPIPE, SIG_IGN);
    snd_seq_t* seq;
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, 0) < 0) {
        fprintf(stderr, "xiao-midi-bridge: no ALSA sequencer\n");
        return 1;
    }
    snd_seq_set_client_name(seq, "XIAO Synth");
    const int port = snd_seq_create_simple_port(seq, "XIAO Synth",
                                                SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                                SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_MIDI_GM |
                                                    SND_SEQ_PORT_TYPE_HARDWARE | SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) {
        fprintf(stderr, "xiao-midi-bridge: could not make the port\n");
        return 1;
    }
    snd_midi_event_t* coder;
    snd_midi_event_new(4096, &coder);   // room for a SysEx in one piece
    snd_midi_event_no_status(coder, 1); // every message whole: the chip need not track running status
    openTty();
    fprintf(stderr, "xiao-midi-bridge: port %d:%d ready\n", snd_seq_client_id(seq), port);
    for (;;) {
        snd_seq_event_t* ev = NULL;
        const int r = snd_seq_event_input(seq, &ev);
        if (r == -EAGAIN || r == -ENOSPC) continue;   // ENOSPC: input overran, carry on
        if (r < 0 || !ev) continue;
        unsigned char buf[4096];
        const long n = snd_midi_event_decode(coder, buf, sizeof buf, ev);
        if (n > 0) writeAll(buf, n);
    }
}
