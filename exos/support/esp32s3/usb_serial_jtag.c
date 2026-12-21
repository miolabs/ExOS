// uart_hal for the serial port of the ESP32-S3's own usb device.
//
// The chip has a usb device in hardware (USB Serial/JTAG) that a computer
// sees as a serial port, with no usb stack in the firmware: it is the same
// port that flashes the chip. Here it is uart module 0 (/dev/uart0), which a
// board makes its console. The baudrate means nothing.

#include "esp32s3.h"
#include <kernel/machine/xtensa/xtensa.h>
#include <support/uart_hal.h>
#include <kernel/panic.h>

// bytes of a usb packet
#define FIFO_SIZE 64

static uart_control_block_t *_control;

// moves queued bytes to the fifo of the endpoint; call with interrupts masked
// (or from the handler)
static void _send(uart_control_block_t *cb)
{
	unsigned count = 0;
	unsigned char c;
	while (count < FIFO_SIZE
		&& (ESP_USB_SERIAL_JTAG_EP1_CONF & ESP_USB_SERIAL_JTAG_IN_EP_DATA_FREE)
		&& 0 != exos_io_buffer_read(&cb->Output, &c, 1))
	{
		ESP_USB_SERIAL_JTAG_EP1 = c;
		count++;
	}
	if (count != 0)
	{
		// hands the packet over to the host
		ESP_USB_SERIAL_JTAG_EP1_CONF = ESP_USB_SERIAL_JTAG_WR_DONE;
		cb->Status |= UART_TX_BUSY;
	}
	else if (ESP_USB_SERIAL_JTAG_EP1_CONF & ESP_USB_SERIAL_JTAG_IN_EP_DATA_FREE)
		cb->Status &= ~UART_TX_BUSY;
}

static void _irq()
{
	uart_control_block_t *cb = _control;
	unsigned status = ESP_USB_SERIAL_JTAG_INT_ST;
	ESP_USB_SERIAL_JTAG_INT_CLR = status;
	if (cb == nullptr)
		return;

	if (status & ESP_USB_SERIAL_JTAG_INT_SERIAL_OUT_RECV_PKT)
	{
		while (ESP_USB_SERIAL_JTAG_EP1_CONF & ESP_USB_SERIAL_JTAG_OUT_EP_DATA_AVAIL)
		{
			unsigned char c = ESP_USB_SERIAL_JTAG_EP1;
			if (0 == exos_io_buffer_write(&cb->Input, &c, 1))
				cb->Status |= UART_RX_OVERRUN;
		}
	}
	if (status & ESP_USB_SERIAL_JTAG_INT_SERIAL_IN_EMPTY)
		_send(cb);
}

bool uart_initialize(unsigned module, uart_control_block_t *cb)
{
	if (module != 0 || cb == nullptr)
		return false;

	_control = cb;
	cb->Status = UART_RX_IDLE;
	ESP_USB_SERIAL_JTAG_INT_ENA = 0;
	ESP_USB_SERIAL_JTAG_INT_CLR = 0xFFFFFFFF;
	esp32s3_irq_enable(ESP32S3_IRQ_USB_SERIAL_JTAG, _irq);
	ESP_USB_SERIAL_JTAG_INT_ENA = ESP_USB_SERIAL_JTAG_INT_SERIAL_OUT_RECV_PKT
		| ESP_USB_SERIAL_JTAG_INT_SERIAL_IN_EMPTY;
	return true;
}

void uart_disable(unsigned module)
{
	if (module == 0)
	{
		ESP_USB_SERIAL_JTAG_INT_ENA = 0;
		esp32s3_irq_disable(ESP32S3_IRQ_USB_SERIAL_JTAG);
		_control = nullptr;
	}
}

int uart_read(unsigned module, unsigned char *buffer, unsigned long length)
{
	if (module != 0 || _control == nullptr)
		return -1;
	return exos_io_buffer_read(&_control->Input, buffer, length);
}

int uart_write(unsigned module, const unsigned char *buffer, unsigned long length)
{
	if (module != 0 || _control == nullptr)
		return -1;
	uart_control_block_t *cb = _control;

	unsigned done = exos_io_buffer_write(&cb->Output, buffer, length);
	unsigned ps = xtensa_irq_mask();
	_send(cb);
	bool stuck = !(ESP_USB_SERIAL_JTAG_EP1_CONF & ESP_USB_SERIAL_JTAG_IN_EP_DATA_FREE);
	xtensa_irq_restore(ps);

	// NOTE: with no program reading the port on the host nothing leaves the
	// fifo. What does not fit is dropped then, not to stop whoever prints
	if (done < length && stuck)
		done = length;
	return done;
}

bool uart_control(unsigned module, uart_control_t control, unsigned value)
{
	if (module != 0 || _control == nullptr)
		return false;
	switch(control)
	{
		case UART_CTRL_CLEAR_STATUS:
			_control->Status &= ~UART_RX_FLAGS;
			return true;
		case UART_CTRL_CLEAR_INPUT:
			exos_io_buffer_clear(&_control->Input);
			return true;
		case UART_CTRL_CHANGE_BAUDRATE:
			return true;	// it has none
		default:
			return false;
	}
}
