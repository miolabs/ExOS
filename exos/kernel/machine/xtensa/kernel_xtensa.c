// ExOS kernel port for Xtensa LX (call0 ABI)
//
// The code is compiled with -mabi=call0, so there are no register windows to
// spill: a context is the 16 address registers plus a few special ones.
//
// Everything that enters the kernel does it through one path, the "user"
// exception vector (PS.UM is always set):
//   - a kernel call (__kernel_do) is the `syscall` instruction
//   - every interrupt is a level 1 interrupt
// The handler saves the whole context on the stack of the interrupted thread
// (xtensa_frame_t), moves to the system stack and runs with level 1 interrupts
// masked, so kernel calls and interrupt handlers never interrupt each other.
// That is the same model as the ARMv7-M port (svc at the highest priority,
// every interrupt at the lowest).
//
// A thread switch is asked for with the level 1 software interrupt
// (__machine_req_switch) and is done on the way out of the handler, where the
// whole context of the thread is already saved.
//
// The machine layer of the chip provides the vectors' memory (section
// .vectors, at VECBASE), __xtensa_interrupt() and the startup code.

#include "xtensa.h"
#include <kernel/machine/hal.h>
#include <kernel/thread.h>
#include <kernel/panic.h>
#include <kernel/syscall.h>

extern int __stack_process_start__, __stack_process_end__;
extern int __tbss_start__, __tbss_end__;
extern int __tdata_start__, __tdata_end__, __tdata_load_start__;

void * const __machine_stack_start = &__stack_process_start__;
void * const __machine_stack_end = &__stack_process_end__;
// NOTE: the thread pointer of the initial thread (see sections.ld)
extern int __tls_main_tp__;
void * const __machine_tbss_start = &__tls_main_tp__;

// NOTE: these offsets are the fields of xtensa_frame_t (checked below)
__asm__(
	".equ F_PC, 0\n"
	".equ F_PS, 4\n"
	".equ F_A0, 8\n"
	".equ F_A1, 12\n"
	".equ F_A2, 16\n"
	".equ F_SAR, 72\n"
	".equ F_LBEG, 76\n"
	".equ F_LEND, 80\n"
	".equ F_LCOUNT, 84\n"
	".equ F_SCOMPARE1, 88\n"
	".equ F_ACCLO, 92\n"
	".equ F_ACCHI, 96\n"
	".equ F_BR, 100\n"
	".equ F_FCR, 104\n"
	".equ F_FSR, 108\n"
	".equ F_F0, 112\n"
	".equ F_SIZE, 176\n");

_Static_assert(__builtin_offsetof(xtensa_frame_t, A[2]) == 16, "frame");
_Static_assert(__builtin_offsetof(xtensa_frame_t, SAR) == 72, "frame");
_Static_assert(__builtin_offsetof(xtensa_frame_t, BR) == 100, "frame");
_Static_assert(__builtin_offsetof(xtensa_frame_t, F) == 112, "frame");
_Static_assert(sizeof(xtensa_frame_t) == 176, "frame");

// --- vectors ---------------------------------------------------------------
//
// At VECBASE. The window vectors (0x000..0x17F) are never taken: PS.WOE is 0.

