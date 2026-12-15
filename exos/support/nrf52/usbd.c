// usb device hal for the nRF52840 (USBD peripheral)
//
// How the peripheral works, as far as this driver is concerned:
//  - Data moves between RAM and the endpoint buffers by EasyDMA, and there is
//    a single DMA channel for all the endpoints: transfers are queued in
//    _dma_pending and started one at a time (ENDEPIN / ENDEPOUT free it).
//  - IN: STARTEPIN copies a packet to the endpoint buffer; the host has taken
//    it when EPDATA (EPDATASTATUS) or, for endpoint 0, EP0DATADONE fires.
//  - OUT: the endpoint takes a packet by itself (EPDATA / EP0DATADONE) and
//    NAKs the following ones until STARTEPOUT has copied it to RAM.
//  - Control transfers: the setup packet is read from registers (EP0SETUP),
//    an OUT data packet has to be allowed with EP0RCVOUT and the status stage
//    with EP0STATUS. SET_ADDRESS is handled by the hardware and is not passed
//    to the usb device framework.
//  - VBUS: the peripheral is enabled while VBUS is present (POWER events) and
//    the pull-up is connected once the usb regulator is ready.
//
// Workarounds for the nRF52840 errata 171, 187, 199 and 223 are applied as
// in Nordic's nrfx driver. Suspend / low power is not implemented.

#include "usbd.h"
#include "nrf52.h"
#include <support/usb/device_hal.h>
#include <kernel/panic.h>
#include <string.h>

#define EP_COUNT NRF52_USBD_EP_COUNT
#define EP0_SIZE NRF52_USBD_MAX_PACKET

typedef struct
{
	usb_io_buffer_t *Io;
	unsigned short MaxPacket;
	unsigned short Last;	// length of the packet in the endpoint buffer / in transit
	bool Enabled;
	bool Loaded;			// in: packet given to the endpoint, not taken by the host yet
							// out: packet received, not copied to ram yet
} usbd_ep_t;

static usbd_ep_t _ep_in[EP_COUNT];
static usbd_ep_t _ep_out[EP_COUNT];

static bool _connect;		// the framework wants the device on the bus
static bool _enabled;		// peripheral enabled (VBUS present)
static bool _attached;		// pull-up connected
static bool _configured;

// ep0 / setup
static usb_io_buffer_t *_setup_io;
static bool _setup_latched;				// setup received, not delivered to the framework yet
static bool _setup_in;					// direction of the data stage of the last setup
static unsigned short _setup_length;	// wLength of the last setup
static unsigned _setup_seq;				// last setup (or bus reset) seen by the hardware
static unsigned _setup_done_seq;		// last setup delivered to the framework
static unsigned _setup_cur_seq;			// setup the framework is handling
static unsigned char _ep0_buffer[EP0_SIZE] __attribute__((__aligned__(4)));

// EasyDMA channel
#define DMA_IN(n) (1UL << (n))
#define DMA_OUT(n) (1UL << (16 + (n)))
static unsigned _dma_pending;
static unsigned _dma_active;

#define USBD_INT_MASK (NRF_USBD_INT_USBRESET | NRF_USBD_INT_EP0SETUP | NRF_USBD_INT_EP0DATADONE | NRF_USBD_INT_EPDATA | \
	(0xFFUL << 2) | (0xFFUL << 12))	// + ENDEPIN0..7, ENDEPOUT0..7
#define POWER_INT_MASK (NRF_POWER_INT_USBDETECTED | NRF_POWER_INT_USBREMOVED | NRF_POWER_INT_USBPWRRDY)

// errata registers (undocumented, from the errata sheets / nrfx)
#define ERRATA_UNLOCK (*(volatile uint32_t *)0x4006EC00UL)
#define ERRATA_171_REG (*(volatile uint32_t *)0x4006EC14UL)
#define ERRATA_187_REG (*(volatile uint32_t *)0x4006ED14UL)
#define ERRATA_199_REG (*(volatile uint32_t *)0x40027C1CUL)

static void _power_update();

// VBUS detection is part of the POWER peripheral, which the SoftDevice keeps
// for itself: the events come from it (SoC events) instead of our interrupt
#ifdef EXOS_NRF52_SOFTDEVICE
#include <support/nrf52/softdevice.h>
#include <support/nrf52/softdevice/nrf.h>
#include <nrf_soc.h>
#define POWER_EVENT_IRQn SD_EVT_IRQn
#else
#define POWER_EVENT_IRQn POWER_CLOCK_IRQn
#endif

