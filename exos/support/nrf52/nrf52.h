#ifndef NRF52_H
#define NRF52_H

// Minimal register definitions for the Nordic nRF52840 (Cortex-M4F).
//
// This is NOT the Nordic MDK: it only describes what the ExOS port uses (core
// NVIC/SCB, CLOCK, POWER, GPIO, UART0, USBD), so the CMake firmware build needs no
// vendor package. The core helpers keep their CMSIS names and semantics, so a
// later switch to the MDK headers (nrf52840.h + core_cm4.h) is a drop-in.
//
// Register offsets are from the nRF52840 Product Specification v1.x.

#include <stdint.h>
#include <kernel/machine/armv7m/systick.h>

#define NRF52_HFCLK 64000000UL	// CPU clock (HFINT or HFXO, always 64 MHz)
#define NRF52_PCLK 16000000UL	// peripheral clock

// --- Cortex-M4 core -----------------------------------------------------------

#define __NVIC_PRIO_BITS 3	// nRF52: 8 priority levels

typedef struct
{
	__IM uint32_t CPUID;	// 0x00
	__IOM uint32_t ICSR;	// 0x04
	__IOM uint32_t VTOR;	// 0x08
	__IOM uint32_t AIRCR;	// 0x0C
	__IOM uint32_t SCR;		// 0x10
	__IOM uint32_t CCR;		// 0x14
	__IOM uint8_t SHP[12];	// 0x18 system handlers 4..15
	__IOM uint32_t SHCSR;	// 0x24
	__IOM uint32_t CFSR;	// 0x28
	__IOM uint32_t HFSR;	// 0x2C
} SCB_Type;

#define SCB ((SCB_Type *)0xE000ED00UL)

#define SCB_ICSR_PENDSVSET_Msk (1UL << 28)
#define SCB_ICSR_PENDSTCLR_Msk (1UL << 25)
#define SCB_AIRCR_VECTKEY (0x5FAUL << 16)
#define SCB_AIRCR_SYSRESETREQ_Msk (1UL << 2)

#define NVIC_ISER ((volatile uint32_t *)0xE000E100UL)
#define NVIC_ICER ((volatile uint32_t *)0xE000E180UL)
#define NVIC_ICPR ((volatile uint32_t *)0xE000E280UL)
#define NVIC_IPR ((volatile uint8_t *)0xE000E400UL)

#define CoreDebug_DHCSR (*(volatile uint32_t *)0xE000EDF0UL)
#define CoreDebug_DHCSR_C_DEBUGEN_Msk (1UL << 0)

typedef enum
{
	NonMaskableInt_IRQn = -14,
	HardFault_IRQn = -13,
	MemoryManagement_IRQn = -12,
	BusFault_IRQn = -11,
	UsageFault_IRQn = -10,
	SVCall_IRQn = -5,
	DebugMonitor_IRQn = -4,
	PendSV_IRQn = -2,
	SysTick_IRQn = -1,

	POWER_CLOCK_IRQn = 0,
	RADIO_IRQn = 1,
	UARTE0_UART0_IRQn = 2,
	SPIM0_SPIS0_TWIM0_TWIS0_SPI0_TWI0_IRQn = 3,
	SPIM1_SPIS1_TWIM1_TWIS1_SPI1_TWI1_IRQn = 4,
	NFCT_IRQn = 5,
	GPIOTE_IRQn = 6,
	SAADC_IRQn = 7,
	TIMER0_IRQn = 8,
	TIMER1_IRQn = 9,
	TIMER2_IRQn = 10,
	RTC0_IRQn = 11,
	TEMP_IRQn = 12,
	RNG_IRQn = 13,
	ECB_IRQn = 14,
	CCM_AAR_IRQn = 15,
	WDT_IRQn = 16,
	RTC1_IRQn = 17,
	QDEC_IRQn = 18,
	COMP_LPCOMP_IRQn = 19,
	SWI0_EGU0_IRQn = 20,
	SWI1_EGU1_IRQn = 21,
	SWI2_EGU2_IRQn = 22,
	SWI3_EGU3_IRQn = 23,
	SWI4_EGU4_IRQn = 24,
	SWI5_EGU5_IRQn = 25,
	TIMER3_IRQn = 26,
	TIMER4_IRQn = 27,
	PWM0_IRQn = 28,
	PDM_IRQn = 29,
	MWU_IRQn = 32,
	PWM1_IRQn = 33,
	PWM2_IRQn = 34,
	SPIM2_SPIS2_SPI2_IRQn = 35,
	RTC2_IRQn = 36,
	I2S_IRQn = 37,
	FPU_IRQn = 38,
	USBD_IRQn = 39,
	UARTE1_IRQn = 40,
	QSPI_IRQn = 41,
	CRYPTOCELL_IRQn = 42,
	PWM3_IRQn = 45,
	SPIM3_IRQn = 47,
} IRQn_Type;

