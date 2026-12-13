// xiao-midi-bridge: an ALSA sequencer port, "XIAO Synth", joined both ways to the XIAO MIDI
// Synthesizer's USB serial port. What the core sends to the port goes out as bytes to the
// ESP32-C3 (whose firmware passes it on to the SAM2695); what the firmware sends back (its
// identity, state dumps, button presses) comes out of the port for the core to read.
//
//   xiao-midi-bridge [TTY]     default: the first /dev/serial/by-id/usb-Espressif_*
//
// The port is there from the start, so the core can be set to use it whether or not the synth is
// plugged in; the serial port is (re)opened whenever it appears, and what arrives while it is away
// is dropped.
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
    const int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) return;
    struct termios t;
    if (tcgetattr(fd, &t) == 0) {
        cfmakeraw(&t);
        t.c_cflag &= ~HUPCL;   // closing must not toggle the lines (DTR/RTS can reset an ESP32)
        t.c_cflag |= CLOCAL | CREAD;
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        tcsetattr(fd, TCSANOW, &t);
    }
    tcflush(fd, TCIFLUSH);     // whatever the boot ROM printed before we came
    tty = fd;
    fprintf(stderr, "xiao-midi-bridge: joined to %s\n", path);
}

static void closeTty(const char* why)
{
    fprintf(stderr, "xiao-midi-bridge: the synth went away (%s)\n", why);
    close(tty);
    tty = -1;
}

static void writeAll(const unsigned char* p, long n)
{
    openTty();
    while (tty >= 0 && n > 0) {
        const ssize_t w = write(tty, p, (size_t)n);
        if (w < 0 && errno == EINTR) continue;
        if (w < 0 && errno == EAGAIN) {   // its buffer is full: wait for room (USB keeps up with any MIDI)
            struct pollfd pfd = {tty, POLLOUT, 0};
            if (poll(&pfd, 1, 1000) <= 0) {
                closeTty("it stopped taking bytes");
                return;
            }
            continue;
        }
        if (w <= 0) {
            closeTty(strerror(errno));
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
    if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) {
        fprintf(stderr, "xiao-midi-bridge: no ALSA sequencer\n");
        return 1;
    }
    snd_seq_set_client_name(seq, "XIAO Synth");
    const int port = snd_seq_create_simple_port(seq, "XIAO Synth",
                                                SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE |
                                                    SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_DUPLEX,
                                                SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_MIDI_GM |
                                                    SND_SEQ_PORT_TYPE_HARDWARE | SND_SEQ_PORT_TYPE_APPLICATION);
    if (port < 0) {
        fprintf(stderr, "xiao-midi-bridge: could not make the port\n");
        return 1;
    }
    snd_midi_event_t* toBytes;   // the core's events, out to the synth
    snd_midi_event_t* toEvents;  // the synth's bytes, in to the core
    snd_midi_event_new(4096, &toBytes);  // room for a SysEx in one piece
    snd_midi_event_new(4096, &toEvents);
    snd_midi_event_no_status(toBytes, 1); // every message whole
    openTty();
    fprintf(stderr, "xiao-midi-bridge: port %d:%d ready\n", snd_seq_client_id(seq), port);

    const int seqFds = snd_seq_poll_descriptors_count(seq, POLLIN);
    struct pollfd fds[8];
    for (;;) {
        openTty();
        int n = snd_seq_poll_descriptors(seq, fds, (unsigned)(seqFds < 7 ? seqFds : 7), POLLIN);
        const int ttyAt = n;
        if (tty >= 0) fds[n++] = (struct pollfd){tty, POLLIN, 0};
        if (poll(fds, (nfds_t)n, tty >= 0 ? -1 : 1000) < 0 && errno != EINTR) break;

        // the core -> the synth
        for (;;) {
            snd_seq_event_t* ev = NULL;
            const int r = snd_seq_event_input(seq, &ev);
            if (r == -EAGAIN || r == -ENOSPC) break;   // ENOSPC: input overran, carry on
            if (r < 0 || !ev) break;
            unsigned char buf[4096];
            const long len = snd_midi_event_decode(toBytes, buf, sizeof buf, ev);
            if (len > 0) writeAll(buf, len);
        }

        // the synth -> the core
        if (tty >= 0 && ttyAt < n && (fds[ttyAt].revents & (POLLIN | POLLHUP | POLLERR))) {
            unsigned char buf[512];
            const ssize_t got = read(tty, buf, sizeof buf);
            if (got == 0 || (got < 0 && errno != EAGAIN && errno != EINTR)) {
                closeTty(got == 0 ? "end of file" : strerror(errno));
                continue;
            }
            for (ssize_t i = 0; i < got; ++i) {
                snd_seq_event_t ev;
                snd_seq_ev_clear(&ev);
                if (snd_midi_event_encode_byte(toEvents, buf[i], &ev) <= 0) continue;   // not a whole message yet
                snd_seq_ev_set_source(&ev, port);
                snd_seq_ev_set_subs(&ev);
                snd_seq_ev_set_direct(&ev);
                snd_seq_event_output_direct(seq, &ev);
            }
        }
    }
    return 1;
}
