/* Seeed Studio XIAO nRF52840: nRF52840 (1MB flash, 256KB RAM)
 *
 * The board ships with the Adafruit nRF52 UF2 bootloader and Nordic's S140
 * v7.x SoftDevice, so the application does not start at 0:
 *
 *   0x00000000  MBR
 *   0x00001000  SoftDevice S140 v7 (present, not enabled by ExOS)
 *   0x00027000  application            <- FLASH
 *   0x000ED000  bootloader user data
 *   0x000F4000  bootloader
 *
 * RAM: the MBR / SoftDevice interrupt forwarding keeps two words at
 * 0x20000000; ExOS installs its own vector table at reset and does not
 * depend on them, but they are left alone.
 *
 * To run without the bootloader (flashed at 0 with a debug probe, which
 * erases the bootloader) link with -Wl,--defsym=__FLASH_START__=0
 */

__FLASH_START__ = DEFINED(__FLASH_START__) ? __FLASH_START__ : 0x27000;
/* a firmware that enables the SoftDevice leaves it the start of the RAM */
__RAM_START__ = DEFINED(__RAM_START__) ? __RAM_START__ : 0x20000008;
__FLASH_END__ = DEFINED(__FLASH_END__) ? __FLASH_END__ : (__FLASH_START__ == 0 ? 0x100000 : 0xED000);

MEMORY
{
	FLASH (rx) : ORIGIN = __FLASH_START__, LENGTH = __FLASH_END__ - __FLASH_START__
	RAM (rwx) : ORIGIN = __RAM_START__, LENGTH = 0x20040000 - __RAM_START__
}

INCLUDE sections.ld