#define NRF52_IRQ_COUNT 48

static inline void __disable_irq(void) { __asm__ volatile ("cpsid i" ::: "memory"); }
static inline void __enable_irq(void) { __asm__ volatile ("cpsie i" ::: "memory"); }
static inline void __DSB(void) { __asm__ volatile ("dsb 0xF" ::: "memory"); }
static inline void __ISB(void) { __asm__ volatile ("isb 0xF" ::: "memory"); }
#define __BKPT(value) __asm__ volatile ("bkpt " #value)

static inline void NVIC_EnableIRQ(IRQn_Type irq)
{
	NVIC_ISER[(unsigned)irq >> 5] = 1UL << ((unsigned)irq & 31);
}

static inline void NVIC_DisableIRQ(IRQn_Type irq)
{
	NVIC_ICER[(unsigned)irq >> 5] = 1UL << ((unsigned)irq & 31);
	__DSB();
	__ISB();
}

static inline void NVIC_ClearPendingIRQ(IRQn_Type irq)
{
	NVIC_ICPR[(unsigned)irq >> 5] = 1UL << ((unsigned)irq & 31);
}

// NOTE: as in CMSIS, priority is the logical level (0 = highest); out of range
// values saturate to the lowest level
static inline void NVIC_SetPriority(IRQn_Type irq, uint32_t priority)
{
	uint8_t value = (uint8_t)(priority << (8 - __NVIC_PRIO_BITS));
	if ((int)irq >= 0)
		NVIC_IPR[irq] = value;
	else
		SCB->SHP[((unsigned)irq & 0xF) - 4] = value;
}

static inline void NVIC_SystemReset(void)
{
	__DSB();
	SCB->AIRCR = SCB_AIRCR_VECTKEY | SCB_AIRCR_SYSRESETREQ_Msk;
	__DSB();
	while(1);
}

// --- peripherals ----------------------------------------------------------------

#define NRF_REG(base, offset) (*(volatile uint32_t *)((base) + (offset)))

// CLOCK and POWER share the same peripheral ID / base address
#define NRF_CLOCK_BASE 0x40000000UL
#define NRF_CLOCK_TASKS_HFCLKSTART		NRF_REG(NRF_CLOCK_BASE, 0x000)
#define NRF_CLOCK_TASKS_HFCLKSTOP		NRF_REG(NRF_CLOCK_BASE, 0x004)
#define NRF_CLOCK_TASKS_LFCLKSTART		NRF_REG(NRF_CLOCK_BASE, 0x008)
#define NRF_CLOCK_TASKS_LFCLKSTOP		NRF_REG(NRF_CLOCK_BASE, 0x00C)
#define NRF_CLOCK_EVENTS_HFCLKSTARTED	NRF_REG(NRF_CLOCK_BASE, 0x100)
#define NRF_CLOCK_EVENTS_LFCLKSTARTED	NRF_REG(NRF_CLOCK_BASE, 0x104)
#define NRF_CLOCK_INTENCLR				NRF_REG(NRF_CLOCK_BASE, 0x308)
#define NRF_CLOCK_HFCLKSTAT				NRF_REG(NRF_CLOCK_BASE, 0x40C)
#define NRF_CLOCK_LFCLKSRC				NRF_REG(NRF_CLOCK_BASE, 0x518)
#define NRF_CLOCK_HFCLKSTAT_SRC_XTAL (1UL << 0)
#define NRF_CLOCK_HFCLKSTAT_STATE_RUNNING (1UL << 16)
#define NRF_CLOCK_LFCLKSRC_RC 0
#define NRF_CLOCK_LFCLKSRC_XTAL 1
#define NRF_CLOCK_LFCLKSRC_SYNTH 2

