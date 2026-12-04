#ifndef EXOS_BSP_XIAO_NRF52840_BOARD_H
#define EXOS_BSP_XIAO_NRF52840_BOARD_H

// Seeed Studio XIAO nRF52840 (also the Sense and Plus variants, which share
// the MCU, the LEDs and the pads used here).
//
// The LED/output API has the same shape as the host virtual board, so an
// application written against <board.h> builds for both.

#include <stdbool.h>
#include <support/nrf52/gpio.h>

// pads, as labelled on the board
#define XIAO_D0 P0(2)
#define XIAO_D1 P0(3)
#define XIAO_D2 P0(28)
#define XIAO_D3 P0(29)
#define XIAO_D4 P0(4)		// SDA
#define XIAO_D5 P0(5)		// SCL
#define XIAO_D6 P1(11)		// TX
#define XIAO_D7 P1(12)		// RX
#define XIAO_D8 P1(13)		// SCK
#define XIAO_D9 P1(14)		// MISO
#define XIAO_D10 P1(15)		// MOSI

// on-board RGB led (active low)
#define XIAO_LED_RED P0(26)
#define XIAO_LED_GREEN P0(30)
#define XIAO_LED_BLUE P0(6)

// console uart (uart0)
#define XIAO_UART_TX XIAO_D6
#define XIAO_UART_RX XIAO_D7

typedef enum
{
	LED_STATUS = 0,		// green
	LED_SDCARD,
	LED_GPS,
	LED_CAN,
	LED_AUX,			// red
	LED_USB,			// blue
	LED_COUNT
} board_led_t;

#define LED_GREEN LED_STATUS
#define LED_RED LED_AUX
#define LED_BLUE LED_USB

typedef enum
{
	BOARD_OUTF_DCDC_EN = 1 << 0,
	BOARD_OUTF_UFPWR_EN = 1 << 1,
} board_output_t;

// prototypes
void board_led_set(board_led_t led, bool state);
void board_output(board_output_t mask, board_output_t value);

// resets into the UF2 bootloader (the XIAO-xxx usb drive), as a double tap of
// the reset button does
void board_enter_bootloader() __attribute__((noreturn));

#endif // EXOS_BSP_XIAO_NRF52840_BOARD_H
