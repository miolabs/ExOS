#include <kernel/machine/hal.h>
#include <support/nrf52/nrf52.h>
#include <kernel/memory.h>
#include <kernel/panic.h>
#ifdef EXOS_NRF52_SOFTDEVICE
#include <support/nrf52/softdevice.h>
#endif

// NOTE: EasyDMA reaches all of the data RAM, so the heap is dma-able
EXOS_MEM_FLAGS __machine_heap_flags = EXOS_MEMF_DMA;

// NOTE: the nRF52 CPU always runs at 64MHz (from HFINT, or HFXO once started)
unsigned SystemCoreClock = NRF52_HFCLK;

void __machine_init()
{
	NVIC_SetPriority(PendSV_IRQn, 0xFF);	// set lowest priority for PendSV

	for (int i = 0; i < NRF52_IRQ_COUNT; i++)
	{
		// NOTE: a bootloader may have left interrupts enabled or pending
		NVIC_DisableIRQ((IRQn_Type)i);
		NVIC_ClearPendingIRQ((IRQn_Type)i);
		NVIC_SetPriority((IRQn_Type)i, 0xFF);		// set lowest priority for IRQ
	}
	NRF_CLOCK_INTENCLR = 0xFFFFFFFFUL;

#ifdef EXOS_NRF52_SOFTDEVICE
	// NOTE: its calls are supervisor calls, which need interrupts unmasked.
	// It also takes care of the crystal (the clock registers are its own)
	__enable_irq();
	nrf52_softdevice_enable();
#elif !defined(NRF52_NO_HFXO)
	// run from the 32MHz crystal; the internal RC is not accurate enough for
	// uart baudrates (and neither for radio/usb)
	if ((NRF_CLOCK_HFCLKSTAT & (NRF_CLOCK_HFCLKSTAT_SRC_XTAL | NRF_CLOCK_HFCLKSTAT_STATE_RUNNING)) !=
		(NRF_CLOCK_HFCLKSTAT_SRC_XTAL | NRF_CLOCK_HFCLKSTAT_STATE_RUNNING))
	{
		NRF_CLOCK_EVENTS_HFCLKSTARTED = 0;
		NRF_CLOCK_TASKS_HFCLKSTART = 1;
		while(!NRF_CLOCK_EVENTS_HFCLKSTARTED);
	}
#endif

	NVIC_SetPriority(SysTick_IRQn, 0xFF);	// set Priority for Systick Interrupt
	SysTick->LOAD = (SystemCoreClock / 1000) - 1;
	SysTick->CTRL = 0;
	SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;

	__board_init();

	// NOTE: reset handler runs with interrupts masked; svc (kernel calls) needs them
	__enable_irq();
}

void __machine_req_switch()
{
	SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;	// Set pending PendSV service (switch)
}

static inline void _debug_break()
{
#ifdef DEBUG
	// NOTE: bkpt escalates to a hard fault (and lockup) when no debugger is attached
	if (CoreDebug_DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk)
		__BKPT(0);
#endif
}

void __machine_reset()
{
	_debug_break();
	NVIC_SystemReset();
	while(1);
}

void __machine_halt()
{
	_debug_break();
	NVIC_SystemReset();
	while(1);
}

void __machine_reboot(void **vbase)
{
	__disable_irq();
	SysTick->CTRL = 0;

	for(unsigned i = 0; i < NRF52_IRQ_COUNT; i++)
	{
		NVIC_DisableIRQ((IRQn_Type)i);
		NVIC_ClearPendingIRQ((IRQn_Type)i);
	}
	SCB->VTOR = (unsigned)vbase;
	__enable_irq();

	__asm__ volatile (
		"mov r0, %0\n\t"
		"ldr r1, [r0, #0]\n\t"
		"msr msp, r1\n\t"		// load sp from vector #0
		"mov r1, #0\n\t"
		"msr control, r1\n\t"	// switch to system stack
		"ldr r1, [r0, #4]\n\t"	// load reset vector
		"bx r1\n\t"
		: : "r" (vbase) : "r0", "r1");

	// you should never get here
	__machine_reset();
}

void __machine_idle(void *args)
{
	// NOTE: no wfi here; the kernel tick is SysTick, which stops (with HCLK)
	// while the cpu sleeps. Low power idle needs an RTC based tick.
	while(1);
}