#define NRF_POWER_BASE 0x40000000UL
#define NRF_POWER_EVENTS_USBDETECTED	NRF_REG(NRF_POWER_BASE, 0x11C)	// voltage detected on VBUS
#define NRF_POWER_EVENTS_USBREMOVED		NRF_REG(NRF_POWER_BASE, 0x120)	// voltage removed from VBUS
#define NRF_POWER_EVENTS_USBPWRRDY		NRF_REG(NRF_POWER_BASE, 0x124)	// usb 3.3V supply ready
#define NRF_POWER_INTENSET				NRF_REG(NRF_POWER_BASE, 0x304)	// NOTE: same register as NRF_CLOCK_INTENSET
#define NRF_POWER_INTENCLR				NRF_REG(NRF_POWER_BASE, 0x308)
#define NRF_POWER_RESETREAS		NRF_REG(NRF_POWER_BASE, 0x400)
#define NRF_POWER_USBREGSTATUS	NRF_REG(NRF_POWER_BASE, 0x438)
#define NRF_POWER_INT_USBDETECTED (1UL << 7)
#define NRF_POWER_INT_USBREMOVED (1UL << 8)
#define NRF_POWER_INT_USBPWRRDY (1UL << 9)
#define NRF_POWER_USBREGSTATUS_VBUSDETECT (1UL << 0)
#define NRF_POWER_USBREGSTATUS_OUTPUTRDY (1UL << 1)
#define NRF_POWER_GPREGRET		NRF_REG(NRF_POWER_BASE, 0x51C)
#define NRF_POWER_GPREGRET2		NRF_REG(NRF_POWER_BASE, 0x520)

// GPIO: two ports, P0 (32 pins) and P1 (16 pins)
#define NRF_P0_BASE 0x50000000UL
#define NRF_P1_BASE 0x50000300UL
#define NRF_GPIO_OUT(base)			NRF_REG(base, 0x504)
#define NRF_GPIO_OUTSET(base)		NRF_REG(base, 0x508)
#define NRF_GPIO_OUTCLR(base)		NRF_REG(base, 0x50C)
#define NRF_GPIO_IN(base)			NRF_REG(base, 0x510)
#define NRF_GPIO_DIR(base)			NRF_REG(base, 0x514)
#define NRF_GPIO_DIRSET(base)		NRF_REG(base, 0x518)
#define NRF_GPIO_DIRCLR(base)		NRF_REG(base, 0x51C)
#define NRF_GPIO_PIN_CNF(base, n)	NRF_REG(base, 0x700 + ((n) << 2))

#define NRF_GPIO_PIN_CNF_DIR_OUTPUT (1UL << 0)
#define NRF_GPIO_PIN_CNF_INPUT_DISCONNECT (1UL << 1)
#define NRF_GPIO_PIN_CNF_PULL_DOWN (1UL << 2)
#define NRF_GPIO_PIN_CNF_PULL_UP (3UL << 2)
#define NRF_GPIO_PIN_CNF_DRIVE_S0D1 (6UL << 8)	// standard 0, disconnect 1 (open drain)

// UART0 (legacy, byte oriented; shares ID 2 with UARTE0)
#define NRF_UART0_BASE 0x40002000UL
#define NRF_UART_TASKS_STARTRX(base)	NRF_REG(base, 0x000)
#define NRF_UART_TASKS_STOPRX(base)		NRF_REG(base, 0x004)
#define NRF_UART_TASKS_STARTTX(base)	NRF_REG(base, 0x008)
#define NRF_UART_TASKS_STOPTX(base)		NRF_REG(base, 0x00C)
#define NRF_UART_EVENTS_RXDRDY(base)	NRF_REG(base, 0x108)
#define NRF_UART_EVENTS_TXDRDY(base)	NRF_REG(base, 0x11C)
#define NRF_UART_EVENTS_ERROR(base)		NRF_REG(base, 0x124)
#define NRF_UART_INTENSET(base)			NRF_REG(base, 0x304)
#define NRF_UART_INTENCLR(base)			NRF_REG(base, 0x308)
#define NRF_UART_ERRORSRC(base)			NRF_REG(base, 0x480)
#define NRF_UART_ENABLE(base)			NRF_REG(base, 0x500)
#define NRF_UART_PSELRTS(base)			NRF_REG(base, 0x508)
#define NRF_UART_PSELTXD(base)			NRF_REG(base, 0x50C)
#define NRF_UART_PSELCTS(base)			NRF_REG(base, 0x510)
#define NRF_UART_PSELRXD(base)			NRF_REG(base, 0x514)
#define NRF_UART_RXD(base)				NRF_REG(base, 0x518)
#define NRF_UART_TXD(base)				NRF_REG(base, 0x51C)
#define NRF_UART_BAUDRATE(base)			NRF_REG(base, 0x524)
#define NRF_UART_CONFIG(base)			NRF_REG(base, 0x56C)