// NOTE: the hal functions run in thread mode (usb device thread); they keep
// both interrupts of the driver out while they touch its state
static unsigned _lock()
{
	unsigned state = (NVIC_ISER[POWER_EVENT_IRQn >> 5] >> (POWER_EVENT_IRQn & 31)) & 1;
	state |= ((NVIC_ISER[USBD_IRQn >> 5] >> (USBD_IRQn & 31)) & 1) << 1;
	NVIC_DisableIRQ(POWER_EVENT_IRQn);
	NVIC_DisableIRQ(USBD_IRQn);
	return state;
}

static void _unlock(unsigned state)
{
	if (state & 1) NVIC_EnableIRQ(POWER_EVENT_IRQn);
	if (state & 2) NVIC_EnableIRQ(USBD_IRQn);
}

static void _complete(usbd_ep_t *ep, usb_io_status_t status)
{
	usb_io_buffer_t *iob = ep->Io;
	if (iob != nullptr)
	{
		ep->Io = nullptr;
		iob->Status = status;
		exos_event_set(iob->Event);
	}
}

// true when the hardware got a newer setup packet (or a bus reset) than the
// one the framework is working on: whatever it asks for ep0 is void
static inline bool _ep0_stale()
{
	return _setup_cur_seq != _setup_seq;
}

// --- EasyDMA ------------------------------------------------------------------

static bool _dma_start_in(unsigned ep_num)
{
	usbd_ep_t *ep = &_ep_in[ep_num];
	usb_io_buffer_t *iob = ep->Io;
	if (iob == nullptr)
		return false;

	unsigned length = iob->Length - iob->Done;
	if (length > ep->MaxPacket) length = ep->MaxPacket;
	unsigned char *ptr = (unsigned char *)iob->Data + iob->Done;
	if (ep_num == 0)
	{
		// NOTE: EasyDMA only reads from ram; control data may come from anywhere
		memcpy(_ep0_buffer, ptr, length);
		ptr = _ep0_buffer;
	}
	ASSERT(length == 0 || (unsigned)ptr >= 0x20000000UL, KERNEL_ERROR_NOT_SUPPORTED);

	ep->Last = length;
	ep->Loaded = true;
	NRF_USBD_EPIN_PTR(ep_num) = (unsigned)ptr;
	NRF_USBD_EPIN_MAXCNT(ep_num) = length;
	ERRATA_199_REG = 0x82;
	NRF_USBD_TASKS_STARTEPIN(ep_num) = 1;
	return true;
}

static bool _dma_start_out(unsigned ep_num)
{
	usbd_ep_t *ep = &_ep_out[ep_num];
	usb_io_buffer_t *iob = ep->Io;
	if (iob == nullptr || !ep->Loaded)
		return false;

	unsigned length = NRF_USBD_SIZE_EPOUT(ep_num) & 0x7F;
	unsigned room = iob->Length - iob->Done;
	if (length > room) length = room;	// NOTE: the rest of the packet is lost

	ep->Last = length;
	NRF_USBD_EPOUT_PTR(ep_num) = (unsigned)iob->Data + iob->Done;
	NRF_USBD_EPOUT_MAXCNT(ep_num) = length;
	ERRATA_199_REG = 0x82;
	NRF_USBD_TASKS_STARTEPOUT(ep_num) = 1;
	return true;
}

static void _dma_dispatch()
{
	while (_dma_active == 0 && _dma_pending != 0)
	{
		unsigned bit = _dma_pending & -_dma_pending;	// lowest endpoint first, in before out
		unsigned index = __builtin_ctz(bit);
		_dma_pending &= ~bit;
		if (index < 16 ? _dma_start_in(index) : _dma_start_out(index - 16))
			_dma_active = bit;
	}
}

static void _dma_request(unsigned bit)
{
	_dma_pending |= bit;
	_dma_dispatch();
}

static void _dma_release()
{
	if (_enabled)
		ERRATA_199_REG = 0;
	_dma_active = 0;
}

// --- endpoints (interrupt, or thread with the interrupts locked) --------------

