// Machine layer for the Espressif ESP32-S3 (Xtensa LX7), one core.
//
// The firmware is an image that the ROM of the chip loads from the flash to
// the internal RAM and starts (the place and format of Espressif's second
// stage bootloader, which is not used): it runs from RAM, with the flash
// left alone. See the linker script of the board for the memory.
//
// Interrupts: every peripheral source is routed to the same level 1 interrupt
// of the processor (ESP32S3_CPU_INT); the handler looks at the status
// registers to find which ones are active. The kernel tick is the processor's
// own timer (CCOMPARE0).

#include <support/esp32s3/esp32s3.h>
#include <kernel/machine/xtensa/xtensa.h>
#include <kernel/machine/hal.h>
#include <kernel/machine/time_hal.h>
#include <kernel/startup.h>
#include <kernel/memory.h>
#include <kernel/panic.h>

// external interrupt of the processor (level 1) that the peripherals share
#define ESP32S3_CPU_INT 0
// NOTE: an internal interrupt of the processor: a source routed to it does
// nothing (Espressif's own code does the same)
#define ESP32S3_CPU_INT_NONE 6

extern int __stack_start__, __stack_end__;
extern int __stack_process_start__, __stack_process_end__;
extern int __bss_start__, __bss_end__;
extern int __tbss_start__, __tbss_end__;
extern int __tdata_start__, __tdata_end__;
extern int __tls_main_start__, __tls_main_tp__;

EXOS_MEM_FLAGS __machine_heap_flags = EXOS_MEMF_DMA;

unsigned SystemCoreClock = ESP32S3_XTAL_HZ;

static esp32s3_irq_handler_t _handlers[ESP32S3_IRQ_COUNT];
static unsigned _tick_period;	// cpu clocks

// --- startup ---------------------------------------------------------------

// The ROM jumps here, in its own stack and with its own interrupt setup.
__asm__(
	".section .init, \"ax\"\n"
	".literal_position\n"
	".global __xtensa_start\n"
	".type __xtensa_start, @function\n"
	".align 4\n"
	"__xtensa_start:\n"
	"	movi a0, 0\n"
	"	wsr a0, intenable\n"
	// no register windows (the code is call0), interrupts masked
	"	movi a2, 0x23\n"				// PS.UM, INTLEVEL 3
	"	wsr a2, ps\n"
	"	rsync\n"
	"	movi a1, __stack_process_end__\n"
	"	movi a2, __xtensa_vectors\n"
	"	wsr a2, vecbase\n"
	// the floating point unit is coprocessor 0; the kernel saves its registers
	"	movi a2, 1\n"
	"	wsr a2, cpenable\n"
	"	rsync\n"
	"	wur a0, fcr\n"
	"	wur a0, fsr\n"
	"	call0 __esp32s3_start\n"
	"1:	j 1b\n"
	".size __xtensa_start, . - __xtensa_start\n"
	".text\n");

static void _disable_watchdogs()
{
	// NOTE: the ROM leaves them running, for a second stage bootloader that
	// does not start
	ESP_RTC_CNTL_WDTWPROTECT = ESP_WDT_WKEY;
	ESP_RTC_CNTL_WDTCONFIG0 = 0;
	ESP_RTC_CNTL_WDTWPROTECT = 0;

	ESP_RTC_CNTL_SWD_WPROTECT = ESP_SWD_WKEY;
	ESP_RTC_CNTL_SWD_CONF |= ESP_RTC_CNTL_SWD_AUTO_FEED_EN;
	ESP_RTC_CNTL_SWD_WPROTECT = 0;

	ESP_TIMG_WDTWPROTECT(ESP_TIMG0_BASE) = ESP_WDT_WKEY;
	ESP_TIMG_WDTCONFIG0(ESP_TIMG0_BASE) = 0;
	ESP_TIMG_WDTWPROTECT(ESP_TIMG0_BASE) = 0;

	ESP_TIMG_WDTWPROTECT(ESP_TIMG1_BASE) = ESP_WDT_WKEY;
	ESP_TIMG_WDTCONFIG0(ESP_TIMG1_BASE) = 0;
	ESP_TIMG_WDTWPROTECT(ESP_TIMG1_BASE) = 0;
}

