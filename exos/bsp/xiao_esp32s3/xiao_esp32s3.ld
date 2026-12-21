/* Seeed Studio XIAO ESP32-S3: ESP32-S3 with 512KB of internal RAM
 *
 * The firmware runs from RAM: the ROM loads it from the flash (address 0,
 * where Espressif's second stage bootloader would be). ExOS uses the 416KB of
 * the internal SRAM1, which the chip shows twice, as data and as code:
 *
 *   data address   code address
 *   0x3FC88000     0x40378000    code               <- IRAM (192KB)
 *   0x3FCB8000     0x403A8000    data, heap, stacks <- DRAM (196KB)
 *   0x3FCE9000     0x403D9000    left to the ROM, which is using it while it
 *   0x3FCF0000                   loads the firmware
 *
 * Not used: SRAM0 (32KB, code only) at 0x40370000, SRAM2 (64KB) at
 * 0x3FCF0000, and the external PSRAM of the Plus module.
 */

MEMORY
{
	IRAM (rx) : ORIGIN = 0x40378000, LENGTH = 0x30000
	DRAM (rw) : ORIGIN = 0x3FCB8000, LENGTH = 0x31000
}

INCLUDE sections.ld
