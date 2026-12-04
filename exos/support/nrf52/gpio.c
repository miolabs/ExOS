#include "gpio.h"
#include <support/gpio_hal.h>
#include <kernel/panic.h>

static inline unsigned long _port(unsigned pin)
{
	ASSERT(pin < P1(16), KERNEL_ERROR_KERNEL_PANIC);
	return (pin & 32) ? NRF_P1_BASE : NRF_P0_BASE;
}

void gpio_pin_config(unsigned pin, unsigned cnf)
{
	NRF_GPIO_PIN_CNF(_port(pin), pin & 31) = cnf;
}

void hal_gpio_pin_set(unsigned pin, bool state)
{
	unsigned long base = _port(pin);
	unsigned mask = 1UL << (pin & 31);
	if (state)
		NRF_GPIO_OUTSET(base) = mask;
	else
		NRF_GPIO_OUTCLR(base) = mask;
}

bool hal_gpio_pin(unsigned pin)
{
	return (NRF_GPIO_IN(_port(pin)) >> (pin & 31)) & 1;
}

void hal_gpio_pin_config(unsigned pin, hal_gpio_flags_t flags)
{
	unsigned cnf = 0;
	if (flags & GPIOF_ANALOG)
	{
		cnf = NRF_GPIO_PIN_CNF_INPUT_DISCONNECT;
	}
	else
	{
		// NOTE: the input buffer stays connected so an output can be read back
		if (flags & GPIOF_OUTPUT) cnf |= NRF_GPIO_PIN_CNF_DIR_OUTPUT;
		if (flags & GPIOF_PULLUP) cnf |= NRF_GPIO_PIN_CNF_PULL_UP;
		else if (flags & GPIOF_PULLDOWN) cnf |= NRF_GPIO_PIN_CNF_PULL_DOWN;
		if (flags & GPIOF_OPEN_DRAIN) cnf |= NRF_GPIO_PIN_CNF_DRIVE_S0D1;
	}
	gpio_pin_config(pin, cnf);
}
