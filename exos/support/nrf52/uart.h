#ifndef NRF52_UART_H
#define NRF52_UART_H

#include "gpio.h"

#define NRF52_UART_MODULE_COUNT 1

// nRF52 routes any peripheral signal to any pin, so the board selects the pins
// (from __board_init) before the uart is opened. Use NRF_PIN_NONE for a signal
// that is not connected.
void uart_nrf52_set_pins(unsigned module, unsigned txd, unsigned rxd);

#endif // NRF52_UART_H
