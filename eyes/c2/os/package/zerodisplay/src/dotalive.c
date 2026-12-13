/*
 * dotalive: "still alive" animation on the Pimoroni Micro Dot pHAT.
 *
 * The pHAT is six 5x7 LED digits driven by three IS31FL3730 chips on I2C (0x63, 0x62, 0x61 from
 * left to right), two digits per chip. A sine wave scrolls across the 30 columns; the decimal
 * points blink once a second. While the text file (default /run/dotalive.txt) has content, that
 * text scrolls instead, one character at a time, and is re-read after every pass.
 * SIGTERM / SIGINT clears the display and exits.
 *
 *   dotalive [-d /dev/i2c-1] [-b brightness 0..127] [-t textfile]
 */
#include "font5x7.h"

#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define W 30 /* 6 digits x 5 columns */
#define H 7

enum {
	CMD_MODE = 0x00,
	CMD_MATRIX_1 = 0x01,
	CMD_UPDATE = 0x0c,
	CMD_OPTIONS = 0x0d,
	CMD_MATRIX_2 = 0x0e,
	CMD_BRIGHTNESS = 0x19,
};
#define MODE_8X8_BOTH 0x18 /* 8x8 matrices, matrix 1 and 2 enabled */
#define OPTIONS 0x0e       /* 35 mA row current, no audio input */

static const uint8_t chip[3] = { 0x63, 0x62, 0x61 };

static volatile sig_atomic_t stop;
static int fd;

static int wr(uint8_t addr, uint8_t reg, const uint8_t *data, size_t n)
{
	uint8_t buf[16];

	if (ioctl(fd, I2C_SLAVE, addr) < 0)
		return -1;
	buf[0] = reg;
	memcpy(buf + 1, data, n);
	return write(fd, buf, n + 1) == (ssize_t)(n + 1) ? 0 : -1;
}

static int wr1(uint8_t addr, uint8_t reg, uint8_t val)
{
	return wr(addr, reg, &val, 1);
}

/*
 * fb[y][x] with x 0..29 left to right, y 0..6 top to bottom. On each chip the left digit is
 * matrix 2 (one byte per row, bit = column) and the right digit is matrix 1 (one byte per
 * column, bit = row). Bit 7 of the last byte is the digit's decimal point.
 */
static int show(uint8_t fb[H][W], int dots)
{
	for (int c = 0; c < 3; c++) {
		uint8_t m1[8] = { 0 }, m2[8] = { 0 };

		for (int y = 0; y < H; y++)
			for (int x = 0; x < 5; x++) {
				if (fb[y][10 * c + x])
					m2[y] |= 1 << x;
				if (fb[y][10 * c + 5 + x])
					m1[x] |= 1 << y;
			}
		if (dots) {
			m2[6] |= 0x80;
			m1[7] |= 0x80;
		}
		if (wr(chip[c], CMD_MATRIX_1, m1, 8) || wr(chip[c], CMD_MATRIX_2, m2, 8) ||
		    wr1(chip[c], CMD_UPDATE, 0x01))
			return -1;
	}
	return 0;
}

static void put_char(uint8_t fb[H][W], int digit, char c)
{
	if (c >= 'a' && c <= 'z')
		c -= 'a' - 'A'; /* capitals read better on 5x7 */
	if (c < 0x20 || c > 0x7e)
		c = '?';
	for (int x = 0; x < 5; x++)
		for (int y = 0; y < H; y++)
			fb[y][digit * 5 + x] = (font5x7[c - 0x20][x] >> y) & 1;
}

/* the text file as one line ("|" between lines), empty when missing */
static size_t load_text(const char *path, char *text, size_t size)
{
	FILE *f = fopen(path, "r");
	size_t n = 0;
	int c;

	if (!f)
		return 0;
	while ((c = fgetc(f)) != EOF && n + 4 < size) {
		if (c == '\n') {
			if (n > 0 && text[n - 1] != ' ') {
				text[n++] = ' ';
				text[n++] = '|';
				text[n++] = ' ';
			}
		} else if (c != '\r') {
			text[n++] = (char)c;
		}
	}
	fclose(f);
	text[n] = '\0';
	return n;
}

static void on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

int main(int argc, char **argv)
{
	const char *dev = "/dev/i2c-1";
	const char *text_path = "/run/dotalive.txt";
	int brightness = 40, opt;
	uint8_t fb[H][W];
	static char text[16384];
	size_t text_len = 0, text_pos = 0;

	while ((opt = getopt(argc, argv, "d:b:t:")) != -1) {
		if (opt == 'd')
			dev = optarg;
		else if (opt == 'b')
			brightness = atoi(optarg) & 0x7f;
		else if (opt == 't')
			text_path = optarg;
		else {
			fprintf(stderr, "usage: %s [-d /dev/i2c-1] [-b 0..127] [-t textfile]\n", argv[0]);
			return 2;
		}
	}

	fd = open(dev, O_RDWR);
	if (fd < 0) {
		perror(dev);
		return 1;
	}
	for (int c = 0; c < 3; c++)
		if (wr1(chip[c], CMD_MODE, MODE_8X8_BOTH) || wr1(chip[c], CMD_OPTIONS, OPTIONS) ||
		    wr1(chip[c], CMD_BRIGHTNESS, brightness)) {
			fprintf(stderr, "dotalive: no IS31FL3730 at 0x%02x on %s\n", chip[c], dev);
			return 1;
		}

	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);

	for (unsigned frame = 0; !stop; frame++) {
		double t = frame * 0.15;
		int dots = (frame / 20) % 2;

		/* text mode: one character step every 7 frames (350 ms), re-read after each pass */
		if (frame % 7 == 0 && (text_len == 0 || ++text_pos >= text_len + 6)) {
			text_len = load_text(text_path, text, sizeof text);
			text_pos = 0;
		}
		memset(fb, 0, sizeof(fb));
		if (text_len > 0) {
			for (int digit = 0; digit < 6; digit++) {
				size_t i = text_pos + digit;
				put_char(fb, digit, i < text_len ? text[i] : ' ');
			}
			dots = 0;
		} else {
			for (int x = 0; x < W; x++) {
				int y = (int)lround(3.0 + 3.0 * sin(x * 2.0 * M_PI / 15.0 - t));

				fb[y][x] = 1;
			}
		}
		if (show(fb, dots) < 0) {
			perror("dotalive: i2c write");
			return 1;
		}
		nanosleep(&(struct timespec){ .tv_nsec = 50 * 1000 * 1000 }, NULL);
	}

	memset(fb, 0, sizeof(fb));
	show(fb, 0);
	return 0;
}
