// usb console for the Seeed Studio XIAO nRF52840
//
// Built when stdout is /dev/usbcdc0 (see board.cmake): the usb device is
// started at kernel init with a single function, a CDC-ACM serial port, which
// the POSIX stdio layer then opens as stdout.
//
// An application with a usb device of its own is built with the uart console
// (-DEXOS_STDOUT=/dev/uart0/115200), provides usb_device_add_configurations()
// and calls usb_device_start().

#include "board.h"
#include <usb/configuration.h>
#include <usb/device.h>
#include <support/usb/device/cdc_acm.h>
#include <support/services/init.h>

// NOTE: before EXOS_INIT_POSIX, where stdout is opened
static void _start();
EXOS_INITIALIZER(_init, EXOS_INIT_IO_DRIVER, _start);

static unsigned _fill_conf_desc(unsigned conf_index, usb_configuration_descriptor_t *conf_desc, unsigned buffer_size);

static usb_device_configuration_t _conf;
static const usb_device_configuration_driver_t _conf_driver = {
	.FillConfigurationDescriptor = _fill_conf_desc };
static usb_device_interface_t _serial_if;

void usb_device_add_configurations()
{
	usb_device_config_create(&_conf, 1, &_conf_driver);

	// NOTE: registers /dev/usbcdc0
	usb_device_interface_create(&_serial_if, __usb_cdc_acm_device_driver);
	usb_device_config_add_interface(&_conf, &_serial_if, nullptr);

	usb_device_config_register(&_conf);
}

static unsigned _fill_conf_desc(unsigned conf_index, usb_configuration_descriptor_t *conf_desc, unsigned buffer_size)
{
	if (buffer_size < sizeof(usb_configuration_descriptor_t) || conf_index != 0)
		return 0;

	conf_desc->Attributes = 0;	// bus powered (the framework sets the mandatory bit)
	conf_desc->MaxPower = USB_CONFIG_POWER(100);	// mA
	return sizeof(usb_configuration_descriptor_t);
}

static void _start()
{
	usb_device_start();
}

// "1200 baud touch": a host that sets the port to 1200 baud and closes it asks
// for the bootloader, as on Arduino / Adafruit boards. It lets the flash tool
// (cmake/tools/uf2_flash.py) do without the double tap on the reset button.
void usb_cdc_acm_hook_line_state(cdc_acm_context_t *acm, bool dtr, bool rts)
{
	if (!dtr && USB32TOH(acm->LineCoding.DTERate) == 1200)
		board_enter_bootloader();
}
