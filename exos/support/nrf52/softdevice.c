// Nordic SoftDevice under ExOS, see softdevice.h

#include "softdevice.h"
#include <support/nrf52/softdevice/nrf.h>
#include <nrf_sdm.h>
#include <nrf_soc.h>
#include <nrf_mbr.h>
#include <nrf_error.h>
#include <kernel/panic.h>

extern const void *_vectors[];

static event_t _event;
static nrf52_soc_handler_t _soc_handler;

static void _fault_handler(uint32_t id, uint32_t pc, uint32_t info)
{
	// SoftDevice assert, or the firmware touched its memory / peripherals
	kernel_panic(KERNEL_ERROR_UNKNOWN);
}

// NOTE: not an ASSERT, nothing works without the SoftDevice in a release build either
static void _check(uint32_t error)
{
	if (error != NRF_SUCCESS)
		kernel_panic(KERNEL_ERROR_NO_HARDWARE_RESOURCES);
}

void nrf52_softdevice_enable(void)
{
	exos_event_create(&_event, EXOS_EVENTF_AUTORESET);

	// Interrupts arrive at the MBR (vector table at 0), that forwards them to
	// the SoftDevice, that forwards them to us. A bootloader may have left the
	// chain pointing somewhere else (to itself), so set both links.
	sd_mbr_command_t command = { .command = SD_MBR_COMMAND_IRQ_FORWARD_ADDRESS_SET,
		.params.irq_forward_address_set.address = MBR_SIZE };
	_check(sd_mbr_command(&command));
	_check(sd_softdevice_vector_table_base_set((uint32_t)_vectors));

#ifdef NRF52_NO_LFXO
	static const nrf_clock_lf_cfg_t clock = { .source = NRF_CLOCK_LF_SRC_RC,
		.rc_ctiv = 16, .rc_temp_ctiv = 2, .accuracy = NRF_CLOCK_LF_ACCURACY_500_PPM };
#else
	static const nrf_clock_lf_cfg_t clock = { .source = NRF_CLOCK_LF_SRC_XTAL,
		.accuracy = NRF_CLOCK_LF_ACCURACY_20_PPM };
#endif
	_check(sd_softdevice_enable(&clock, _fault_handler));

#ifndef NRF52_NO_HFXO
	// the SoftDevice runs the crystal only around radio events; the uart and
	// usb need it all the time
	_check(sd_clock_hfclk_request());
	uint32_t running = 0;
	while (!running)
		sd_clock_hfclk_is_running(&running);
#endif

	NVIC_SetPriority(SD_EVT_IRQn, 0xFF);
	NVIC_ClearPendingIRQ(SD_EVT_IRQn);
	NVIC_EnableIRQ(SD_EVT_IRQn);
}

void nrf52_softdevice_set_soc_handler(nrf52_soc_handler_t handler)
{
	_soc_handler = handler;
}

event_t *nrf52_softdevice_event(void)
{
	return &_event;
}

void SD_EVT_IRQHandler()
{
	uint32_t evt_id;
	while (sd_evt_get(&evt_id) == NRF_SUCCESS)
	{
		nrf52_soc_handler_t handler = _soc_handler;
		if (handler != NULL)
			handler(evt_id);
	}

	// NOTE: protocol (ble) events are fetched by a thread, sd_ble_evt_get()
	exos_event_set(&_event);
}