// the host has taken the packet that was loaded in an IN endpoint
static void _in_ack(unsigned ep_num)
{
	usbd_ep_t *ep = &_ep_in[ep_num];
	usb_io_buffer_t *iob = ep->Io;
	if (iob == nullptr || !ep->Loaded)
		return;

	ep->Loaded = false;
	iob->Done += ep->Last;

	bool more = iob->Done < iob->Length;
	if (!more && ep->Last == ep->MaxPacket)
	{
		// the transfer ended with a full packet: the host needs a zero length
		// one to know that it is over (unless it got all it asked for)
		more = (ep_num == 0) ? (iob->Done < _setup_length) :
			((iob->Flags & USB_IOF_SHORT_PACKET_END) != 0);
	}

	if (more)
	{
		iob->Status = USB_IOSTA_IN_WAIT;
		_dma_request(DMA_IN(ep_num));
	}
	else
	{
		if (ep_num == 0)
			NRF_USBD_TASKS_EP0STATUS = 1;	// let the status stage (out) go
		_complete(ep, USB_IOSTA_DONE);
	}
}

// a packet is waiting in an OUT endpoint
static void _out_received(unsigned ep_num)
{
	usbd_ep_t *ep = &_ep_out[ep_num];
	ep->Loaded = true;
	if (ep->Io != nullptr)
		_dma_request(DMA_OUT(ep_num));
}

// the packet of an OUT endpoint has been copied to ram
static void _out_end(unsigned ep_num)
{
	usbd_ep_t *ep = &_ep_out[ep_num];
	usb_io_buffer_t *iob = ep->Io;
	ep->Loaded = false;
	if (iob == nullptr)
		return;

	unsigned done = NRF_USBD_EPOUT_AMOUNT(ep_num) & 0x7F;
	if (done > ep->Last) done = ep->Last;
	iob->Done += done;

	if (done < ep->MaxPacket || iob->Done >= iob->Length)
		_complete(ep, USB_IOSTA_DONE);
	else if (ep_num == 0)
		NRF_USBD_TASKS_EP0RCVOUT = 1;	// allow the next packet of the data stage
	// NOTE: other endpoints accept the next packet by themselves
}

// stops everything that is going on; the pending io is failed
static void _reset_state()
{
	_dma_pending = 0;
	_dma_release();

	_setup_seq++;	// voids what the framework is doing with ep0
	_setup_latched = false;

	for (unsigned ep_num = 0; ep_num < EP_COUNT; ep_num++)
	{
		_complete(&_ep_in[ep_num], USB_IOSTA_ERROR);
		_complete(&_ep_out[ep_num], USB_IOSTA_ERROR);
		_ep_in[ep_num] = (usbd_ep_t) { /* all zero */ };
		_ep_out[ep_num] = (usbd_ep_t) { /* all zero */ };
	}
	_ep_in[0] = (usbd_ep_t) { .MaxPacket = EP0_SIZE, .Enabled = true };
	_ep_out[0] = (usbd_ep_t) { .MaxPacket = EP0_SIZE, .Enabled = true };

	if (_configured)
	{
		// NOTE: this is how the framework learns that the configuration is
		// gone (it stops the interfaces and starts over)
		_configured = false;
		if (_setup_io != nullptr)
		{
			_setup_io->Status = USB_IOSTA_ERROR;
			exos_event_set(_setup_io->Event);
		}
	}
}

static void _bus_reset()
{
	// NOTE: the controller has disabled all the endpoints but ep0 and is back
	// to address 0
	NRF_USBD_EPINEN = 1;
	NRF_USBD_EPOUTEN = 1;
	_reset_state();
}

static void _setup_deliver()
{
	usb_io_buffer_t *iob = _setup_io;
	if (_setup_latched && iob != nullptr && iob->Status == USB_IOSTA_OUT_WAIT)
	{
		unsigned char *data = (unsigned char *)iob->Data;
		data[0] = NRF_USBD_BMREQUESTTYPE;
		data[1] = NRF_USBD_BREQUEST;
		data[2] = NRF_USBD_WVALUEL;
		data[3] = NRF_USBD_WVALUEH;
		data[4] = NRF_USBD_WINDEXL;
		data[5] = NRF_USBD_WINDEXH;
		data[6] = NRF_USBD_WLENGTHL;
		data[7] = NRF_USBD_WLENGTHH;

		_setup_latched = false;
		_setup_done_seq = _setup_seq;
		iob->Done = 8;
		iob->Status = USB_IOSTA_DONE;
		exos_event_set(iob->Event);
	}
}

