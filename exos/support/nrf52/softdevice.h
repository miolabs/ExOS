#ifndef NRF52_SOFTDEVICE_H
#define NRF52_SOFTDEVICE_H

// Nordic's SoftDevice (the BLE stack that sits in flash below the firmware)
// under ExOS. Only in a firmware built with EXOS_NRF52_SOFTDEVICE.
//
// The SoftDevice is enabled at startup (__machine_init) and stays enabled.
// From then on:
// - interrupt priorities 0, 1 and 4 are its own. ExOS keeps all of its
//   interrupts at the lowest priority (7), and its kernel calls (svc #0, which
//   the SoftDevice forwards) run at 4.
// - RADIO, TIMER0, RTC0, POWER, CLOCK, RNG, ECB, CCM, AAR, TEMP, NVMC and SWI5
//   belong to it; writing to their registers is a fault. Use its API (sd_xxx).
// - the sd_xxx calls are supervisor calls: threads and interrupt handlers may
//   use them, but not code inside a kernel call (__kernel_do), a hard fault.
// - interrupts can be held off by the radio for some hundreds of microseconds.

#include <kernel/event.h>
#include <stdint.h>
#include <stdbool.h>

// from __machine_init
void nrf52_softdevice_enable(void);

// SoC events (NRF_EVT_xxx of nrf_soc.h: usb power, flash operations...) are
// given to this handler, in interrupt context
typedef void (*nrf52_soc_handler_t)(uint32_t evt_id);
void nrf52_softdevice_set_soc_handler(nrf52_soc_handler_t handler);

// set whenever the SoftDevice has events for the application (sd_ble_evt_get)
event_t *nrf52_softdevice_event(void);

#endif // NRF52_SOFTDEVICE_H
