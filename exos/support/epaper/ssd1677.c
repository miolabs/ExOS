// Solomon Systech SSD1677 e-paper controller
//
// NOTE: the setup is the one of Good Display's GDEQ0426T82 (4.26", 800 x 480),
// the panel this was written for; other panels of the controller may want
// other values (booster, border).

#include "ssd1677.h"
#include <support/ssp_hal.h>
#include <support/gpio_hal.h>
#include <kernel/thread.h>

#define CMD_DRIVER_OUTPUT_CONTROL 0x01
#define CMD_BOOSTER_SOFT_START 0x0C
#define CMD_DEEP_SLEEP 0x10
#define CMD_DATA_ENTRY_MODE 0x11
#define CMD_SW_RESET 0x12
#define CMD_TEMPERATURE_SENSOR 0x18
#define CMD_MASTER_ACTIVATION 0x20
#define CMD_DISPLAY_UPDATE_CONTROL_1 0x21
#define CMD_DISPLAY_UPDATE_CONTROL_2 0x22
#define CMD_WRITE_RAM_BW 0x24
#define CMD_WRITE_RAM_RED 0x26		// "previous image" on a monochrome panel
#define CMD_BORDER_WAVEFORM 0x3C
#define CMD_SET_RAM_X_RANGE 0x44
#define CMD_SET_RAM_Y_RANGE 0x45
#define CMD_SET_RAM_X 0x4E
#define CMD_SET_RAM_Y 0x4F

#define RESET_TIMEOUT 2000		// ms
#define REFRESH_TIMEOUT 20000	// ms

void ssd1677_create(ssd1677_context_t *epd, const ssd1677_config_t *config)
{
	epd->Config = *config;
	epd->Powered = false;

	hal_gpio_pin_set(config->PinSelect, true);
	hal_gpio_pin_config(config->PinSelect, GPIOF_OUTPUT);
	hal_gpio_pin_set(config->PinCommand, true);
	hal_gpio_pin_config(config->PinCommand, GPIOF_OUTPUT);
	if (config->PinReset != SSD1677_PIN_NONE)
	{
		hal_gpio_pin_set(config->PinReset, true);
		hal_gpio_pin_config(config->PinReset, GPIOF_OUTPUT);
	}
	hal_gpio_pin_config(config->PinBusy, GPIOF_INPUT);
}

bool ssd1677_busy(ssd1677_context_t *epd)
{
	return hal_gpio_pin(epd->Config.PinBusy);
}

static bool _wait(ssd1677_context_t *epd, unsigned timeout)
{
	for (unsigned time = 0; time < timeout; time += 10)
	{
		if (!ssd1677_busy(epd))
			return true;
		exos_thread_sleep(10);
	}
	return !ssd1677_busy(epd);
}

static void _command(ssd1677_context_t *epd, unsigned char command, const unsigned char *data, unsigned length)
{
	const ssd1677_config_t *config = &epd->Config;
	hal_gpio_pin_set(config->PinSelect, false);
	hal_gpio_pin_set(config->PinCommand, false);
	hal_ssp_transmit(config->Module, &command, nullptr, 1);
	hal_gpio_pin_set(config->PinCommand, true);
	if (length != 0)
		hal_ssp_transmit(config->Module, (unsigned char *)data, nullptr, length);
	hal_gpio_pin_set(config->PinSelect, true);
}

#define _COMMAND(epd, command, ...) do { \
	static const unsigned char _data[] = { __VA_ARGS__ }; \
	_command(epd, command, _data, sizeof(_data)); } while(0)

// the whole panel, written from the top left, row by row
static void _set_ram_area(ssd1677_context_t *epd)
{
	unsigned xe = epd->Config.Width - 1;
	unsigned ye = epd->Config.Height - 1;

	// NOTE: x up, y down: the gates of the panel are numbered from the bottom
	_COMMAND(epd, CMD_DATA_ENTRY_MODE, 0x01);
	unsigned char x_range[] = { 0, 0, xe & 0xFF, xe >> 8 };
	_command(epd, CMD_SET_RAM_X_RANGE, x_range, sizeof(x_range));
	unsigned char y_range[] = { ye & 0xFF, ye >> 8, 0, 0 };
	_command(epd, CMD_SET_RAM_Y_RANGE, y_range, sizeof(y_range));
	unsigned char x[] = { 0, 0 };
	_command(epd, CMD_SET_RAM_X, x, sizeof(x));
	unsigned char y[] = { ye & 0xFF, ye >> 8 };
	_command(epd, CMD_SET_RAM_Y, y, sizeof(y));
}

bool ssd1677_initialize(ssd1677_context_t *epd)
{
	const ssd1677_config_t *config = &epd->Config;
	if (config->PinReset != SSD1677_PIN_NONE)
	{
		// NOTE: also wakes it up from deep sleep
		hal_gpio_pin_set(config->PinReset, false);
		exos_thread_sleep(10);
		hal_gpio_pin_set(config->PinReset, true);
		exos_thread_sleep(10);
	}
	if (!_wait(epd, RESET_TIMEOUT))
		return false;

	_COMMAND(epd, CMD_SW_RESET);
	exos_thread_sleep(10);
	if (!_wait(epd, RESET_TIMEOUT))
		return false;

	_COMMAND(epd, CMD_TEMPERATURE_SENSOR, 0x80);	// the internal one
	_COMMAND(epd, CMD_BOOSTER_SOFT_START, 0xAE, 0xC7, 0xC3, 0xC0, 0x80);
	unsigned gates = config->Height - 1;
	unsigned char output[] = { gates & 0xFF, gates >> 8, 0x02 };
	_command(epd, CMD_DRIVER_OUTPUT_CONTROL, output, sizeof(output));
	_COMMAND(epd, CMD_BORDER_WAVEFORM, 0x01);
	_set_ram_area(epd);
	epd->Powered = false;
	return true;
}

static void _write_image(ssd1677_context_t *epd, unsigned char command, const unsigned char *image)
{
	unsigned size = ((epd->Config.Width + 7) / 8) * epd->Config.Height;
	_set_ram_area(epd);
	_command(epd, command, image, size);
}

bool ssd1677_show(ssd1677_context_t *epd, const unsigned char *image)
{
	// NOTE: both memories: the second one is what a later partial refresh
	// would compare against
	_write_image(epd, CMD_WRITE_RAM_RED, image);
	_write_image(epd, CMD_WRITE_RAM_BW, image);

	// full refresh: clock and analog on, temperature, waveform, show, all off
	_COMMAND(epd, CMD_DISPLAY_UPDATE_CONTROL_1, 0x40, 0x00);
	_COMMAND(epd, CMD_DISPLAY_UPDATE_CONTROL_2, 0xF7);
	_COMMAND(epd, CMD_MASTER_ACTIVATION);
	exos_thread_sleep(10);
	return _wait(epd, REFRESH_TIMEOUT);
}

void ssd1677_sleep(ssd1677_context_t *epd)
{
	_COMMAND(epd, CMD_DISPLAY_UPDATE_CONTROL_2, 0x83);	// supplies off
	_COMMAND(epd, CMD_MASTER_ACTIVATION);
	exos_thread_sleep(10);
	_wait(epd, RESET_TIMEOUT);
	_COMMAND(epd, CMD_DEEP_SLEEP, 0x01);
	epd->Powered = false;
}