static void _setup_received()
{
	unsigned req_type = NRF_USBD_BMREQUESTTYPE & 0xFF;
	unsigned req_code = NRF_USBD_BREQUEST & 0xFF;

	_setup_seq++;
	_setup_latched = false;	// NOTE: the registers hold the new packet now
	_setup_in = (req_type & USB_REQTYPE_DIRECTION_MASK) != 0;
	_setup_length = (NRF_USBD_WLENGTHL & 0xFF) | ((NRF_USBD_WLENGTHH & 0xFF) << 8);

	// a setup packet ends the previous control transfer, wherever it was. The
	// framework may be waiting for it: let it go on (it will find out that
	// its transfer is stale)
	_dma_pending &= ~(DMA_IN(0) | DMA_OUT(0));
	_ep_in[0].Loaded = false;
	_ep_out[0].Loaded = false;
	_complete(&_ep_in[0], USB_IOSTA_DONE);
	_complete(&_ep_out[0], USB_IOSTA_DONE);

	// NOTE: the controller handles SET_ADDRESS (status stage included)
	if ((req_type & (USB_REQTYPE_MASK | USB_REQTYPE_RECIPIENT_MASK)) == (USB_REQTYPE_STANDARD | USB_REQTYPE_RECIPIENT_DEVICE) &&
		req_code == USB_REQUEST_SET_ADDRESS)
		return;

	_setup_latched = true;
	_setup_deliver();
}

void USBD_IRQHandler()
{
	if (NRF_USBD_EVENTS_USBRESET)
	{
		NRF_USBD_EVENTS_USBRESET = 0;
		// what happened before the reset does not matter anymore
		NRF_USBD_EVENTS_EP0SETUP = 0;
		NRF_USBD_EVENTS_EP0DATADONE = 0;
		NRF_USBD_EVENTS_EPDATA = 0;
		for (unsigned ep_num = 0; ep_num < EP_COUNT; ep_num++)
		{
			NRF_USBD_EVENTS_ENDEPIN(ep_num) = 0;
			NRF_USBD_EVENTS_ENDEPOUT(ep_num) = 0;
		}
		NRF_USBD_EPDATASTATUS = NRF_USBD_EPDATASTATUS;
		_bus_reset();
	}

	// end of dma transfers
	for (unsigned ep_num = 0; ep_num < EP_COUNT; ep_num++)
	{
		if (NRF_USBD_EVENTS_ENDEPIN(ep_num))
		{
			NRF_USBD_EVENTS_ENDEPIN(ep_num) = 0;
			if (_dma_active == DMA_IN(ep_num))
				_dma_release();
			// NOTE: the packet is done when the host takes it (_in_ack)
		}
		if (NRF_USBD_EVENTS_ENDEPOUT(ep_num))
		{
			NRF_USBD_EVENTS_ENDEPOUT(ep_num) = 0;
			if (_dma_active == DMA_OUT(ep_num))
			{
				_dma_release();
				_out_end(ep_num);
			}
		}
	}

	// NOTE: setup goes first; a data event that comes along with it belongs
	// to the transfer that the setup has just ended
	if (NRF_USBD_EVENTS_EP0SETUP)
	{
		NRF_USBD_EVENTS_EP0SETUP = 0;
		_setup_received();
	}

	if (NRF_USBD_EVENTS_EP0DATADONE)
	{
		NRF_USBD_EVENTS_EP0DATADONE = 0;
		if (_setup_in)
			_in_ack(0);
		else
			_out_received(0);
	}

	if (NRF_USBD_EVENTS_EPDATA)
	{
		NRF_USBD_EVENTS_EPDATA = 0;
		unsigned status = NRF_USBD_EPDATASTATUS;
		NRF_USBD_EPDATASTATUS = status;	// write 1 to clear
		for (unsigned ep_num = 1; ep_num < EP_COUNT; ep_num++)
		{
			if (status & NRF_USBD_EPDATASTATUS_EPIN(ep_num))
				_in_ack(ep_num);
			if (status & NRF_USBD_EPDATASTATUS_EPOUT(ep_num))
				_out_received(ep_num);
		}
	}

	_dma_dispatch();

	// events are cleared through the (slower) peripheral bus: read one back so
	// the interrupt line is low before returning
	(void)NRF_USBD_EVENTS_EPDATA;
}

