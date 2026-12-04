#ifndef NRF52_GPIO_H
#define NRF52_GPIO_H

#include "nrf52.h"

// Pin numbers for the hal_gpio_* calls: port in bit 5, pin in bits 0..4 (the
// same encoding the PSEL registers use)
#define NRF_PIN(port, pin) (((port) << 5) | (pin))
#define P0(pin) NRF_PIN(0, pin)
#define P1(pin) NRF_PIN(1, pin)

#define NRF_PIN_NONE 0xFFFFFFFFU

// raw pin configuration (PIN_CNF value, see NRF_GPIO_PIN_CNF_xxx)
void gpio_pin_config(unsigned pin, unsigned cnf);

#endif // NRF52_GPIO_H
