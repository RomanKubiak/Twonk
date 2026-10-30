/*
 * oledstatus: status screen on the Waveshare 1.3inch OLED HAT (SH1106, 128x64, 4-wire SPI on
 * spi0 CE0, DC = GPIO24, RST = GPIO25 active low).
 *
 * Starts with all pixels on for 2 s (to spot dead areas). Then, while the text file (default
 * /run/dotalive.txt) has content, shows it as 8 lines of 21 characters, paging every 4 s;
 * otherwise an "alive" screen: frame, hostname, uptime and a moving bar.
 * SIGTERM / SIGINT clears the display and exits.
 *
 *   oledstatus [-s /dev/spidev0.0] [-g /dev/gpiochip0] [-t textfile] [-r]   (-r: rotate 180)
 */
#include "font5x7.h"

#include <fcntl.h>
#include <linux/gpio.h>
#include <linux/spi/spidev.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define WIDTH 128
#define PAGES 8
#define COLS 21
#define ROWS 8
#define MAX_LINES 256

enum { GPIO_DC = 24, GPIO_RST = 25 };
enum { LINE_DC = 0, LINE_RST = 1 };

static volatile sig_atomic_t stop;
static int spi_fd = -1;
static int line_fd = -1;
static uint8_t fb[PAGES][WIDTH];
static char lines[MAX_LINES][COLS + 1];

/* GPIO v1 handle API: the toolchain's kernel headers predate the v2 one. Both lines are set
 * together, so their current levels are kept here. */
static uint8_t line_values[2] = { 0, 1 };

static int set_line(int index, int value)
{
	struct gpiohandle_data data;

	line_values[index] = value ? 1 : 0;
	memset(&data, 0, sizeof data);
	data.values[LINE_DC] = line_values[LINE_DC];
	data.values[LINE_RST] = line_values[LINE_RST];
	return ioctl(line_fd, GPIOHANDLE_SET_LINE_VALUES_IOCTL, &data);
}

static int open_gpio(const char *chip)
{
	struct gpiohandle_request request;
	int fd = open(chip, O_RDWR);

	if (fd < 0)
		return -1;
	memset(&request, 0, sizeof request);
	request.lineoffsets[LINE_DC] = GPIO_DC;
	request.lineoffsets[LINE_RST] = GPIO_RST;
	request.default_values[LINE_DC] = line_values[LINE_DC];
	request.default_values[LINE_RST] = line_values[LINE_RST];
	request.lines = 2;
	request.flags = GPIOHANDLE_REQUEST_OUTPUT;
	strcpy(request.consumer_label, "oledstatus");
	if (ioctl(fd, GPIO_GET_LINEHANDLE_IOCTL, &request) < 0) {
		close(fd);
		return -1;
	}
	close(fd);
	line_fd = request.fd;
	return 0;
}