// --- power / attach -------------------------------------------------------------

static void _errata_write(volatile uint32_t *reg, unsigned value)
{
	if (ERRATA_UNLOCK == 0)
	{
		ERRATA_UNLOCK = 0x9375;
		*reg = value;
		ERRATA_UNLOCK = 0x9375;
	}
	else *reg = value;
}

static void _enable_once()
{
	NRF_USBD_EVENTCAUSE = NRF_USBD_EVENTCAUSE_READY;	// write 1 to clear
	_errata_write(&ERRATA_187_REG, 3);		// errata 187: usb cannot be enabled
	_errata_write(&ERRATA_171_REG, 0xC0);	// errata 171: usb might not reach its active state
	NRF_USBD_ENABLE = 1;
	__ISB();
	__DSB();

	// NOTE: takes a few us; the limit is there for a chip that never says ready
	for (unsigned i = 0; i < 100000; i++)
	{
		if (NRF_USBD_EVENTCAUSE & NRF_USBD_EVENTCAUSE_READY)
			break;
	}
	NRF_USBD_EVENTCAUSE = NRF_USBD_EVENTCAUSE_READY;
	_errata_write(&ERRATA_171_REG, 0);
	_errata_write(&ERRATA_187_REG, 0);
}

static void _enable()
{
	static bool _first_enable = true;

#ifndef EXOS_NRF52_SOFTDEVICE
	// usb needs the crystal (normally started by __machine_init)
	if ((NRF_CLOCK_HFCLKSTAT & (NRF_CLOCK_HFCLKSTAT_SRC_XTAL | NRF_CLOCK_HFCLKSTAT_STATE_RUNNING)) !=
		(NRF_CLOCK_HFCLKSTAT_SRC_XTAL | NRF_CLOCK_HFCLKSTAT_STATE_RUNNING))
	{
		NRF_CLOCK_EVENTS_HFCLKSTARTED = 0;
		NRF_CLOCK_TASKS_HFCLKSTART = 1;
		while(!NRF_CLOCK_EVENTS_HFCLKSTARTED);
	}
#endif

	_enable_once();
	if (_first_enable)
	{
		// errata 223: unexpected behaviour after reset; enable it twice
		_first_enable = false;
		NRF_USBD_ENABLE = 0;
		__ISB();
		__DSB();
		_enable_once();
	}
	_enabled = true;
}

static void _attach()
{
	_reset_state();

	NRF_USBD_INTENCLR = 0xFFFFFFFFUL;
	NRF_USBD_SHORTS = 0;
	NRF_USBD_EPINEN = 1;
	NRF_USBD_EPOUTEN = 1;
	NRF_USBD_EVENTS_USBRESET = 0;
	NRF_USBD_EVENTS_EP0SETUP = 0;
	NRF_USBD_EVENTS_EP0DATADONE = 0;
	NRF_USBD_EVENTS_EPDATA = 0;
	for (unsigned ep_num = 0; ep_num < EP_COUNT; ep_num++)
	{
		NRF_USBD_EVENTS_ENDEPIN(ep_num) = 0;
		NRF_USBD_EVENTS_ENDEPOUT(ep_num) = 0;
	}
	NRF_USBD_INTENSET = USBD_INT_MASK;

	NRF_USBD_USBPULLUP = 1;	// the host sees the device now
	_attached = true;
}

static void _disable()
{
	NRF_USBD_USBPULLUP = 0;
	NRF_USBD_INTENCLR = 0xFFFFFFFFUL;
	_attached = false;
	_reset_state();

	NRF_USBD_ENABLE = 0;
	__ISB();
	__DSB();
	_enabled = false;
}

// follows the state of VBUS and of the usb regulator
static void _power_update()
{
#ifdef EXOS_NRF52_SOFTDEVICE
	uint32_t status = 0;
	sd_power_usbregstatus_get(&status);
#else
	unsigned status = NRF_POWER_USBREGSTATUS;
#endif
	if (_connect && (status & NRF_POWER_USBREGSTATUS_VBUSDETECT))
	{
		if (!_enabled)
			_enable();
		if (!_attached && (status & NRF_POWER_USBREGSTATUS_OUTPUTRDY))
			_attach();
	}
	else if (_enabled)
	{
		_disable();
	}
}