// runs on the process stack (the one of the initial thread)
__used __noreturn void __esp32s3_start()
{
	_disable_watchdogs();

#ifdef DEBUG
	__mem_set(&__stack_start__, &__stack_end__, 0xcc);
	// NOTE: this is the stack in use; its top is left alone
	__mem_set(&__stack_process_start__, (void *)&__stack_process_end__ - 256, 0xcc);
#endif

	// NOTE: initialized data needs nothing, the ROM has loaded it in place
	__mem_set(&__bss_start__, &__bss_end__, 0);

	// thread-local storage of the initial thread: [tbss][tdata]
	unsigned tbss_size = (void *)&__tbss_end__ - (void *)&__tbss_start__;
	unsigned tdata_size = (void *)&__tdata_end__ - (void *)&__tdata_start__;
	void *tls = &__tls_main_start__;
	__mem_set(tls, tls + tbss_size, 0);
	__mem_copy(tls + tbss_size, tls + tbss_size + tdata_size, &__tdata_start__);
	xtensa_wur(threadptr, (unsigned)&__tls_main_tp__);

	__kernel_start();

	while(1);
}

static unsigned _cpu_clock()
{
	unsigned conf = ESP_SYSTEM_SYSCLK_CONF;
	unsigned div = ESP_SYSTEM_PRE_DIV_CNT(conf) + 1;
	switch(ESP_SYSTEM_SOC_CLK_SEL(conf))
	{
		case ESP_SOC_CLK_SEL_XTAL:
			return ESP32S3_XTAL_HZ / div;
		case ESP_SOC_CLK_SEL_PLL:
			switch(ESP_SYSTEM_CPUPERIOD_SEL(ESP_SYSTEM_CPU_PER_CONF))
			{
				case 0:		return 80000000;
				case 1:		return 160000000;
				default:	return 240000000;
			}
		default:
			return ESP32S3_RC_FAST_HZ / div;
	}
}

void __machine_init()
{
	// NOTE: the clocks stay as the ROM has left them
	SystemCoreClock = _cpu_clock();

	xtensa_wsr(intenable, 0);
	for (unsigned source = 0; source < ESP32S3_IRQ_COUNT; source++)
		ESP_INTERRUPT_CORE0_MAP(source) = ESP32S3_CPU_INT_NONE;
	xtensa_wsr(intclear, 0xFFFFFFFF);
	xtensa_wsr(intenable, (1 << ESP32S3_CPU_INT) | (1 << XTENSA_INT_SOFTWARE));

	__board_init();

	// NOTE: kernel calls are made directly until here (see __kernel_do)
	xtensa_wsr(ps, XTENSA_PS_UM);
}

// --- interrupts --------------------------------------------------------------