__asm__(
	".section .vectors, \"ax\"\n"
	".global __xtensa_vectors\n"
	".align 4\n"
	"__xtensa_vectors:\n"
	".org 0x000\n"
	"	j __xtensa_unexpected\n"	// window overflow 4
	".org 0x040\n"
	"	j __xtensa_unexpected\n"	// window underflow 4
	".org 0x080\n"
	"	j __xtensa_unexpected\n"	// window overflow 8
	".org 0x0C0\n"
	"	j __xtensa_unexpected\n"	// window underflow 8
	".org 0x100\n"
	"	j __xtensa_unexpected\n"	// window overflow 12
	".org 0x140\n"
	"	j __xtensa_unexpected\n"	// window underflow 12
	".org 0x180\n"
	"	j __xtensa_unexpected\n"	// level 2 interrupt
	".org 0x1C0\n"
	"	j __xtensa_unexpected\n"	// level 3 interrupt
	".org 0x200\n"
	"	j __xtensa_unexpected\n"	// level 4 interrupt
	".org 0x240\n"
	"	j __xtensa_unexpected\n"	// level 5 interrupt
	".org 0x280\n"
	"	j __xtensa_unexpected\n"	// debug (level 6)
	".org 0x2C0\n"
	"	j __xtensa_unexpected\n"	// nmi (level 7)
	".org 0x300\n"
	"	j __xtensa_unexpected\n"	// kernel exception (PS.UM = 0, never)
	".org 0x340\n"
	"	j __xtensa_exception\n"		// user exception: kernel calls, level 1 interrupts, faults
	".org 0x3C0\n"
	"	j __xtensa_unexpected\n"	// double exception
	".org 0x400\n"

	// NOTE: stays next to the vectors (they reach it with a short jump)
	".section .vectors.text, \"ax\"\n"
	".literal_position\n"
	".align 4\n"
	"__xtensa_unexpected:\n"
	"	movi a1, __stack_end__\n"
	"	movi a2, 0\n"
	"	call0 __xtensa_fault\n"
	"1:	j 1b\n"

	".align 4\n"
	"__xtensa_exception:\n"
	// save the context on the stack that was in use
	"	addi a1, a1, -128\n"
	"	addi a1, a1, -(F_SIZE - 128)\n"
	"	s32i a0, a1, F_A0\n"
	"	s32i a2, a1, F_A2 + 0\n"
	"	s32i a3, a1, F_A2 + 4\n"
	"	s32i a4, a1, F_A2 + 8\n"
	"	s32i a5, a1, F_A2 + 12\n"
	"	s32i a6, a1, F_A2 + 16\n"
	"	s32i a7, a1, F_A2 + 20\n"
	"	s32i a8, a1, F_A2 + 24\n"
	"	s32i a9, a1, F_A2 + 28\n"
	"	s32i a10, a1, F_A2 + 32\n"
	"	s32i a11, a1, F_A2 + 36\n"
	"	s32i a12, a1, F_A2 + 40\n"
	"	s32i a13, a1, F_A2 + 44\n"
	"	s32i a14, a1, F_A2 + 48\n"
	"	s32i a15, a1, F_A2 + 52\n"
	"	addi a2, a1, 127\n"
	"	addi a2, a2, F_SIZE - 127\n"
	"	s32i a2, a1, F_A1\n"
	"	rsr a2, epc1\n"
	"	s32i a2, a1, F_PC\n"
	"	rsr a2, sar\n"
	"	s32i a2, a1, F_SAR\n"
	"	rsr a2, lbeg\n"
	"	s32i a2, a1, F_LBEG\n"
	"	rsr a2, lend\n"
	"	s32i a2, a1, F_LEND\n"
	"	rsr a2, lcount\n"
	"	s32i a2, a1, F_LCOUNT\n"
	"	rsr a2, scompare1\n"
	"	s32i a2, a1, F_SCOMPARE1\n"
	"	rsr a2, acclo\n"
	"	s32i a2, a1, F_ACCLO\n"
	"	rsr a2, acchi\n"
	"	s32i a2, a1, F_ACCHI\n"
	"	rsr a2, br\n"
	"	s32i a2, a1, F_BR\n"
	"	rur a2, fcr\n"
	"	s32i a2, a1, F_FCR\n"
	"	rur a2, fsr\n"
	"	s32i a2, a1, F_FSR\n"
	"	ssi f0, a1, F_F0 + 0\n"
	"	ssi f1, a1, F_F0 + 4\n"
	"	ssi f2, a1, F_F0 + 8\n"
	"	ssi f3, a1, F_F0 + 12\n"
	"	ssi f4, a1, F_F0 + 16\n"
	"	ssi f5, a1, F_F0 + 20\n"
	"	ssi f6, a1, F_F0 + 24\n"
	"	ssi f7, a1, F_F0 + 28\n"
	"	ssi f8, a1, F_F0 + 32\n"
	"	ssi f9, a1, F_F0 + 36\n"
	"	ssi f10, a1, F_F0 + 40\n"
	"	ssi f11, a1, F_F0 + 44\n"
	"	ssi f12, a1, F_F0 + 48\n"
	"	ssi f13, a1, F_F0 + 52\n"
	"	ssi f14, a1, F_F0 + 56\n"
	"	ssi f15, a1, F_F0 + 60\n"
	// the PS of the interrupted code, without the EXCM bit that the
	// exception has set
	"	rsr a2, ps\n"
	"	movi a3, ~0x10\n"
	"	and a2, a2, a3\n"
	"	s32i a2, a1, F_PS\n"
	// a15 = frame (a12..a15 are kept by the functions called)
	"	mov a15, a1\n"
	// the system stack, unless it is in use already (a fault in a handler)
	"	extui a3, a2, 0, 4\n"
	"	bnez a3, 1f\n"
	"	movi a1, __stack_end__\n"
	"1:\n"
	// leave the exception mode (zero overhead loops do not loop in it), with
	// the interrupts that EXCM masked still masked
	"	movi a3, 0x23\n"				// PS.UM, INTLEVEL 3
	"	wsr a3, ps\n"
	"	rsync\n"
	"	mov a2, a15\n"
	"	call0 __xtensa_handler\n"
	// has a thread switch been asked for?
	"	rsr a2, interrupt\n"
	"	bbci a2, 7, 2f\n"
	"	l32i a3, a15, F_PS\n"			// only on the way back to a thread
	"	extui a3, a3, 0, 4\n"
	"	bnez a3, 2f\n"
	"	movi a3, 0x80\n"
	"	wsr a3, intclear\n"
	"	mov a2, a15\n"
	"	call0 __switch\n"
	"	mov a15, a2\n"
	"2:\n"
	// restore the context in a15
	"	mov a1, a15\n"
	"	l32i a2, a1, F_PS\n"
	"	movi a3, 0x10\n"				// back in exception mode, for rfe
	"	or a2, a2, a3\n"
	"	wsr a2, ps\n"
	"	rsync\n"
	"	l32i a2, a1, F_PC\n"
	"	wsr a2, epc1\n"
	"	l32i a2, a1, F_SAR\n"
	"	wsr a2, sar\n"
	"	l32i a2, a1, F_LBEG\n"
	"	wsr a2, lbeg\n"
	"	l32i a2, a1, F_LEND\n"
	"	wsr a2, lend\n"
	"	l32i a2, a1, F_LCOUNT\n"
	"	wsr a2, lcount\n"
	"	l32i a2, a1, F_SCOMPARE1\n"
	"	wsr a2, scompare1\n"
	"	l32i a2, a1, F_ACCLO\n"
	"	wsr a2, acclo\n"
	"	l32i a2, a1, F_ACCHI\n"
	"	wsr a2, acchi\n"
	"	l32i a2, a1, F_BR\n"
	"	wsr a2, br\n"
	"	l32i a2, a1, F_FCR\n"
	"	wur a2, fcr\n"
	"	l32i a2, a1, F_FSR\n"
	"	wur a2, fsr\n"
	"	lsi f0, a1, F_F0 + 0\n"
	"	lsi f1, a1, F_F0 + 4\n"
	"	lsi f2, a1, F_F0 + 8\n"
	"	lsi f3, a1, F_F0 + 12\n"
	"	lsi f4, a1, F_F0 + 16\n"
	"	lsi f5, a1, F_F0 + 20\n"
	"	lsi f6, a1, F_F0 + 24\n"
	"	lsi f7, a1, F_F0 + 28\n"
	"	lsi f8, a1, F_F0 + 32\n"
	"	lsi f9, a1, F_F0 + 36\n"
	"	lsi f10, a1, F_F0 + 40\n"
	"	lsi f11, a1, F_F0 + 44\n"
	"	lsi f12, a1, F_F0 + 48\n"
	"	lsi f13, a1, F_F0 + 52\n"
	"	lsi f14, a1, F_F0 + 56\n"
	"	lsi f15, a1, F_F0 + 60\n"
	"	l32i a0, a1, F_A0\n"
	"	l32i a2, a1, F_A2 + 0\n"
	"	l32i a3, a1, F_A2 + 4\n"
	"	l32i a4, a1, F_A2 + 8\n"
	"	l32i a5, a1, F_A2 + 12\n"
	"	l32i a6, a1, F_A2 + 16\n"
	"	l32i a7, a1, F_A2 + 20\n"
	"	l32i a8, a1, F_A2 + 24\n"
	"	l32i a9, a1, F_A2 + 28\n"
	"	l32i a10, a1, F_A2 + 32\n"
	"	l32i a11, a1, F_A2 + 36\n"
	"	l32i a12, a1, F_A2 + 40\n"
	"	l32i a13, a1, F_A2 + 44\n"
	"	l32i a14, a1, F_A2 + 48\n"
	"	l32i a15, a1, F_A2 + 52\n"
	"	l32i a1, a1, F_A1\n"
	"	rfe\n"

	// int __kernel_do(EXOS_SYSTEM_FUNC entry, ...)
	//
	// The arguments after entry are put in memory, as the array that entry
	// gets. From a thread it is a syscall; with interrupts masked (a handler,
	// or the startup code) entry is called here.
	".section .text.__kernel_do, \"ax\"\n"
	".literal_position\n"
	".global __kernel_do\n"
	".type __kernel_do, @function\n"
	".align 4\n"
	"__kernel_do:\n"
	"	addi a1, a1, -32\n"
	"	s32i a0, a1, 0\n"
	"	s32i a3, a1, 4\n"
	"	s32i a4, a1, 8\n"
	"	s32i a5, a1, 12\n"
	"	s32i a6, a1, 16\n"
	"	s32i a7, a1, 20\n"
	"	rsr a8, ps\n"
	"	extui a8, a8, 0, 4\n"
	"	addi a3, a1, 4\n"
	"	bnez a8, 1f\n"
	"	syscall\n"					// a2 = entry, a3 = arguments; result in a2
	"	j 2f\n"
	"1:	mov a8, a2\n"
	"	mov a2, a3\n"
	"	callx0 a8\n"
	"2:	l32i a0, a1, 0\n"
	"	addi a1, a1, 32\n"
	"	ret\n"
	".size __kernel_do, . - __kernel_do\n"
	".text\n");

