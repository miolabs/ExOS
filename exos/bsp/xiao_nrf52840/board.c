// Board support for the Seeed Studio XIAO nRF52840
//
// Console: opened by the POSIX stdio layer through STDOUT_STREAM (see
// board.cmake). By default it is a serial port on the usb connector
// (/dev/usbcdc0, started by usb_console.c); the alternative is uart0 on the
// D6 (TX) / D7 (RX) pads.

#include "board.h"
#include <kernel/machine/hal.h>
#include <kernel/panic.h>
#include <support/gpio_hal.h>
#include <support/nrf52/uart.h>
#include <stdio.h>
#include <stdarg.h>
#ifdef EXOS_NRF52_SOFTDEVICE
#include <support/nrf52/softdevice/nrf.h>
#include <nrf_soc.h>
#endif

// value the Adafruit nRF52 (UF2) bootloader looks for in GPREGRET
#define DFU_MAGIC_UF2_RESET 0x57

static const unsigned _led_pins[LED_COUNT] = {
	[LED_STATUS] = XIAO_LED_GREEN,
	[LED_SDCARD] = NRF_PIN_NONE,
	[LED_GPS] = NRF_PIN_NONE,
	[LED_CAN] = NRF_PIN_NONE,
	[LED_AUX] = XIAO_LED_RED,
	[LED_USB] = XIAO_LED_BLUE };

void __board_init()
{
	for (unsigned led = 0; led < LED_COUNT; led++)
	{
		unsigned pin = _led_pins[led];
		if (pin != NRF_PIN_NONE)
		{
			hal_gpio_pin_set(pin, true);	// off (active low)
			hal_gpio_pin_config(pin, GPIOF_OUTPUT);
		}
	}

	uart_nrf52_set_pins(0, XIAO_UART_TX, XIAO_UART_RX);
}

void __board_add_memory()
{
	// all of the RAM is already in the heap
}

void board_led_set(board_led_t led, bool state)
{
	if ((unsigned)led < LED_COUNT)
	{
		unsigned pin = _led_pins[led];
		if (pin != NRF_PIN_NONE)
			hal_gpio_pin_set(pin, !state);
	}
}

__weak void board_output(board_output_t mask, board_output_t value)
{
	// no discrete outputs on this board
}

void board_enter_bootloader()
{
#ifdef EXOS_NRF52_SOFTDEVICE
	// the POWER registers belong to the SoftDevice
	sd_power_gpregret_clr(0, 0xFF);
	sd_power_gpregret_set(0, DFU_MAGIC_UF2_RESET);
	__disable_irq();
#else
	__disable_irq();
	NRF_POWER_GPREGRET = DFU_MAGIC_UF2_RESET;
#endif
	NVIC_SystemReset();
	while(1);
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

#ifdef DEBUG
// There is no debug probe on this board, so make a kernel panic visible: red
// led on and stop here (release builds reset instead)
void __kernel_panic()
{
	__disable_irq();
	hal_gpio_pin_set(XIAO_LED_GREEN, true);
	hal_gpio_pin_set(XIAO_LED_BLUE, true);
	hal_gpio_pin_set(XIAO_LED_RED, false);
	hal_gpio_pin_config(XIAO_LED_RED, GPIOF_OUTPUT);
	while(1);
}
#endif
