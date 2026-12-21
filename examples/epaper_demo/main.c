// epaper_demo -- draws on an e-paper panel.
//
// For the Seeed XIAO ePaper Display Board EE04 (ESP32-S3) with a 4.26"
// monochrome panel of 800 x 480 (SSD1677 controller) on its 24 pin connector.
// It draws a page with ExOS's gfx module (text, in its sample font) and some
// shapes, shows it, and puts the panel to sleep: the image stays without
// power. A key on the console draws it again, inverted every other time.
//
// What it does is said on the console, with the state of the panel's BUSY
// line, which is what there is to go by when nothing shows.
//
// Firmware only, for a board with an e-paper panel (EXOS_BOARD_HAS_EPAPER).

#include <support/epaper/ssd1677.h>
#include <support/ssp_hal.h>
#include <modules/gfx/font.h>
#include <modules/gfx/test/arial32.h>
#include <kernel/thread.h>
#include <kernel/timer.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <board.h>

#define WIDTH 800
#define HEIGHT 480
// NOTE: the canvas of gfx is made of 32 bit words, the leftmost pixel in the
// high bit; 1 is white
#define STRIDE (((WIDTH + 31) / 32) * 4)

#define BLACK 0
#define WHITE 1

static CANVAS _canvas = { .Width = WIDTH, .Height = HEIGHT,
	.StrideBytes = STRIDE, .PixelType = PIX_1_MONOCHROME };

static void _fill(int x, int y, int w, int h, int color)
{
	for (int j = y; j < y + h; j++)
	{
		if (j < 0 || j >= HEIGHT) continue;
		unsigned int *line = (unsigned int *)(_canvas.Pixels + j * STRIDE);
		for (int i = x; i < x + w; i++)
		{
			if (i < 0 || i >= WIDTH) continue;
			unsigned int bit = 0x80000000U >> (i & 31);
			if (color) line[i >> 5] |= bit;
			else line[i >> 5] &= ~bit;
		}
	}
}

static void _frame(int x, int y, int w, int h, int t)
{
	_fill(x, y, w, t, BLACK);
	_fill(x, y + h - t, w, t, BLACK);
	_fill(x, y, t, h, BLACK);
	_fill(x + w - t, y, t, h, BLACK);
}

static void _line(int x0, int y0, int x1, int y1)
{
	int dx = x1 > x0 ? x1 - x0 : x0 - x1;
	int dy = y1 > y0 ? y0 - y1 : y1 - y0;
	int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
	int error = dx + dy;
	while (1)
	{
		_fill(x0, y0, 2, 2, BLACK);
		if (x0 == x1 && y0 == y1) break;
		int e2 = 2 * error;
		if (e2 >= dy) { error += dy; x0 += sx; }
		if (e2 <= dx) { error += dx; y0 += sy; }
	}
}

// a tone made of a pattern of pixels: level black out of 4
static void _shade(int x, int y, int w, int h, int level)
{
	for (int j = y; j < y + h; j++)
		for (int i = x; i < x + w; i++)
		{
			int cell = ((i & 1) << 1 | (j & 1)) ^ ((j & 1) << 1);	// 0 3 / 2 1
			_fill(i, j, 1, 1, cell < level ? BLACK : WHITE);
		}
}

static void _text(const char *text, int x, int y)
{
	font_draw(&_canvas, text, &font_Arial_Black32, FONT_PROPORTIONAL | FONT_KERNING, x, y);
}

