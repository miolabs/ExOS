/* Section placement for ExOS on Xtensa, GNU ld, for a firmware that a loader
 * copies whole to RAM (the ROM of an ESP32 does, from the flash).
 *
 * Included by a board linker script, which must define first:
 *   MEMORY { IRAM ...  DRAM ... }     code, data
 * and may define __STACKSIZE__ (system/irq stack) and __STACKSIZE_PROCESS__
 * (stack of the initial thread, the one running main()).
 *
 * NOTE: everything is where it runs (no load addresses): initialized data is
 * not copied at startup, so a restart has to load the firmware again.
 */

__STACKSIZE__ = DEFINED(__STACKSIZE__) ? __STACKSIZE__ : 4096;
__STACKSIZE_PROCESS__ = DEFINED(__STACKSIZE_PROCESS__) ? __STACKSIZE_PROCESS__ : 4096;

ENTRY(__xtensa_start)

SECTIONS
{
	/* at VECBASE, which keeps its 10 low bits at 0 */
	.vectors : ALIGN(0x400)
	{
		KEEP(*(.vectors))
		KEEP(*(.vectors.literal))
		KEEP(*(.vectors.text))
	} >IRAM

	/* NOTE: a function's literals go before its code (l32r only looks back) */
	.text : ALIGN(4)
	{
		*(.init.literal .init .init.*)
		*(.literal .text .literal.* .text.*)
		. = ALIGN(4);
	} >IRAM

	/* EXOS_INITIALIZER nodes: nothing references them, so KEEP */
	.ctors : ALIGN(4)
	{
		__ctors_start__ = .;
		KEEP(*(.ctors .ctors.*))
		__ctors_end__ = .;
	} >DRAM

	.rodata : ALIGN(4)
	{
		*(.rodata .rodata.*)
		. = ALIGN(4);
	} >DRAM

	.data : ALIGN(4)
	{
		__data_start__ = .;
		*(.fast .fast.*)
		*(.data .data.*)
		. = ALIGN(4);
		__data_end__ = .;
	} >DRAM

	/* Thread-local storage image: the kernel builds every thread's TLS block
	 * as [tbss][tdata], so both live in one output section in that order (it
	 * is the TLS segment the linker computes offsets against). The two
	 * leading words make the section PROGBITS from the start; they count as
	 * tbss. No thread uses this copy: it is what their blocks are made from. */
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
	} >DRAM
	__tdata_load_start__ = __tdata_start__;

	/* the block of the initial thread. A thread-local is at the thread
	 * pointer + 8 + its offset in the image */
	.tls_main (NOLOAD) : ALIGN(8)
	{
		__tls_main_start__ = .;
		. += SIZEOF(.tls);
	} >DRAM
	__tls_main_tp__ = __tls_main_start__ - 8;

	.usb (NOLOAD) : ALIGN(0x100)
	{
		*(.usb .usb.*)
	} >DRAM

	.dma (NOLOAD) : ALIGN(0x100)
	{
		*(.dma .dma.*)
	} >DRAM

	.bss (NOLOAD) : ALIGN(4)
	{
		__bss_start__ = .;
		*(.bss .bss.*)
		*(COMMON)
		. = ALIGN(4);
		__bss_end__ = .;
	} >DRAM

	.non_init (NOLOAD) : ALIGN(4)
	{
		*(.non_init .non_init.*)
	} >DRAM

	/* the heap takes whatever is left between the data and the stacks */
	__stack_total__ = __STACKSIZE__ + __STACKSIZE_PROCESS__;
	__ram_end__ = ORIGIN(DRAM) + LENGTH(DRAM);

	.heap (NOLOAD) : ALIGN(16)
	{
		__heap_start__ = .;
	} >DRAM
	__heap_end__ = (__ram_end__ - __stack_total__) & ~15;
	ASSERT(__heap_end__ >= __heap_start__ + 1024, "not enough RAM left for the heap")

	.stack __heap_end__ (NOLOAD) :
	{
		__stack_start__ = .;
		. += __STACKSIZE__;
		__stack_end__ = .;
	} >DRAM

	.stack_process (NOLOAD) : ALIGN(16)
	{
		__stack_process_start__ = .;
		. += __STACKSIZE_PROCESS__;
		__stack_process_end__ = .;
	} >DRAM

	/DISCARD/ :
	{
		*(.comment)
		*(.note .note.*)
		*(.xtensa.info)
		*(.xt.lit .xt.lit.*)
		*(.xt.prop .xt.prop.*)
		*(.eh_frame)
	}
}
