// Reset handler and vector table for nRF52840
//
// NOTE: there is no SystemInit() here. The errata workarounds and UICR setup
// that Nordic's system_nrf52840.c applies are register writes that survive
// until the next reset, and a bootloader built on the nRF5 SDK (as the UF2
// bootloader of the XIAO is) has applied them before starting the application.
// A firmware flashed at address 0 (no bootloader) runs without them.

#include <support/nrf52/nrf52.h>
#include <kernel/machine/hal.h>
#include <kernel/startup.h>
#include <kernel/panic.h>

extern int __stack_start__, __stack_end__;
extern int __stack_process_start__, __stack_process_end__;
extern int __bss_start__, __bss_end__;
extern int __data_start__, __data_end__, __data_load_start__;
extern int __tbss_start__, __tbss_end__;
extern int __tdata_start__, __tdata_end__, __tdata_load_start__;

typedef void (*vector_t)();
extern const vector_t _vectors[];

// The kernel gives the initial thread TP = __tbss_start__, and the compiler
// addresses a thread-local at TP + 8 + offset (ARM EABI: an 8 byte TCB comes
// first). So the initial thread's copy of the TLS image lives 8 bytes above
// the linked one; the linker script reserves that room after .tdata.
#define TLS_TCB_SIZE 8

// runs on the main (system) stack
__init __used void __nrf52_init_process_stack()
{
#ifdef DEBUG
	// initialize process stack
	__mem_set(&__stack_process_start__, &__stack_process_end__, 0xcc);
#endif
}

// runs on the process stack
__init __used __noreturn void __nrf52_start()
{
#ifdef DEBUG
	// initialize system stack
	__mem_set(&__stack_start__, &__stack_end__, 0xcc);
#endif

	// initialize bss, data sections
	__mem_set(&__bss_start__, &__bss_end__, 0);
	__mem_copy(&__data_start__, &__data_end__, &__data_load_start__);

	// initialize bss, data tls sections of the initial thread
	__mem_set((void *)&__tbss_start__ + TLS_TCB_SIZE, (void *)&__tbss_end__ + TLS_TCB_SIZE, 0);
	__mem_copy((void *)&__tdata_start__ + TLS_TCB_SIZE, (void *)&__tdata_end__ + TLS_TCB_SIZE, &__tdata_load_start__);

	__kernel_start();

	while(1);
}

__init __naked void Reset_Handler()
{
	__asm__ volatile (
		"cpsid i\n\t"
#ifdef EXOS_NRF52_SOFTDEVICE
		// interrupts enter through the MBR (table at 0), which forwards them
		// to the SoftDevice and that to us (see nrf52_softdevice_enable)
		"movs r0, #0\n\t"
		"ldr r1, =0xE000ED08\n\t"
		"str r0, [r1]\n\t"
		"ldr r0, =_vectors\n\t"
#else
		// take over the vector table (a bootloader leaves its own, or the MBR forwarding)
		"ldr r0, =_vectors\n\t"
		"ldr r1, =0xE000ED08\n\t"
		"str r0, [r1]\n\t"
#endif
		"ldr r1, [r0]\n\t"
		"msr msp, r1\n\t"
		"bl __nrf52_init_process_stack\n\t"
		// switch to process stack
		"ldr r0, =__stack_process_end__\n\t"
		"msr psp, r0\n\t"
		"movs r0, #2\n\t"
		"msr control, r0\n\t"
		"isb\n\t"
		"b __nrf52_start\n\t"
		".ltorg\n\t");
}

__init void Default_Handler()
{
	kernel_panic(KERNEL_ERROR_UNKNOWN);
}

#define __weak_handler __attribute__((weak, alias("Default_Handler")))

void NMI_Handler() __weak_handler;
void HardFault_Handler() __weak_handler;
void MemManage_Handler() __weak_handler;
void BusFault_Handler() __weak_handler;
void UsageFault_Handler() __weak_handler;
void SVC_Handler() __weak_handler;
void DebugMon_Handler() __weak_handler;
void PendSV_Handler() __weak_handler;
void SysTick_Handler() __weak_handler;

