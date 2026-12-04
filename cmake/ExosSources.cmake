# ExosSources.cmake -- source lists shared by the host (ExosHost.cmake) and the
# firmware (ExosTarget.cmake) builds.

# Repo root that contains the exos/ source tree.
get_filename_component(EXOS_SDK_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(EXOS_K "${EXOS_SDK_ROOT}/exos")

# Portable kernel + POSIX layer: no machine, board or driver code.
set(EXOS_PORTABLE_SRCS
	${EXOS_K}/kernel/startup.c
	${EXOS_K}/kernel/thread.c
	${EXOS_K}/kernel/thread_pool.c
	${EXOS_K}/kernel/event.c
	${EXOS_K}/kernel/mutex.c
	${EXOS_K}/kernel/list.c
	${EXOS_K}/kernel/timer.c
	${EXOS_K}/kernel/memory.c
	${EXOS_K}/kernel/io.c
	${EXOS_K}/kernel/tree.c
	${EXOS_K}/kernel/port.c
	${EXOS_K}/kernel/panic.c
	${EXOS_K}/kernel/types.c
	${EXOS_K}/kernel/verbose.c
	${EXOS_K}/kernel/dispatch.c
	${EXOS_K}/kernel/fifo.c
	${EXOS_K}/kernel/iobuffer.c
	${EXOS_K}/kernel/datetime.c
	${EXOS_K}/kernel/machine/hal.c
	${EXOS_K}/support/services/init.c
	${EXOS_K}/kernel/posix/posix.c
	${EXOS_K}/kernel/posix/pthread.c
	${EXOS_K}/kernel/posix/pthread_cond.c
	${EXOS_K}/kernel/posix/pthread_time.c
	${EXOS_K}/kernel/posix/stdio.c
	${EXOS_K}/kernel/posix/stdlib.c
	${EXOS_K}/kernel/posix/string.c
	${EXOS_K}/kernel/posix/unistd.c
	${EXOS_K}/kernel/posix/errno.c
	${EXOS_K}/kernel/posix/fcntl.c)
