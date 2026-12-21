#ifndef SUPPORT_EPAPER_SSD1677_H
#define SUPPORT_EPAPER_SSD1677_H

// Solomon Systech SSD1677 e-paper controller (monochrome panels up to 960 x
// 680, like the 4.26" 800 x 480 GDEQ0426T82), on spi.
//
// The spi module (ssp_hal, mode 0, already initialized) and the pins (gpio_hal
// numbers) are given at creation. The driver drives the select line itself.
//
// An image is one bit for each pixel, rows of (width + 7) / 8 bytes, the first
// byte of the first row at the top left, the high bit of a byte to the left;
// 1 is white.

#include <stdbool.h>

#define SSD1677_PIN_NONE 0xFFFFFFFFU

typedef struct
{
	int Module;				// of ssp_hal
	unsigned PinSelect;		// CS, active low
	unsigned PinCommand;	// DC, low for a command
	unsigned PinReset;		// RST, active low (SSD1677_PIN_NONE: not wired)
	unsigned PinBusy;		// BUSY, high while the controller works
	unsigned short Width, Height;
} ssd1677_config_t;

typedef struct
{
	ssd1677_config_t Config;
	bool Powered;
} ssd1677_context_t;

void ssd1677_create(ssd1677_context_t *epd, const ssd1677_config_t *config);
// resets and sets up the controller; false if it does not answer (BUSY)
bool ssd1677_initialize(ssd1677_context_t *epd);
// sends an image (Width x Height) and shows it with a full refresh, which
// takes a few seconds; false if the controller does not finish
bool ssd1677_show(ssd1677_context_t *epd, const unsigned char *image);
// turns the panel's supplies off and puts the controller in deep sleep; the
// image stays. ssd1677_initialize() wakes it up
void ssd1677_sleep(ssd1677_context_t *epd);

// state of the BUSY line, for diagnostics
bool ssd1677_busy(ssd1677_context_t *epd);

#endif // SUPPORT_EPAPER_SSD1677_H
