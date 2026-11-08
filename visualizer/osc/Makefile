# Debug OSC tools for the groovecan visualizer link. Zero dependencies.
#   make            build osc_recv + osc_send
#   ./osc_recv 8000                      # watch what arrives
#   ./osc_send 127.0.0.1 8000 /u_hit 1.0 # poke a uniform
CFLAGS ?= -O2 -Wall -Wextra

all: osc_recv osc_send

osc_recv: osc_recv.c
	$(CC) $(CFLAGS) -o $@ $<

osc_send: osc_send.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f osc_recv osc_send

.PHONY: all clean