__weak void __xtensa_interrupt(unsigned pending)
{
}

// called for a fault, and with frame = NULL for a vector that is never used;
// the machine layer says what it can and stops
__weak __noreturn void __xtensa_fault(xtensa_frame_t *frame)
{
	while(1);
}

__used void __xtensa_handler(xtensa_frame_t *frame)
{
	unsigned cause = xtensa_rsr(exccause);
	switch(cause)
	{
		case XTENSA_EXCCAUSE_LEVEL1_INTERRUPT:
		{
			// NOTE: the software interrupt (thread switch) is taken care of
			// by the exception code
			unsigned pending = xtensa_rsr(interrupt) & xtensa_rsr(intenable)
				& ~(1 << XTENSA_INT_SOFTWARE);
			if (pending != 0)
				__xtensa_interrupt(pending);
			break;
		}
		case XTENSA_EXCCAUSE_SYSCALL:
		{
			// NOTE: the pc is that of the syscall instruction (3 bytes)
			frame->PC += 3;
			EXOS_SYSTEM_FUNC entry = (EXOS_SYSTEM_FUNC)frame->A[2];
			frame->A[2] = entry((unsigned long *)frame->A[3]);
			break;
		}
		default:
			__xtensa_fault(frame);
			break;
	}
}

__used void *__switch(void *sp)
{
	ASSERT(__running_thread != NULL, KERNEL_ERROR_NULL_POINTER);
	__running_thread->SP = sp;

	// check stack limit
	ASSERT(__running_thread->SP > __running_thread->StackStart, KERNEL_ERROR_STACK_OVERFLOW);
	ASSERT(*((unsigned long *)__running_thread->StackStart) == 0xcccccccc, KERNEL_ERROR_STACK_OVERFLOW);

	__running_thread = __kernel_schedule();

	ASSERT(__running_thread != NULL, KERNEL_ERROR_NULL_POINTER);
	ASSERT(__running_thread->Node.Type == EXOS_NODE_THREAD, KERNEL_ERROR_KERNEL_PANIC);

	// thread-locals are addressed from the THREADPTR register
	xtensa_wur(threadptr, (unsigned)__running_thread->TP);
	return __running_thread->SP;
}

