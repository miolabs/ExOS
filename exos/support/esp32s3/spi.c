// ssp_hal (spi master) for the ESP32-S3. Module 0 is SPI2.
//
// Polled: a transfer is done in blocks of up to 64 bytes, the size of the
// data buffer of the controller. The clock comes from the 40MHz crystal, so
// the fastest bitrate is 40MHz. The select line is not driven here:
// hal_ssp_sel_control() is the board's.

#include "esp32s3.h"
#include <support/ssp_hal.h>
#include <support/gpio_hal.h>
#include <kernel/panic.h>

#define SPI_BASE ESP_SPI2_BASE
#define BLOCK_SIZE 64

static unsigned _sck = ESP_PIN_NONE, _mosi = ESP_PIN_NONE, _miso = ESP_PIN_NONE;

void spi_esp32s3_set_pins(unsigned module, unsigned sck, unsigned mosi, unsigned miso)
{
	if (module == 0)
	{
		_sck = sck;
		_mosi = mosi;
		_miso = miso;
	}
}

static void _output(unsigned pin, unsigned signal)
{
	if (pin != ESP_PIN_NONE)
	{
		hal_gpio_pin_config(pin, GPIOF_OUTPUT);
		ESP_GPIO_FUNC_OUT_SEL_CFG(pin) = signal | ESP_GPIO_FUNC_OUT_OEN_SEL;
	}
}

void hal_ssp_initialize(int module, int bitrate, HAL_SSP_MODE mode, HAL_SSP_FLAGS flags)
{
	ASSERT(module == 0, KERNEL_ERROR_KERNEL_PANIC);
	ASSERT(!(flags & HAL_SSP_LENGTH_16BIT), KERNEL_ERROR_NOT_IMPLEMENTED);

	ESP_SYSTEM_PERIP_CLK_EN0 |= ESP_SYSTEM_PERIP_SPI2;
	ESP_SYSTEM_PERIP_RST_EN0 |= ESP_SYSTEM_PERIP_SPI2;
	ESP_SYSTEM_PERIP_RST_EN0 &= ~ESP_SYSTEM_PERIP_SPI2;

	// NOTE: the crystal; the PLL may not be running (the clocks are the ROM's)
	ESP_SPI_CLK_GATE(SPI_BASE) = ESP_SPI_CLK_GATE_CLK_EN | ESP_SPI_CLK_GATE_MST_CLK_ACTIVE;
	ESP_SPI_SLAVE(SPI_BASE) = 0;	// master
	ESP_SPI_DMA_CONF(SPI_BASE) = 0;
	ESP_SPI_CTRL(SPI_BASE) = 0;		// msb first, one data line each way

	unsigned div = bitrate > 0 ? (ESP32S3_XTAL_HZ + bitrate - 1) / bitrate : 64;
	if (div <= 1)
		ESP_SPI_CLOCK(SPI_BASE) = ESP_SPI_CLOCK_EQU_SYSCLK;
	else
	{
		// divider = (pre + 1) * (n + 1), n at least 1
		unsigned pre = (div + 63) / 64 - 1;
		if (pre > 15) pre = 15;
		unsigned n = (div + pre) / (pre + 1) - 1;
		if (n < 1) n = 1;
		if (n > 63) n = 63;
		ESP_SPI_CLOCK(SPI_BASE) = ESP_SPI_CLOCK_DIV(pre, n);
	}

	// spi modes 0..3: clock polarity and phase
	bool idle_high = (flags & HAL_SSP_CLK_IDLE_HIGH) != 0;
	bool phase_neg = (flags & HAL_SSP_CLK_PHASE_NEG) != 0;
	ESP_SPI_MISC(SPI_BASE) = ESP_SPI_MISC_CS_DIS_ALL
		| (idle_high ? ESP_SPI_MISC_CK_IDLE_EDGE : 0);
	ESP_SPI_USER(SPI_BASE) = ESP_SPI_USER_USR_MOSI | ESP_SPI_USER_DOUTDIN
		| (idle_high != phase_neg ? ESP_SPI_USER_CK_OUT_EDGE : 0);

	_output(_sck, ESP_SIGNAL_FSPICLK);
	_output(_mosi, ESP_SIGNAL_FSPID);
	if (_miso != ESP_PIN_NONE)
	{
		hal_gpio_pin_config(_miso, GPIOF_INPUT);
		ESP_GPIO_FUNC_IN_SEL_CFG(ESP_SIGNAL_FSPIQ) = _miso | ESP_GPIO_FUNC_IN_SEL;
	}

	ESP_SPI_CMD(SPI_BASE) = ESP_SPI_CMD_UPDATE;
	while (ESP_SPI_CMD(SPI_BASE) & ESP_SPI_CMD_UPDATE);
}

void hal_ssp_transmit(int module, unsigned char *outbuf, unsigned char *inbuf, int length)
{
	if (module != 0)
		return;
	while (length > 0)
	{
		unsigned count = length > BLOCK_SIZE ? BLOCK_SIZE : length;

		// NOTE: the first byte out is the low byte of the first word
		for (unsigned i = 0; i < count; i += 4)
		{
			unsigned long word = 0xFFFFFFFF;
			if (outbuf != nullptr)
			{
				word = 0;
				for (unsigned j = 0; j < 4 && i + j < count; j++)
					word |= (unsigned long)outbuf[i + j] << (8 * j);
			}
			ESP_SPI_W(SPI_BASE, i / 4) = word;
		}
		ESP_SPI_MS_DLEN(SPI_BASE) = count * 8 - 1;
		ESP_SPI_CMD(SPI_BASE) = ESP_SPI_CMD_UPDATE;
		while (ESP_SPI_CMD(SPI_BASE) & ESP_SPI_CMD_UPDATE);
		ESP_SPI_CMD(SPI_BASE) = ESP_SPI_CMD_USR;
		while (ESP_SPI_CMD(SPI_BASE) & ESP_SPI_CMD_USR);

		if (inbuf != nullptr)
		{
			for (unsigned i = 0; i < count; i++)
				inbuf[i] = ESP_SPI_W(SPI_BASE, i / 4) >> (8 * (i & 3));
			inbuf += count;
		}
		if (outbuf != nullptr)
			outbuf += count;
		length -= count;
	}
}

__weak void hal_ssp_sel_control(int module, int asserted)
{
	// the board's
}
