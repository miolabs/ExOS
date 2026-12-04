/* Section placement for ExOS on ARMv7-M, GNU ld.
 *
 * Included by a board linker script, which must define first:
 *   MEMORY { FLASH ...  RAM ... }
 * and may define __STACKSIZE__ (system/irq stack) and __STACKSIZE_PROCESS__
 * (stack of the initial thread, the one running main()).
 *
 * This is the GNU ld counterpart of the SEGGER flash_placement.xml files and
 * provides the same boundary symbols to the kernel and startup code.
 */

__STACKSIZE__ = DEFINED(__STACKSIZE__) ? __STACKSIZE__ : 1024;
__STACKSIZE_PROCESS__ = DEFINED(__STACKSIZE_PROCESS__) ? __STACKSIZE_PROCESS__ : 4096;

ENTRY(Reset_Handler)

SECTIONS
{
	.vectors : ALIGN(0x100)
	{
		KEEP(*(.vectors .vectors.*))
	} >FLASH

	.text : ALIGN(4)
	{
		*(.init .init.*)
		*(.text .text.*)
		*(.glue_7 .glue_7t)
	} >FLASH

	/* EXOS_INITIALIZER nodes: nothing references them, so KEEP */
	.ctors : ALIGN(4)
	{
		__ctors_start__ = .;
		KEEP(*(.ctors .ctors.*))
		__ctors_end__ = .;
	} >FLASH

	.rodata : ALIGN(4)
	{
		*(.rodata .rodata.*)
	} >FLASH

	.ARM.exidx : ALIGN(4)
	{
		__exidx_start = .;
		*(.ARM.exidx .ARM.exidx.*)
		__exidx_end = .;
	} >FLASH

	.usb (NOLOAD) : ALIGN(0x100)
	{
		*(.usb .usb.*)
	} >RAM

	.dma (NOLOAD) : ALIGN(0x100)
	{
		*(.dma .dma.*)
	} >RAM

	.data : ALIGN(4)
	{
		__data_start__ = .;
		*(.fast .fast.*)
		*(.data .data.*)
		. = ALIGN(4);
		__data_end__ = .;
	} >RAM AT>FLASH
	__data_load_start__ = LOADADDR(.data);

	/* Thread-local storage image. The kernel builds every thread's TLS block
	 * as [tbss][tdata], so both live in one output section in that order (it
	 * is the TLS segment the linker computes offsets against).
	 *  - the two leading words make the section PROGBITS from the start, so
	 *    that it takes up address space (a pure .tbss output does not) and ld
	 *    does not warn about its type changing; they count as tbss.
	 *  - the initial thread's copy sits TLS_TCB_SIZE (8) bytes above the
	 *    linked image (see startup); the two trailing words reserve that room.
	 * Thread-locals aligned to more than 8 bytes are not supported. */
	.tls : ALIGN(8)
	{
		__tbss_start__ = .;
		LONG(0)
		LONG(0)
		*(.tbss .tbss.*)
		. = ALIGN(4);
		__tbss_end__ = .;
		__tdata_start__ = .;
		*(.tdata .tdata.*)
		. = ALIGN(4);
		__tdata_end__ = .;
		LONG(0)
		LONG(0)
	} >RAM AT>FLASH
	__tdata_load_start__ = LOADADDR(.tls) + (__tdata_start__ - __tbss_start__);

	.bss (NOLOAD) : ALIGN(4)
	{
		__bss_start__ = .;
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(4);
		__bss_end__ = .;
	} >RAM

	.non_init (NOLOAD) : ALIGN(4)
	{
		*(.non_init .non_init.*)
	} >RAM

	/* the heap takes whatever is left between the data and the stacks */
	__stack_total__ = __STACKSIZE__ + __STACKSIZE_PROCESS__;
	__ram_end__ = ORIGIN(RAM) + LENGTH(RAM);

	.heap (NOLOAD) : ALIGN(16)
	{
		__heap_start__ = .;
	} >RAM
	__heap_end__ = (__ram_end__ - __stack_total__) & ~15;
	ASSERT(__heap_end__ >= __heap_start__ + 1024, "not enough RAM left for the heap")

	.stack __heap_end__ (NOLOAD) :
	{
		__stack_start__ = .;
		. += __STACKSIZE__;
		__stack_end__ = .;
	} >RAM

	.stack_process (NOLOAD) : ALIGN(8)
	{
		__stack_process_start__ = .;
		. += __STACKSIZE_PROCESS__;
		__stack_process_end__ = .;
	} >RAM

	/DISCARD/ :
	{
		*(.ARM.extab .ARM.extab.*)
		*(.comment)
		*(.note .note.*)
	}
}