static void _draw(unsigned count)
{
	_fill(0, 0, WIDTH, HEIGHT, WHITE);
	_frame(0, 0, WIDTH, HEIGHT, 4);
	_frame(10, 10, WIDTH - 20, HEIGHT - 20, 1);

	_text("ExOS", 40, 70);
	_text("on the ESP32-S3", 40, 110);
	_text("e-paper 800 x 480, SSD1677", 40, 150);

	char line[40];
	sprintf(line, "refresh %u", count);
	_text(line, 40, 190);

	// tones
	for (int level = 0; level <= 4; level++)
	{
		_shade(40 + level * 110, 230, 100, 100, level);
		_frame(40 + level * 110, 230, 100, 100, 2);
	}

	// a fan of lines, and a checkerboard
	for (int i = 0; i <= 10; i++)
		_line(600, 440, 600 + i * 16, 230);
	for (int j = 0; j < 4; j++)
		for (int i = 0; i < 16; i++)
			if ((i + j) & 1)
				_fill(40 + i * 30, 350 + j * 22, 30, 22, BLACK);
	_frame(40, 350, 480, 88, 2);

	// which corner is which
	_fill(WIDTH - 60, 20, 40, 40, BLACK);		// top right: solid
	_frame(WIDTH - 60, HEIGHT - 60, 40, 40, 6);	// bottom right: hollow
}

static void _invert()
{
	unsigned int *pixels = (unsigned int *)_canvas.Pixels;
	for (unsigned i = 0; i < STRIDE * HEIGHT / 4; i++)
		pixels[i] = ~pixels[i];
}

// the panel takes bytes, the leftmost pixel in the high bit of the first one:
// that is the canvas with the bytes of every word the other way round
static void _swap_words()
{
	unsigned int *pixels = (unsigned int *)_canvas.Pixels;
	for (unsigned i = 0; i < STRIDE * HEIGHT / 4; i++)
		pixels[i] = __builtin_bswap32(pixels[i]);
}

void hal_ssp_sel_control(int module, int asserted)
{
	// the panel driver drives the select line
}

int main(void)
{
	printf("epaper_demo: starting\n");

	_canvas.Pixels = malloc(STRIDE * HEIGHT);
	// NOTE: main never returns, a board resets when it does
	while (_canvas.Pixels == NULL)
	{
		printf("epaper_demo: no memory for the image (%u bytes)\n", STRIDE * HEIGHT);
		exos_thread_sleep(2000);
	}

	spi_esp32s3_set_pins(0, EE04_EPD_SCK, EE04_EPD_MOSI, ESP_PIN_NONE);
	hal_ssp_initialize(0, 4000000, HAL_SSP_MODE_SPI, 0);

	static const ssd1677_config_t config = { .Module = 0,
		.PinSelect = EE04_EPD_CS, .PinCommand = EE04_EPD_DC,
		.PinReset = EE04_EPD_RESET, .PinBusy = EE04_EPD_BUSY,
		.Width = WIDTH, .Height = HEIGHT };
	static ssd1677_context_t epd;
	ssd1677_create(&epd, &config);
	exos_thread_sleep(20);
	printf("epaper_demo: BUSY is %s before the reset\n", ssd1677_busy(&epd) ? "high" : "low");

	unsigned count = 0;
	while (1)
	{
		board_led_set(LED_STATUS, true);
		if (!ssd1677_initialize(&epd))
		{
			printf("epaper_demo: the panel does not answer (BUSY stays %s); "
				"check the cable, the 24 / 50 pin jumper and the controller\n",
				ssd1677_busy(&epd) ? "high" : "low");
			board_led_set(LED_STATUS, false);
			exos_thread_sleep(3000);
			continue;
		}
		printf("epaper_demo: controller ready, drawing\n");

		_draw(++count);
		if (!(count & 1))
			_invert();

		unsigned start = exos_timer_ticks();	// ms
		_swap_words();
		bool done = ssd1677_show(&epd, _canvas.Pixels);
		_swap_words();
		unsigned ms = exos_timer_elapsed_ticks(start);
		if (done)
			printf("epaper_demo: shown in %u ms\n", ms);
		else
			printf("epaper_demo: the refresh did not finish (%u ms, BUSY still high)\n", ms);
		ssd1677_sleep(&epd);
		board_led_set(LED_STATUS, false);

		printf("epaper_demo: send a key to draw again\n");
		char c;
		while (fread(&c, 1, 1, stdin) != 1)
			exos_thread_sleep(100);
		// drop the rest of what was typed
		exos_thread_sleep(50);
		char rest[32];
		while (fread(rest, 1, sizeof(rest), stdin) != 0);
	}
	return 0;
}
