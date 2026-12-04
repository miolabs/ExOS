#ifndef NRF52_USBD_H
#define NRF52_USBD_H

// usb device controller of the nRF52840 (USBD), the hardware layer behind
// <support/usb/device_hal.h>. Start it through the usb device framework:
// usb_device_start() in <usb/device.h>.
//
// Endpoints: 0 (control, 64 bytes) and 1..7 bulk or interrupt, in each
// direction, up to 64 bytes per packet. Isochronous is not supported.
//
// The driver owns the USBD interrupt and, for the VBUS detection, the
// POWER_CLOCK interrupt.

#define NRF52_USBD_EP_COUNT 8
#define NRF52_USBD_MAX_PACKET 64

#endif // NRF52_USBD_H