static int open_spi(const char *dev)
{
	uint8_t mode = SPI_MODE_0;
	uint32_t speed = 8000000;

	spi_fd = open(dev, O_RDWR);
	if (spi_fd < 0)
		return -1;
	if (ioctl(spi_fd, SPI_IOC_WR_MODE, &mode) < 0 || ioctl(spi_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0)
		return -1;
	return 0;
}

static int send(int data, const uint8_t *bytes, size_t n)
{
	if (set_line(LINE_DC, data) < 0)
		return -1;
	return write(spi_fd, bytes, n) == (ssize_t)n ? 0 : -1;
}

static int command(uint8_t byte)
{
	return send(0, &byte, 1);
}

static void sleep_ms(long ms)
{
	nanosleep(&(struct timespec){ .tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L }, NULL);
}

static int init_display(int rotate)
{
	/* SH1106 init (Waveshare's sequence), segment/COM direction picks the orientation */
	const uint8_t init[] = {
		0xae,                        /* display off */
		0x02, 0x10,                  /* column address 2: the 128 visible of 132 columns */
		0x40,                        /* start line 0 */
		0x81, 0x80,                  /* contrast */
		rotate ? 0xa0 : 0xa1,        /* segment remap */
		rotate ? 0xc0 : 0xc8,        /* COM scan direction */
		0xa6,                        /* normal, not inverted */
		0xa8, 0x3f,                  /* multiplex 64 */
		0xd3, 0x00,                  /* display offset */
		0xd5, 0x80,                  /* clock */
		0xd9, 0xf1,                  /* pre-charge */
		0xda, 0x12,                  /* COM pins */
		0xdb, 0x40,                  /* VCOM deselect */
		0xa4,                        /* follow RAM */
	};

	set_line(LINE_RST, 1);
	sleep_ms(10);
	set_line(LINE_RST, 0);
	sleep_ms(10);
	set_line(LINE_RST, 1);
	sleep_ms(50);
	for (size_t i = 0; i < sizeof init; i++)
		if (command(init[i]) < 0)
			return -1;
	sleep_ms(100);
	return command(0xaf); /* display on */
}

static int flush(void)
{
	for (int page = 0; page < PAGES; page++) {
		if (command(0xb0 + page) < 0 || command(0x02) < 0 || command(0x10) < 0)
			return -1;
		if (send(1, fb[page], WIDTH) < 0)
			return -1;
	}
	return 0;
}

static void pixel(int x, int y, int on)
{
	if (x < 0 || x >= WIDTH || y < 0 || y >= PAGES * 8)
		return;
	if (on)
		fb[y / 8][x] |= 1 << (y % 8);
	else
		fb[y / 8][x] &= ~(1 << (y % 8));
}

static void put_text(int col, int row, const char *text)
{
	for (; *text && col < COLS; text++, col++) {
		char c = *text;

		if (c < 0x20 || c > 0x7e)
			c = '?';
		for (int x = 0; x < 5; x++)
			fb[row][col * 6 + x + 1] = font5x7[c - 0x20][x];
	}
}

/* the text file wrapped to 21 columns; 0 lines when missing or empty */
static int load_lines(const char *path)
{
	FILE *f = fopen(path, "r");
	char buf[512];
	int n = 0;

	if (!f)
		return 0;
	while (n < MAX_LINES && fgets(buf, sizeof buf, f)) {
		size_t len = strcspn(buf, "\r\n");

		buf[len] = '\0';
		for (size_t start = 0; n < MAX_LINES && (start < len || (len == 0 && start == 0)); start += COLS) {
			size_t count = len - start < COLS ? len - start : COLS;

			memcpy(lines[n], buf + start, count);
			lines[n++][count] = '\0';
			if (len == 0)
				break;
		}
	}
	fclose(f);
	return n;
}

static void alive_screen(unsigned frame)
{
	char text[COLS + 1];
	char host[64] = "groovecan";
	double uptime = 0.0;
	FILE *f = fopen("/proc/uptime", "r");

	if (f) {
		if (fscanf(f, "%lf", &uptime) != 1)
			uptime = 0.0;
		fclose(f);
	}
	gethostname(host, sizeof host);

	memset(fb, 0, sizeof fb);
	for (int x = 0; x < WIDTH; x++) {
		pixel(x, 0, 1);
		pixel(x, 63, 1);
	}
	for (int y = 0; y < 64; y++) {
		pixel(0, y, 1);
		pixel(WIDTH - 1, y, 1);
	}
	snprintf(text, sizeof text, "%s", host);
	put_text(1, 1, text);
	snprintf(text, sizeof text, "up %lus", (unsigned long)uptime);
	put_text(1, 3, text);

	/* bar bouncing across the bottom */
	int span = WIDTH - 2 - 24;
	int pos = (int)(frame * 3 % (2 * span));
	if (pos > span)
		pos = 2 * span - pos;
	for (int x = 1 + pos; x < 1 + pos + 24; x++)
		for (int y = 50; y < 58; y++)
			pixel(x, y, 1);
}

static void on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

int main(int argc, char **argv)
{
	const char *spi_dev = "/dev/spidev0.0";
	const char *gpio_chip = "/dev/gpiochip0";
	const char *text_path = "/run/dotalive.txt";
	int rotate = 0, opt;

	while ((opt = getopt(argc, argv, "s:g:t:r")) != -1) {
		if (opt == 's')
			spi_dev = optarg;
		else if (opt == 'g')
			gpio_chip = optarg;
		else if (opt == 't')
			text_path = optarg;
		else if (opt == 'r')
			rotate = 1;
		else {
			fprintf(stderr, "usage: %s [-s /dev/spidev0.0] [-g /dev/gpiochip0] [-t textfile] [-r]\n", argv[0]);
			return 2;
		}
	}

	if (open_gpio(gpio_chip) < 0) {
		perror(gpio_chip);
		return 1;
	}
	if (open_spi(spi_dev) < 0) {
		perror(spi_dev);
		return 1;
	}
	if (init_display(rotate) < 0) {
		perror("oledstatus: init");
		return 1;
	}

	signal(SIGTERM, on_signal);
	signal(SIGINT, on_signal);

	memset(fb, 0xff, sizeof fb);
	flush();
	sleep_ms(2000);

	int line_count = 0, first_line = 0;
	for (unsigned frame = 0; !stop; frame++) {
		/* 20 frames per second; text pages advance every 4 s */
		if (frame % 80 == 0) {
			line_count = load_lines(text_path);
			first_line = line_count > ROWS ? (first_line + (frame ? ROWS : 0)) % line_count : 0;
		}
		if (line_count > 0) {
			memset(fb, 0, sizeof fb);
			for (int row = 0; row < ROWS && first_line + row < line_count; row++)
				put_text(0, row, lines[first_line + row]);
		} else {
			alive_screen(frame);
		}
		if (flush() < 0) {
			perror("oledstatus: spi");
			return 1;
		}
		sleep_ms(50);
	}

	memset(fb, 0, sizeof fb);
	flush();
	command(0xae);
	return 0;
}
