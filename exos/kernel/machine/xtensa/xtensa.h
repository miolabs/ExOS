#ifndef EXOS_MACHINE_XTENSA_H
#define EXOS_MACHINE_XTENSA_H

// Xtensa LX processor: special registers and the saved context of the ExOS
// port (see kernel_xtensa.c)

#define XTENSA_PS_INTLEVEL_MASK 0xF
#define XTENSA_PS_EXCM (1<<4)
#define XTENSA_PS_UM (1<<5)
#define XTENSA_PS_WOE (1<<18)

// level that the kernel and its interrupt handlers run at (it masks every
// interrupt that ExOS uses, which are all level 1)
#define XTENSA_KERNEL_INTLEVEL 3

#define XTENSA_EXCCAUSE_ILLEGAL_INSTRUCTION 0
#define XTENSA_EXCCAUSE_SYSCALL 1
#define XTENSA_EXCCAUSE_LEVEL1_INTERRUPT 4

// level 1 interrupts of the processor itself (ESP32, ESP32-S3 configuration)
#define XTENSA_INT_TIMER0 6		// CCOMPARE0
#define XTENSA_INT_SOFTWARE 7

// NOTE: the layout is known to the assembly code in kernel_xtensa.c
typedef struct
{
	unsigned long PC;
	unsigned long PS;
	unsigned long A[16];
	unsigned long SAR;
	unsigned long LBEG, LEND, LCOUNT;
	unsigned long SCOMPARE1;
	unsigned long ACCLO, ACCHI;
	unsigned long BR;
	unsigned long FCR, FSR;
	unsigned long F[16];
} xtensa_frame_t;

#define xtensa_rsr(reg) ({ unsigned __v; \
	__asm__ volatile ("rsr %0, " #reg : "=r" (__v)); __v; })
#define xtensa_wsr(reg, value) do { unsigned __v = (value); \
	__asm__ volatile ("wsr %0, " #reg "\n\trsync" : : "r" (__v)); } while(0)
#define xtensa_wur(reg, value) do { unsigned __v = (value); \
	__asm__ volatile ("wur %0, " #reg : : "r" (__v)); } while(0)

// masks the interrupts; returns what xtensa_irq_restore() needs
static inline unsigned xtensa_irq_mask(void)
{
	unsigned ps;
	__asm__ volatile ("rsil %0, 3" : "=r" (ps));	// XTENSA_KERNEL_INTLEVEL
	return ps;
}

static inline void xtensa_irq_restore(unsigned ps)
{
	__asm__ volatile ("wsr %0, ps\n\trsync" : : "r" (ps));
}

// provided by the machine layer of the chip
void __xtensa_interrupt(unsigned pending);
void __xtensa_fault(xtensa_frame_t *frame) __attribute__((noreturn));

#endif // EXOS_MACHINE_XTENSA_H