void esp32s3_irq_enable(esp32s3_irq_t source, esp32s3_irq_handler_t handler)
{
	ASSERT((unsigned)source < ESP32S3_IRQ_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	unsigned ps = xtensa_irq_mask();
	_handlers[source] = handler;
	ESP_INTERRUPT_CORE0_MAP(source) = ESP32S3_CPU_INT;
	xtensa_irq_restore(ps);
}

void esp32s3_irq_disable(esp32s3_irq_t source)
{
	ASSERT((unsigned)source < ESP32S3_IRQ_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	ESP_INTERRUPT_CORE0_MAP(source) = ESP32S3_CPU_INT_NONE;
}

void hal_time_initialize(int period_us)
{
	// TODO: configure according to requested period (1 ms, as the other ports)
	_tick_period = SystemCoreClock / 1000;
	xtensa_wsr(ccompare0, xtensa_rsr(ccount) + _tick_period);
	xtensa_wsr(intenable, xtensa_rsr(intenable) | (1 << XTENSA_INT_TIMER0));
}

// called by the kernel port with the level 1 interrupts that are pending
void __xtensa_interrupt(unsigned pending)
{
	if (pending & (1 << XTENSA_INT_TIMER0))
	{
		// NOTE: writing the compare register clears the interrupt
		unsigned next = xtensa_rsr(ccompare0) + _tick_period;
		if ((int)(next - xtensa_rsr(ccount)) < (int)(_tick_period / 8))
			next = xtensa_rsr(ccount) + _tick_period;	// too late, start again
		xtensa_wsr(ccompare0, next);
#ifdef EXOS_OLD_TICK_API
		__kernel_tick();
#else
#error "ULP API not implemented"
#endif
	}

	if (pending & (1 << ESP32S3_CPU_INT))
	{
		for (unsigned n = 0; n < (ESP32S3_IRQ_COUNT + 31) / 32; n++)
		{
			unsigned status = ESP_INTERRUPT_CORE0_INTR_STATUS(n);
			while (status != 0)
			{
				unsigned bit = __builtin_ctz(status);
				status &= ~(1UL << bit);
				unsigned source = n * 32 + bit;
				// NOTE: only sources with a handler are routed here
				if (source < ESP32S3_IRQ_COUNT && _handlers[source] != nullptr)
					_handlers[source]();
			}
		}
	}
}

// --- output of last resort ---------------------------------------------------

void esp32s3_debug_puts(const char *text)
{
	unsigned ps = xtensa_irq_mask();
	while (*text != 0)
	{
		// NOTE: the fifo is not emptied when no host reads it
		unsigned wait = 200000;
		while (!(ESP_USB_SERIAL_JTAG_EP1_CONF & ESP_USB_SERIAL_JTAG_IN_EP_DATA_FREE) && --wait != 0);
		if (wait == 0)
			break;
		ESP_USB_SERIAL_JTAG_EP1 = *text++;
	}
	ESP_USB_SERIAL_JTAG_EP1_CONF = ESP_USB_SERIAL_JTAG_WR_DONE;
	xtensa_irq_restore(ps);
}

void esp32s3_debug_hex(const char *name, unsigned long value)
{
	char text[12];
	for (unsigned i = 0; i < 8; i++)
		text[i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15];
	text[8] = 0;
	esp32s3_debug_puts(name);
	esp32s3_debug_puts(text);
}

// a fault (frame) or a vector that ExOS does not use (frame = NULL)
__noreturn void __xtensa_fault(xtensa_frame_t *frame)
{
	xtensa_irq_mask();
	esp32s3_debug_puts("\r\nExOS: ");
	esp32s3_debug_puts(frame != nullptr ? "fault" : "unexpected exception");
	esp32s3_debug_hex(", cause ", xtensa_rsr(exccause));
	esp32s3_debug_hex(" address ", xtensa_rsr(excvaddr));
	if (frame != nullptr)
	{
		esp32s3_debug_hex(" pc ", frame->PC);
		esp32s3_debug_hex(" ps ", frame->PS);
		esp32s3_debug_hex(" a0 ", frame->A[0]);
		esp32s3_debug_hex(" sp ", frame->A[1]);
	}
	else esp32s3_debug_hex(" pc ", xtensa_rsr(epc1));
	esp32s3_debug_puts("\r\n");
	while(1);
}

// --- machine -----------------------------------------------------------------

void __machine_reset()
{
	xtensa_irq_mask();
	ESP_RTC_CNTL_OPTIONS0 |= ESP_RTC_CNTL_SW_SYS_RST;
	while(1);
}

void __machine_halt()
{
	// NOTE: a kernel panic. It stays here, saying so, to be seen
	xtensa_irq_mask();
	esp32s3_debug_hex("\r\nExOS: kernel panic, called from ", (unsigned long)__builtin_return_address(0));
	esp32s3_debug_puts("\r\n");
	while(1);
}

void __machine_reboot(void **vbase)
{
	__machine_reset();
}

void __machine_idle(void *args)
{
	// NOTE: no waiti here; the kernel tick is the processor's timer
	while(1);
}
