# Nordic SoftDevice headers

`s140_7.3.0/include` holds the API headers of Nordic Semiconductor's SoftDevice
S140 version 7.3.0 (the Bluetooth LE stack for the nRF52840), unmodified, as
distributed with the [Adafruit nRF52 bootloader](https://github.com/adafruit/Adafruit_nRF52_Bootloader)
(`lib/softdevice/s140_nrf52_7.3.0`). They are under Nordic's licence, see
`s140_7.3.0/LICENSE.txt`: among other conditions, they may only be used with a
Nordic Semiconductor integrated circuit.

The SoftDevice binary is not here. A firmware built with
`EXOS_NRF52_SOFTDEVICE` expects it in flash at 0x1000, where the boards that
ship with a UF2 bootloader have it.

`nrf.h` is ours: it stands in for the header of Nordic's MDK that these
headers include.