void POWER_CLOCK_IRQHandler() __weak_handler;
void RADIO_IRQHandler() __weak_handler;
void UARTE0_UART0_IRQHandler() __weak_handler;
void SPIM0_SPIS0_TWIM0_TWIS0_SPI0_TWI0_IRQHandler() __weak_handler;
void SPIM1_SPIS1_TWIM1_TWIS1_SPI1_TWI1_IRQHandler() __weak_handler;
void NFCT_IRQHandler() __weak_handler;
void GPIOTE_IRQHandler() __weak_handler;
void SAADC_IRQHandler() __weak_handler;
void TIMER0_IRQHandler() __weak_handler;
void TIMER1_IRQHandler() __weak_handler;
void TIMER2_IRQHandler() __weak_handler;
void RTC0_IRQHandler() __weak_handler;
void TEMP_IRQHandler() __weak_handler;
void RNG_IRQHandler() __weak_handler;
void ECB_IRQHandler() __weak_handler;
void CCM_AAR_IRQHandler() __weak_handler;
void WDT_IRQHandler() __weak_handler;
void RTC1_IRQHandler() __weak_handler;
void QDEC_IRQHandler() __weak_handler;
void COMP_LPCOMP_IRQHandler() __weak_handler;
void SWI0_EGU0_IRQHandler() __weak_handler;
void SWI1_EGU1_IRQHandler() __weak_handler;
void SWI2_EGU2_IRQHandler() __weak_handler;
void SWI3_EGU3_IRQHandler() __weak_handler;
void SWI4_EGU4_IRQHandler() __weak_handler;
void SWI5_EGU5_IRQHandler() __weak_handler;
void TIMER3_IRQHandler() __weak_handler;
void TIMER4_IRQHandler() __weak_handler;
void PWM0_IRQHandler() __weak_handler;
void PDM_IRQHandler() __weak_handler;
void MWU_IRQHandler() __weak_handler;
void PWM1_IRQHandler() __weak_handler;
void PWM2_IRQHandler() __weak_handler;
void SPIM2_SPIS2_SPI2_IRQHandler() __weak_handler;
void RTC2_IRQHandler() __weak_handler;
void I2S_IRQHandler() __weak_handler;
void FPU_IRQHandler() __weak_handler;
void USBD_IRQHandler() __weak_handler;
void UARTE1_IRQHandler() __weak_handler;
void QSPI_IRQHandler() __weak_handler;
void CRYPTOCELL_IRQHandler() __weak_handler;
void PWM3_IRQHandler() __weak_handler;
void SPIM3_IRQHandler() __weak_handler;

__used const vector_t _vectors[16 + NRF52_IRQ_COUNT] __attribute__((section(".vectors"))) =
{
	(vector_t)&__stack_end__,
	Reset_Handler,
	NMI_Handler,
	HardFault_Handler,
	MemManage_Handler,
	BusFault_Handler,
	UsageFault_Handler,
	0, 0, 0, 0,	// Reserved
	SVC_Handler,
	DebugMon_Handler,
	0,	// Reserved
	PendSV_Handler,
	SysTick_Handler,

	POWER_CLOCK_IRQHandler,		// 0
	RADIO_IRQHandler,
	UARTE0_UART0_IRQHandler,
	SPIM0_SPIS0_TWIM0_TWIS0_SPI0_TWI0_IRQHandler,
	SPIM1_SPIS1_TWIM1_TWIS1_SPI1_TWI1_IRQHandler,
	NFCT_IRQHandler,
	GPIOTE_IRQHandler,
	SAADC_IRQHandler,
	TIMER0_IRQHandler,			// 8
	TIMER1_IRQHandler,
	TIMER2_IRQHandler,
	RTC0_IRQHandler,
	TEMP_IRQHandler,
	RNG_IRQHandler,
	ECB_IRQHandler,
	CCM_AAR_IRQHandler,
	WDT_IRQHandler,				// 16
	RTC1_IRQHandler,
	QDEC_IRQHandler,
	COMP_LPCOMP_IRQHandler,
	SWI0_EGU0_IRQHandler,
	SWI1_EGU1_IRQHandler,
	SWI2_EGU2_IRQHandler,
	SWI3_EGU3_IRQHandler,
	SWI4_EGU4_IRQHandler,		// 24
	SWI5_EGU5_IRQHandler,
	TIMER3_IRQHandler,
	TIMER4_IRQHandler,
	PWM0_IRQHandler,
	PDM_IRQHandler,
	0,	// Reserved
	0,	// Reserved
	MWU_IRQHandler,				// 32
	PWM1_IRQHandler,
	PWM2_IRQHandler,
	SPIM2_SPIS2_SPI2_IRQHandler,
	RTC2_IRQHandler,
	I2S_IRQHandler,
	FPU_IRQHandler,
	USBD_IRQHandler,
	UARTE1_IRQHandler,			// 40
	QSPI_IRQHandler,
	CRYPTOCELL_IRQHandler,
	0,	// Reserved
	0,	// Reserved
	PWM3_IRQHandler,
	0,	// Reserved
	SPIM3_IRQHandler,
};
