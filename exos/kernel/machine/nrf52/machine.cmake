# Machine layer for Nordic nRF52840 (Cortex-M4F), included by a board.cmake.
#
# Appends to EXOS_BOARD_CPU_FLAGS / EXOS_BOARD_SRCS / EXOS_BOARD_LINK_DIRS.

# NOTE: soft float. The armv7m context switch saves r4-r11 only (no FPU
# registers), and the FPU is left disabled.
list(APPEND EXOS_BOARD_CPU_FLAGS
	-mcpu=cortex-m4
	-mthumb
	-mfloat-abi=soft)

list(APPEND EXOS_BOARD_SRCS
	${EXOS_K}/kernel/machine/armv7m/kernel_armv7m.c
	${EXOS_K}/kernel/machine/armv7m/machine_armv7m.c
	${EXOS_K}/kernel/machine/armv7m/systick.c
	${EXOS_K}/kernel/machine/nrf52/machine_nrf52.c
	${EXOS_K}/kernel/machine/nrf52/startup_nrf52.c
	${EXOS_K}/support/nrf52/gpio.c
	${EXOS_K}/support/nrf52/uart.c
	${EXOS_K}/kernel/driver/comm/comm_uart.c)

# usb device: controller driver, device framework and the CDC-ACM serial port
# function. NOTE: none of it ends up in a firmware that does not start usb
# (usb_device_start); the linker drops unused sections.
list(APPEND EXOS_BOARD_SRCS
	${EXOS_K}/support/nrf52/usbd.c
	${EXOS_K}/kernel/driver/usb/device.c
	${EXOS_K}/kernel/driver/usb/configuration.c
	${EXOS_K}/support/usb/device/cdc_acm.c)

# sections.ld
list(APPEND EXOS_BOARD_LINK_DIRS
	${EXOS_K}/kernel/machine/armv7m)
