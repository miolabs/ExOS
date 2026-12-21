// gpio_hal for the ESP32-S3. A pin is its GPIO number.

#include "esp32s3.h"
#include <support/gpio_hal.h>

void hal_gpio_pin_set(unsigned pin, bool state)
{
	if (pin >= ESP32S3_GPIO_COUNT)
		return;
	if (pin < 32)
	{
		if (state) ESP_GPIO_OUT_W1TS = 1UL << pin;
		else ESP_GPIO_OUT_W1TC = 1UL << pin;
	}
	else
	{
		if (state) ESP_GPIO_OUT1_W1TS = 1UL << (pin - 32);
		else ESP_GPIO_OUT1_W1TC = 1UL << (pin - 32);
	}
}

bool hal_gpio_pin(unsigned pin)
{
	if (pin >= ESP32S3_GPIO_COUNT)
		return false;
	return pin < 32 ? (ESP_GPIO_IN >> pin) & 1 : (ESP_GPIO_IN1 >> (pin - 32)) & 1;
}

void hal_gpio_pin_config(unsigned pin, hal_gpio_flags_t flags)
{
	if (pin >= ESP32S3_GPIO_COUNT)
		return;

	// the pad: plain gpio, input always enabled (an output can be read back)
	unsigned mux = ESP_IO_MUX_MCU_SEL(ESP_IO_MUX_FUNC_GPIO) | ESP_IO_MUX_FUN_DRV(2);
	if (!(flags & GPIOF_ANALOG)) mux |= ESP_IO_MUX_FUN_IE;
	if (flags & GPIOF_PULLUP) mux |= ESP_IO_MUX_FUN_PU;
	if (flags & GPIOF_PULLDOWN) mux |= ESP_IO_MUX_FUN_PD;
	ESP_IO_MUX_GPIO(pin) = mux;

	ESP_GPIO_PIN(pin) = (flags & GPIOF_OPEN_DRAIN) ? ESP_GPIO_PIN_PAD_DRIVER : 0;

	bool output = (flags & GPIOF_OUTPUT) && !(flags & GPIOF_ANALOG);
	if (output)
		ESP_GPIO_FUNC_OUT_SEL_CFG(pin) = ESP_GPIO_FUNC_OUT_SEL_GPIO;
	if (pin < 32)
	{
		if (output) ESP_GPIO_ENABLE_W1TS = 1UL << pin;
		else ESP_GPIO_ENABLE_W1TC = 1UL << pin;
	}
	else
	{
		if (output) ESP_GPIO_ENABLE1_W1TS = 1UL << (pin - 32);
		else ESP_GPIO_ENABLE1_W1TC = 1UL << (pin - 32);
	}
}
