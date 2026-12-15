// Stands in for the "nrf.h" of Nordic's MDK, which the SoftDevice headers
// include: ExOS has its own register definitions (support/nrf52/nrf52.h).
#ifndef EXOS_NRF52_SOFTDEVICE_NRF_H
#define EXOS_NRF52_SOFTDEVICE_NRF_H

#include <support/nrf52/nrf52.h>
#include <stddef.h>

#ifndef offsetof
#define offsetof(type, member) __builtin_offsetof(type, member)
#endif

// CMSIS
#ifndef __STATIC_INLINE
#define __STATIC_INLINE static inline
#endif

// names of the MDK that the SoftDevice headers use
#define SWI2_IRQn SWI2_EGU2_IRQn
#define SWI2_IRQHandler SWI2_EGU2_IRQHandler

#endif