void __machine_req_switch()
{
	xtensa_wsr(intset, 1 << XTENSA_INT_SOFTWARE);
}

void __machine_init_thread_stack(void **pstack, unsigned long arg, unsigned long pc, unsigned long lr)
{
	unsigned long top = (unsigned long)(*pstack) & ~15;
	xtensa_frame_t *frame = (xtensa_frame_t *)(top - sizeof(xtensa_frame_t));

	__mem_set(frame, frame + 1, 0);
	frame->PC = pc;
	frame->PS = XTENSA_PS_UM;	// interrupts enabled
	frame->A[0] = lr;
	frame->A[1] = top;
	frame->A[2] = arg;

	*pstack = frame;
}

void __machine_init_thread_local_storage(void **pstack)
{
	int bss_size = (void *)&__tbss_end__ - (void *)&__tbss_start__;
	int data_size = (void *)&__tdata_end__ - (void *)&__tdata_start__;

	void *stack_end = *pstack;

	__mem_copy(stack_end - data_size, stack_end, &__tdata_load_start__);
	stack_end -= data_size;
	__mem_set(stack_end - bss_size, stack_end, 0);
	stack_end -= bss_size;

	*pstack = stack_end;
}

int __machine_trylock(unsigned char *lock, unsigned char value)
{
	int done = 0;
	unsigned ps = xtensa_irq_mask();
	if (*lock != value)
	{
		*lock = value;
		done = 1;
	}
	xtensa_irq_restore(ps);
	return done;
}

void __machine_unlock(unsigned char *lock)
{
	*lock = 0;
}

void __machine_dsb(void)
{
	__asm__ volatile ("memw" ::: "memory");
}