#ifdef EXOS_NRF52_SOFTDEVICE

static void _soc_event(uint32_t evt_id)
{
	// NOTE: the events only wake us up; the state is in USBREGSTATUS
	if (evt_id == NRF_EVT_POWER_USB_DETECTED || evt_id == NRF_EVT_POWER_USB_REMOVED ||
		evt_id == NRF_EVT_POWER_USB_POWER_READY)
		_power_update();
}

static void _power_events_init()
{
	nrf52_softdevice_set_soc_handler(_soc_event);
	sd_power_usbdetected_enable(1);
	sd_power_usbremoved_enable(1);
	sd_power_usbpwrrdy_enable(1);
}

#else

static void _power_events_init()
{
	NVIC_DisableIRQ(POWER_CLOCK_IRQn);
	NRF_POWER_INTENCLR = POWER_INT_MASK;
	NRF_POWER_EVENTS_USBDETECTED = 0;
	NRF_POWER_EVENTS_USBREMOVED = 0;
	NRF_POWER_EVENTS_USBPWRRDY = 0;
	NRF_POWER_INTENSET = POWER_INT_MASK;
	NVIC_ClearPendingIRQ(POWER_CLOCK_IRQn);
	NVIC_EnableIRQ(POWER_CLOCK_IRQn);
}

void POWER_CLOCK_IRQHandler()
{
	// NOTE: the events only wake us up; the state is in USBREGSTATUS
	NRF_POWER_EVENTS_USBDETECTED = 0;
	NRF_POWER_EVENTS_USBREMOVED = 0;
	NRF_POWER_EVENTS_USBPWRRDY = 0;
	(void)NRF_POWER_EVENTS_USBPWRRDY;

	_power_update();
}

#endif

// --- hal -----------------------------------------------------------------------

void hal_usbd_initialize()
{
	NVIC_DisableIRQ(USBD_IRQn);

	// NOTE: a bootloader may have left the peripheral enabled
	NRF_USBD_USBPULLUP = 0;
	NRF_USBD_INTENCLR = 0xFFFFFFFFUL;
	NRF_USBD_ENABLE = 0;
	__ISB();
	__DSB();

	_connect = _enabled = _attached = _configured = false;
	_setup_io = nullptr;
	_reset_state();

	NVIC_ClearPendingIRQ(USBD_IRQn);
	NVIC_EnableIRQ(USBD_IRQn);
	_power_events_init();
}

void hal_usbd_connect(bool connect)
{
	// NOTE: the pull-up is connected when (and while) VBUS is present
	unsigned state = _lock();
	_connect = connect;
	_power_update();
	_unlock(state);
}

bool hal_usbd_is_connected()
{
	return _attached;
}

bool hal_usbd_disconnected()
{
	return true;	// keep the device service running, wait for the next connection
}

void hal_usbd_suspend()
{
	// not implemented
}

void hal_usbd_resume()
{
	// not implemented
}

void hal_usbd_set_address(unsigned char addr)
{
	// nothing: the controller handles SET_ADDRESS
}

void hal_usbd_set_address_early(unsigned char addr)
{
	// nothing: the controller handles SET_ADDRESS
}

void hal_usbd_configure(bool configure)
{
	unsigned state = _lock();
	if (configure)
	{
		_configured = true;
	}
	else
	{
		_configured = false;
		_dma_pending &= (DMA_IN(0) | DMA_OUT(0));
		for (unsigned ep_num = 1; ep_num < EP_COUNT; ep_num++)
		{
			_complete(&_ep_in[ep_num], USB_IOSTA_ERROR);
			_complete(&_ep_out[ep_num], USB_IOSTA_ERROR);
			_ep_in[ep_num] = (usbd_ep_t) { /* all zero */ };
			_ep_out[ep_num] = (usbd_ep_t) { /* all zero */ };
		}
		if (_enabled)
		{
			NRF_USBD_EPINEN = 1;
			NRF_USBD_EPOUTEN = 1;
		}
	}
	_unlock(state);
}

