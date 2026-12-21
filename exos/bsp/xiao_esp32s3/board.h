#ifndef EXOS_BSP_XIAO_ESP32S3_BOARD_H
#define EXOS_BSP_XIAO_ESP32S3_BOARD_H

// Seeed Studio XIAO ESP32-S3 (and the Plus module, as soldered on the XIAO
// ePaper Display Board EE04).
//
// The LED/output API has the same shape as the host virtual board, so an
// application written against <board.h> builds for both.

#include <stdbool.h>
#include <support/esp32s3/esp32s3.h>

// pads, as labelled on the module (GPIO numbers)
#define XIAO_D0 1
#define XIAO_D1 2
#define XIAO_D2 3
#define XIAO_D3 4
#define XIAO_D4 5		// SDA
#define XIAO_D5 6		// SCL
#define XIAO_D6 43		// TX
#define XIAO_D7 44		// RX
#define XIAO_D8 7		// SCK
#define XIAO_D9 8		// MISO
#define XIAO_D10 9		// MOSI

// on-board user led (active low)
#define XIAO_LED 21

// XIAO ePaper Display Board EE04: the panel connector (spi, write only), the
// buttons (to ground) and the battery measurement
#define EE04_EPD_SCK 7		// D8
#define EE04_EPD_MOSI 9		// D10
#define EE04_EPD_CS 44		// D7
#define EE04_EPD_DC 10
#define EE04_EPD_RESET 38
#define EE04_EPD_BUSY 4		// D3
#define EE04_KEY0 2			// D1
#define EE04_KEY1 3			// D2
#define EE04_KEY2 5			// D4
#define EE04_BATTERY_ADC 1	// D0
#define EE04_BATTERY_ADC_ENABLE 6	// D5

typedef enum
{
	LED_STATUS = 0,		// the user led
	LED_SDCARD,
	LED_GPS,
	LED_CAN,
	LED_AUX,
	LED_USB,
	LED_COUNT
} board_led_t;

typedef enum
{
	BOARD_OUTF_DCDC_EN = 1 << 0,
	BOARD_OUTF_UFPWR_EN = 1 << 1,
} board_output_t;

// prototypes
void board_led_set(board_led_t led, bool state);
void board_output(board_output_t mask, board_output_t value);

#endif // EXOS_BSP_XIAO_ESP32S3_BOARD_H
