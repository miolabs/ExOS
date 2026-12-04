// uart_hal implementation for nRF52 (UART0, legacy byte-oriented interface)

#include "uart.h"
#include <support/uart_hal.h>
#include <support/gpio_hal.h>
#include <kernel/iobuffer.h>
#include <kernel/panic.h>

#define UART_BASE NRF_UART0_BASE
#define UART_IRQn UARTE0_UART0_IRQn

static uart_control_block_t *_control[NRF52_UART_MODULE_COUNT];
static struct { unsigned txd, rxd; } _pins[NRF52_UART_MODULE_COUNT] = {
	{ NRF_PIN_NONE, NRF_PIN_NONE } };

void uart_nrf52_set_pins(unsigned module, unsigned txd, unsigned rxd)
{
	ASSERT(module < NRF52_UART_MODULE_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	_pins[module].txd = txd;
	_pins[module].rxd = rxd;
}

static unsigned _baudrate(unsigned baudrate, unsigned *actual)
{
	// BAUDRATE = baudrate * 2^32 / 16MHz, rounded to bit 12 as in the Nordic table
	unsigned value = ((baudrate << 10) + (15625 >> 1)) / 15625;
	*actual = (value * 15625) >> 10;
	return value << 12;
}

bool uart_initialize(unsigned module, uart_control_block_t *cb)
{
	ASSERT(cb != nullptr, KERNEL_ERROR_NULL_POINTER);
	if (module >= NRF52_UART_MODULE_COUNT)
		return false;

	if (_control[module] != nullptr)
		kernel_panic(KERNEL_ERROR_KERNEL_PANIC);	// re-initializing without de-initializing first

	if (cb->Baudrate == 0 || cb->Baudrate > 1000000)
		return false;

	unsigned txd = _pins[module].txd;
	unsigned rxd = _pins[module].rxd;

	NRF_UART_ENABLE(UART_BASE) = 0;
	if (txd != NRF_PIN_NONE)
	{
		hal_gpio_pin_set(txd, true);	// idle level
		hal_gpio_pin_config(txd, GPIOF_OUTPUT);
	}
	if (rxd != NRF_PIN_NONE)
		hal_gpio_pin_config(rxd, GPIOF_INPUT | GPIOF_PULLUP);

	NRF_UART_PSELTXD(UART_BASE) = txd;
	NRF_UART_PSELRXD(UART_BASE) = rxd;
	NRF_UART_PSELRTS(UART_BASE) = NRF_PSEL_DISCONNECTED;
	NRF_UART_PSELCTS(UART_BASE) = NRF_PSEL_DISCONNECTED;

	unsigned actual;
	NRF_UART_BAUDRATE(UART_BASE) = _baudrate(cb->Baudrate, &actual);
	cb->Baudrate = actual;

	unsigned config = 0;
	if ((cb->Config & UART_CFG_PARITY_MASK) == UART_CFG_PARITY_EVEN)
		config |= NRF_UART_CONFIG_PARITY_INCLUDED;	// NOTE: odd parity is not supported by UART0
	if (cb->Config & UART_CFGF_STOP_BITS_2)
		config |= NRF_UART_CONFIG_STOP_2;
	NRF_UART_CONFIG(UART_BASE) = config;

	cb->Status = UART_RX_IDLE;
	_control[module] = cb;

	NRF_UART_ENABLE(UART_BASE) = NRF_UART_ENABLE_ENABLED;
	NRF_UART_EVENTS_RXDRDY(UART_BASE) = 0;
	NRF_UART_EVENTS_TXDRDY(UART_BASE) = 0;
	NRF_UART_EVENTS_ERROR(UART_BASE) = 0;
	NRF_UART_INTENSET(UART_BASE) = NRF_UART_INT_RXDRDY | NRF_UART_INT_TXDRDY | NRF_UART_INT_ERROR;
	NRF_UART_TASKS_STARTTX(UART_BASE) = 1;
	if (rxd != NRF_PIN_NONE)
		NRF_UART_TASKS_STARTRX(UART_BASE) = 1;

	NVIC_ClearPendingIRQ(UART_IRQn);
	NVIC_EnableIRQ(UART_IRQn);
	return true;
}

void uart_disable(unsigned module)
{
	if (module < NRF52_UART_MODULE_COUNT)
	{
		NVIC_DisableIRQ(UART_IRQn);
		NRF_UART_INTENCLR(UART_BASE) = 0xFFFFFFFFUL;
		NRF_UART_TASKS_STOPRX(UART_BASE) = 1;
		NRF_UART_TASKS_STOPTX(UART_BASE) = 1;
		NRF_UART_ENABLE(UART_BASE) = 0;
		NRF_UART_PSELTXD(UART_BASE) = NRF_PSEL_DISCONNECTED;
		NRF_UART_PSELRXD(UART_BASE) = NRF_PSEL_DISCONNECTED;
		_control[module] = nullptr;
	}
}

// sends the next queued byte, if any; call with the uart irq masked (or from it)
static void _send_next(uart_control_block_t *cb)
{
	unsigned char c;
	if (0 != exos_io_buffer_read(&cb->Output, &c, 1))
	{
		cb->Status |= UART_TX_BUSY;
		NRF_UART_TXD(UART_BASE) = c;
	}
	else cb->Status &= ~UART_TX_BUSY;
}

void UARTE0_UART0_IRQHandler()
{
	uart_control_block_t *cb = _control[0];
	ASSERT(cb != nullptr, KERNEL_ERROR_KERNEL_PANIC);

	if (NRF_UART_EVENTS_ERROR(UART_BASE))
	{
		NRF_UART_EVENTS_ERROR(UART_BASE) = 0;
		unsigned src = NRF_UART_ERRORSRC(UART_BASE);
		NRF_UART_ERRORSRC(UART_BASE) = src;	// write 1 to clear
		if (src & NRF_UART_ERRORSRC_OVERRUN) cb->Status |= UART_RX_OVERRUN;
		if (src & NRF_UART_ERRORSRC_BREAK) cb->Status |= UART_RX_BREAK;
	}

	while (NRF_UART_EVENTS_RXDRDY(UART_BASE))
	{
		NRF_UART_EVENTS_RXDRDY(UART_BASE) = 0;
		unsigned char c = NRF_UART_RXD(UART_BASE);
		if (0 == exos_io_buffer_write(&cb->Input, &c, 1))
			cb->Status |= UART_RX_OVERRUN;
	}

	if (NRF_UART_EVENTS_TXDRDY(UART_BASE))
	{
		NRF_UART_EVENTS_TXDRDY(UART_BASE) = 0;
		_send_next(cb);
	}

	// events are cleared through the (slower) peripheral bus: read one back so
	// the interrupt line is low before returning
	(void)NRF_UART_EVENTS_TXDRDY(UART_BASE);
}

int uart_read(unsigned module, unsigned char *buffer, unsigned long length)
{
	if (module >= NRF52_UART_MODULE_COUNT || _control[module] == nullptr)
		return -1;

	return exos_io_buffer_read(&_control[module]->Input, buffer, length);
}

int uart_write(unsigned module, const unsigned char *buffer, unsigned long length)
{
	if (module >= NRF52_UART_MODULE_COUNT || _control[module] == nullptr)
		return -1;

	uart_control_block_t *cb = _control[module];
	int done = exos_io_buffer_write(&cb->Output, buffer, length);

	// the transmitter is event driven (TXDRDY after each byte): start it here
	// if it is idle
	NVIC_DisableIRQ(UART_IRQn);
	if (!(cb->Status & UART_TX_BUSY))
		_send_next(cb);
	NVIC_EnableIRQ(UART_IRQn);
	return done;
}

bool uart_control(unsigned module, uart_control_t control, unsigned value)
{
	if (module >= NRF52_UART_MODULE_COUNT || _control[module] == nullptr)
		return false;

	uart_control_block_t *cb = _control[module];
	unsigned actual;
	switch(control)
	{
		case UART_CTRL_CLEAR_STATUS:
			cb->Status &= ~UART_RX_FLAGS;
			return true;
		case UART_CTRL_CLEAR_INPUT:
			exos_io_buffer_clear(&cb->Input);
			return true;
		case UART_CTRL_CHANGE_BAUDRATE:
			if (value == 0 || value > 1000000)
				return false;
			NRF_UART_BAUDRATE(UART_BASE) = _baudrate(value, &actual);
			cb->Baudrate = actual;
			return true;
		default:
			return false;
	}
}