// clears the stall and sets the data toggle of an endpoint (usb address) to DATA0
static void _reset_ep(unsigned ep_addr)
{
	NRF_USBD_EPSTALL = ep_addr;	// unstall
	NRF_USBD_DTOGGLE = ep_addr;	// select the endpoint first (as nrfx does)
	NRF_USBD_DTOGGLE = ep_addr | NRF_USBD_DTOGGLE_DATA0;
	(void)NRF_USBD_DTOGGLE;
}

void hal_usbd_enable_out_ep(unsigned ep_num, usb_transfer_type_t tt, unsigned max_packet_size)
{
	ASSERT(ep_num != 0 && ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	ASSERT(tt == USB_TT_BULK || tt == USB_TT_INTERRUPT, KERNEL_ERROR_NOT_SUPPORTED);
	ASSERT(max_packet_size != 0 && max_packet_size <= NRF52_USBD_MAX_PACKET, KERNEL_ERROR_NOT_SUPPORTED);

	unsigned state = _lock();
	if (_attached)
	{
		_ep_out[ep_num] = (usbd_ep_t) { .MaxPacket = max_packet_size, .Enabled = true };
		NRF_USBD_EPOUTEN |= 1UL << ep_num;
		NRF_USBD_SIZE_EPOUT(ep_num) = 0;	// NOTE: any write lets the endpoint accept data
		_reset_ep(ep_num);
	}
	_unlock(state);
}

void hal_usbd_enable_in_ep(unsigned ep_num, usb_transfer_type_t tt, unsigned max_packet_size)
{
	ASSERT(ep_num != 0 && ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	ASSERT(tt == USB_TT_BULK || tt == USB_TT_INTERRUPT, KERNEL_ERROR_NOT_SUPPORTED);
	ASSERT(max_packet_size != 0 && max_packet_size <= NRF52_USBD_MAX_PACKET, KERNEL_ERROR_NOT_SUPPORTED);

	unsigned state = _lock();
	if (_attached)
	{
		_ep_in[ep_num] = (usbd_ep_t) { .MaxPacket = max_packet_size, .Enabled = true };
		NRF_USBD_EPINEN |= 1UL << ep_num;
		_reset_ep(USB_REQ_INDEX_EP_INPUT | ep_num);
	}
	_unlock(state);
}

void hal_usbd_prepare_setup_ep(usb_io_buffer_t *iob)
{
	ASSERT(iob != nullptr, KERNEL_ERROR_NULL_POINTER);
	ASSERT(iob->Event != nullptr && iob->Data != nullptr, KERNEL_ERROR_NULL_POINTER);

	// NOTE: called before connecting, and then as soon as the framework has
	// taken a setup packet, before it goes on with the data or status stages
	unsigned state = _lock();
	iob->Done = 0;
	iob->Status = USB_IOSTA_OUT_WAIT;
	_setup_io = iob;
	_setup_cur_seq = _setup_done_seq;
	_setup_deliver();	// a setup packet that came meanwhile
	_unlock(state);
}

void hal_usbd_prepare_out_ep(unsigned ep_num, usb_io_buffer_t *iob)
{
	ASSERT(ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	ASSERT(iob != nullptr, KERNEL_ERROR_NULL_POINTER);
	ASSERT(iob->Event != nullptr, KERNEL_ERROR_NULL_POINTER);

	unsigned state = _lock();
	usbd_ep_t *ep = &_ep_out[ep_num];
	iob->Done = 0;
	iob->Status = USB_IOSTA_OUT_WAIT;
	if (!_attached || !ep->Enabled)
	{
		iob->Status = USB_IOSTA_ERROR;
		exos_event_set(iob->Event);
	}
	else if (ep_num == 0)
	{
		if (_ep0_stale() || _setup_in)
		{
			// NOTE: nothing to receive; a new setup packet is waiting
			iob->Status = USB_IOSTA_DONE;
			exos_event_set(iob->Event);
		}
		else
		{
			// data stage (out)
			ep->Io = iob;
			ep->Loaded = false;
			NRF_USBD_TASKS_EP0RCVOUT = 1;
		}
	}
	else
	{
		ep->Io = iob;
		if (ep->Loaded)
			_dma_request(DMA_OUT(ep_num));
	}
	_unlock(state);
}

void hal_usbd_prepare_in_ep(unsigned ep_num, usb_io_buffer_t *iob)
{
	ASSERT(ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);
	ASSERT(iob != nullptr, KERNEL_ERROR_NULL_POINTER);
	ASSERT(iob->Event != nullptr, KERNEL_ERROR_NULL_POINTER);

	unsigned state = _lock();
	usbd_ep_t *ep = &_ep_in[ep_num];
	iob->Done = 0;
	iob->Status = USB_IOSTA_IN_WAIT;
	if (!_attached || !ep->Enabled)
	{
		iob->Status = USB_IOSTA_ERROR;
		exos_event_set(iob->Event);
	}
	else if (ep_num == 0)
	{
		if (_ep0_stale())
		{
			// NOTE: nobody is waiting for this; a new setup packet is waiting
			iob->Status = USB_IOSTA_DONE;
			exos_event_set(iob->Event);
		}
		else if (!_setup_in || _setup_length == 0)
		{
			// status stage (in). NOTE: there is no event for its completion
			NRF_USBD_TASKS_EP0STATUS = 1;
			iob->Status = USB_IOSTA_DONE;
			exos_event_set(iob->Event);
		}
		else
		{
			// data stage (in)
			ep->Io = iob;
			ep->Loaded = false;
			_dma_request(DMA_IN(0));
		}
	}
	else if (ep->Io != nullptr && ep->Loaded)
	{
		// NOTE: replaces a transfer that has a packet on its way; the new one
		// starts when the host takes that packet
		ep->Io->Status = USB_IOSTA_UNKNOWN;
		ep->Io = iob;
		ep->Last = 0;
	}
	else
	{
		if (ep->Io != nullptr)
			ep->Io->Status = USB_IOSTA_UNKNOWN;
		ep->Io = iob;
		ep->Loaded = false;
		_dma_request(DMA_IN(ep_num));
	}
	_unlock(state);
}

void hal_usbd_stall_out_ep(unsigned ep_num, bool stall)
{
	ASSERT(ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);

	unsigned state = _lock();
	if (!_attached)
	{
		// nothing
	}
	else if (ep_num == 0)
	{
		// NOTE: the stall of ep0 is cleared by the next setup packet
		if (stall && !_ep0_stale())
			NRF_USBD_TASKS_EP0STALL = 1;
	}
	else if (stall)
	{
		NRF_USBD_EPSTALL = NRF_USBD_EPSTALL_STALL | ep_num;
	}
	else
	{
		usbd_ep_t *ep = &_ep_out[ep_num];
		_dma_pending &= ~DMA_OUT(ep_num);
		ep->Loaded = false;
		if (ep->Io != nullptr)
			ep->Io->Done = 0;
		NRF_USBD_SIZE_EPOUT(ep_num) = 0;	// accept data again
		_reset_ep(ep_num);
	}
	_unlock(state);
}

void hal_usbd_stall_in_ep(unsigned ep_num, bool stall)
{
	ASSERT(ep_num < EP_COUNT, KERNEL_ERROR_KERNEL_PANIC);

	unsigned state = _lock();
	if (!_attached)
	{
		// nothing
	}
	else if (ep_num == 0)
	{
		if (stall && !_ep0_stale())
			NRF_USBD_TASKS_EP0STALL = 1;
	}
	else if (stall)
	{
		NRF_USBD_EPSTALL = NRF_USBD_EPSTALL_STALL | USB_REQ_INDEX_EP_INPUT | ep_num;
	}
	else
	{
		usbd_ep_t *ep = &_ep_in[ep_num];
		_reset_ep(USB_REQ_INDEX_EP_INPUT | ep_num);
		if (ep->Io != nullptr)
		{
			// send the pending transfer again, from the start
			ep->Io->Done = 0;
			ep->Io->Status = USB_IOSTA_IN_WAIT;
			ep->Loaded = false;
			_dma_request(DMA_IN(ep_num));
		}
	}
	_unlock(state);
}

bool hal_usbd_is_halted(unsigned ep_num)
{
	// NOTE: ep_num is an endpoint address here (bit 7 set for an in endpoint)
	unsigned index = ep_num & 0xF;
	if (index >= EP_COUNT || !_enabled)
		return false;

	return (ep_num & USB_REQ_INDEX_EP_INPUT) ?
		(NRF_USBD_HALTED_EPIN(index) & 1) != 0 : (NRF_USBD_HALTED_EPOUT(index) & 1) != 0;
}
