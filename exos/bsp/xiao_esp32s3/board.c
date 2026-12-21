// Board support for the Seeed Studio XIAO ESP32-S3
//
// Console: opened by the POSIX stdio layer through STDOUT_STREAM (see
// board.cmake): /dev/uart0, which on this chip is the serial port of its own
// usb device (the usb connector; see support/esp32s3/usb_serial_jtag.c).

#include "board.h"
#include <kernel/machine/hal.h>
#include <kernel/panic.h>
#include <support/gpio_hal.h>
#include <stdio.h>
#include <stdarg.h>

static const unsigned _led_pins[LED_COUNT] = {
	[LED_STATUS] = XIAO_LED,
	[LED_SDCARD] = ESP_PIN_NONE,
	[LED_GPS] = ESP_PIN_NONE,
	[LED_CAN] = ESP_PIN_NONE,
	[LED_AUX] = ESP_PIN_NONE,
	[LED_USB] = ESP_PIN_NONE };

void __board_init()
{
	for (unsigned led = 0; led < LED_COUNT; led++)
	{
		unsigned pin = _led_pins[led];
		if (pin != ESP_PIN_NONE)
		{
			hal_gpio_pin_set(pin, true);	// off (active low)
			hal_gpio_pin_config(pin, GPIOF_OUTPUT);
		}
	}
}

void __board_add_memory()
{
	// all of the RAM of the linker script is already in the heap
}

void board_led_set(board_led_t led, bool state)
{
	if ((unsigned)led < LED_COUNT)
	{
		unsigned pin = _led_pins[led];
		if (pin != ESP_PIN_NONE)
			hal_gpio_pin_set(pin, !state);
	}
}

__weak void board_output(board_output_t mask, board_output_t value)
{
	// no discrete outputs on this board
}

// Diagnostic output goes to the console too. vprintf does nothing until stdout
// is open (early boot).
__weak int debug_printf(const char *format, ...)
{
	va_list args;
	va_start(args, format);
	int r = vprintf(format, args);
	va_end(args);
	return r;
}