#define NRF_UART_INT_RXDRDY (1UL << 2)
#define NRF_UART_INT_TXDRDY (1UL << 7)
#define NRF_UART_INT_ERROR (1UL << 9)
#define NRF_UART_ERRORSRC_OVERRUN (1UL << 0)
#define NRF_UART_ERRORSRC_PARITY (1UL << 1)
#define NRF_UART_ERRORSRC_FRAMING (1UL << 2)
#define NRF_UART_ERRORSRC_BREAK (1UL << 3)
#define NRF_UART_ENABLE_ENABLED 4
#define NRF_UART_CONFIG_HWFC (1UL << 0)
#define NRF_UART_CONFIG_PARITY_INCLUDED (7UL << 1)
#define NRF_UART_CONFIG_STOP_2 (1UL << 4)
#define NRF_PSEL_DISCONNECTED 0xFFFFFFFFUL

// USBD (full speed usb device, nRF52840 only): EP0 plus 7 bulk/interrupt
// endpoints in each direction, all of them through a single EasyDMA channel
// (the isochronous endpoint 8 is not described here)
#define NRF_USBD_BASE 0x40027000UL
#define NRF_USBD_TASKS_STARTEPIN(n)		NRF_REG(NRF_USBD_BASE, 0x004 + ((n) << 2))
#define NRF_USBD_TASKS_STARTEPOUT(n)	NRF_REG(NRF_USBD_BASE, 0x028 + ((n) << 2))
#define NRF_USBD_TASKS_EP0RCVOUT		NRF_REG(NRF_USBD_BASE, 0x04C)
#define NRF_USBD_TASKS_EP0STATUS		NRF_REG(NRF_USBD_BASE, 0x050)
#define NRF_USBD_TASKS_EP0STALL			NRF_REG(NRF_USBD_BASE, 0x054)
#define NRF_USBD_EVENTS_USBRESET		NRF_REG(NRF_USBD_BASE, 0x100)
#define NRF_USBD_EVENTS_STARTED			NRF_REG(NRF_USBD_BASE, 0x104)
#define NRF_USBD_EVENTS_ENDEPIN(n)		NRF_REG(NRF_USBD_BASE, 0x108 + ((n) << 2))
#define NRF_USBD_EVENTS_EP0DATADONE		NRF_REG(NRF_USBD_BASE, 0x128)
#define NRF_USBD_EVENTS_ENDEPOUT(n)		NRF_REG(NRF_USBD_BASE, 0x130 + ((n) << 2))
#define NRF_USBD_EVENTS_SOF				NRF_REG(NRF_USBD_BASE, 0x154)
#define NRF_USBD_EVENTS_USBEVENT		NRF_REG(NRF_USBD_BASE, 0x158)
#define NRF_USBD_EVENTS_EP0SETUP		NRF_REG(NRF_USBD_BASE, 0x15C)
#define NRF_USBD_EVENTS_EPDATA			NRF_REG(NRF_USBD_BASE, 0x160)
#define NRF_USBD_SHORTS					NRF_REG(NRF_USBD_BASE, 0x200)
#define NRF_USBD_INTEN					NRF_REG(NRF_USBD_BASE, 0x300)
#define NRF_USBD_INTENSET				NRF_REG(NRF_USBD_BASE, 0x304)
#define NRF_USBD_INTENCLR				NRF_REG(NRF_USBD_BASE, 0x308)
#define NRF_USBD_EVENTCAUSE				NRF_REG(NRF_USBD_BASE, 0x400)
#define NRF_USBD_HALTED_EPIN(n)			NRF_REG(NRF_USBD_BASE, 0x420 + ((n) << 2))
#define NRF_USBD_HALTED_EPOUT(n)		NRF_REG(NRF_USBD_BASE, 0x444 + ((n) << 2))
#define NRF_USBD_EPSTATUS				NRF_REG(NRF_USBD_BASE, 0x468)
#define NRF_USBD_EPDATASTATUS			NRF_REG(NRF_USBD_BASE, 0x46C)
#define NRF_USBD_USBADDR				NRF_REG(NRF_USBD_BASE, 0x470)
#define NRF_USBD_BMREQUESTTYPE			NRF_REG(NRF_USBD_BASE, 0x480)
#define NRF_USBD_BREQUEST				NRF_REG(NRF_USBD_BASE, 0x484)
#define NRF_USBD_WVALUEL				NRF_REG(NRF_USBD_BASE, 0x488)
#define NRF_USBD_WVALUEH				NRF_REG(NRF_USBD_BASE, 0x48C)
#define NRF_USBD_WINDEXL				NRF_REG(NRF_USBD_BASE, 0x490)
#define NRF_USBD_WINDEXH				NRF_REG(NRF_USBD_BASE, 0x494)
#define NRF_USBD_WLENGTHL				NRF_REG(NRF_USBD_BASE, 0x498)
#define NRF_USBD_WLENGTHH				NRF_REG(NRF_USBD_BASE, 0x49C)
#define NRF_USBD_SIZE_EPOUT(n)			NRF_REG(NRF_USBD_BASE, 0x4A0 + ((n) << 2))
#define NRF_USBD_ENABLE					NRF_REG(NRF_USBD_BASE, 0x500)
#define NRF_USBD_USBPULLUP				NRF_REG(NRF_USBD_BASE, 0x504)
#define NRF_USBD_DTOGGLE				NRF_REG(NRF_USBD_BASE, 0x50C)
#define NRF_USBD_EPINEN					NRF_REG(NRF_USBD_BASE, 0x510)
#define NRF_USBD_EPOUTEN				NRF_REG(NRF_USBD_BASE, 0x514)
#define NRF_USBD_EPSTALL				NRF_REG(NRF_USBD_BASE, 0x518)
#define NRF_USBD_LOWPOWER				NRF_REG(NRF_USBD_BASE, 0x52C)
#define NRF_USBD_EPIN_PTR(n)			NRF_REG(NRF_USBD_BASE, 0x600 + ((n) * 0x14))
#define NRF_USBD_EPIN_MAXCNT(n)			NRF_REG(NRF_USBD_BASE, 0x604 + ((n) * 0x14))
#define NRF_USBD_EPIN_AMOUNT(n)			NRF_REG(NRF_USBD_BASE, 0x608 + ((n) * 0x14))
#define NRF_USBD_EPOUT_PTR(n)			NRF_REG(NRF_USBD_BASE, 0x700 + ((n) * 0x14))
#define NRF_USBD_EPOUT_MAXCNT(n)		NRF_REG(NRF_USBD_BASE, 0x704 + ((n) * 0x14))
#define NRF_USBD_EPOUT_AMOUNT(n)		NRF_REG(NRF_USBD_BASE, 0x708 + ((n) * 0x14))

#define NRF_USBD_INT_USBRESET (1UL << 0)
#define NRF_USBD_INT_STARTED (1UL << 1)
#define NRF_USBD_INT_ENDEPIN(n) (1UL << (2 + (n)))
#define NRF_USBD_INT_EP0DATADONE (1UL << 10)
#define NRF_USBD_INT_ENDEPOUT(n) (1UL << (12 + (n)))
#define NRF_USBD_INT_SOF (1UL << 21)
#define NRF_USBD_INT_USBEVENT (1UL << 22)
#define NRF_USBD_INT_EP0SETUP (1UL << 23)
#define NRF_USBD_INT_EPDATA (1UL << 24)
#define NRF_USBD_EVENTCAUSE_SUSPEND (1UL << 8)
#define NRF_USBD_EVENTCAUSE_RESUME (1UL << 9)
#define NRF_USBD_EVENTCAUSE_USBWUALLOWED (1UL << 10)
#define NRF_USBD_EVENTCAUSE_READY (1UL << 11)
#define NRF_USBD_EPDATASTATUS_EPIN(n) (1UL << (n))			// n = 1..7; write 1 to clear
#define NRF_USBD_EPDATASTATUS_EPOUT(n) (1UL << (16 + (n)))
// EPSTALL and DTOGGLE select the endpoint by its usb address (bit 7 = IN)
#define NRF_USBD_EPSTALL_STALL (1UL << 8)
#define NRF_USBD_DTOGGLE_DATA0 (1UL << 8)
#define NRF_USBD_DTOGGLE_DATA1 (2UL << 8)

extern unsigned SystemCoreClock;

#endif // NRF52_H
