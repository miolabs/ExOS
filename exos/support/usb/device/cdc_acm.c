// usb device function: CDC-ACM virtual serial port (/dev/usbcdc<n>)

#include "cdc_acm.h"
#include <kernel/memory.h>
#include <kernel/thread.h>
#include <kernel/panic.h>
#include <kernel/verbose.h>
#include <string.h>
#include <stdio.h>

#ifdef CDC_ACM_DEBUG
#define _verbose(level, ...) verbose(level, "cdc-acm", __VA_ARGS__)
#else
#define _verbose(level, ...) { /* nothing */ }
#endif

// NOTE: data is sent in short packets, so each one ends its usb transfer and
// the host hands it to the application at once (no zero length packets needed)
#define TX_PACKET_LENGTH (CDC_ACM_MAX_PACKET_LENGTH - 1)

// communication (control) interface
static bool _init(usb_device_interface_t *iface, const void *instance_data);
static unsigned _fill_ia_desc(usb_device_interface_t *iface, usb_interface_association_descriptor_t *iad, unsigned buffer_size);
static unsigned _fill_if_desc(usb_device_interface_t *iface, usb_interface_descriptor_t *if_desc, unsigned buffer_size);
static unsigned _fill_class_desc(usb_device_interface_t *iface, usb_descriptor_header_t *class_desc, unsigned buffer_size);
static unsigned _fill_ep_desc(usb_device_interface_t *iface, unsigned ep_index, usb_endpoint_descriptor_t *ep_desc, unsigned buffer_size);
static bool _start(usb_device_interface_t *iface, unsigned char alternate_setting, dispatcher_context_t *context);
static void _stop(usb_device_interface_t *iface);
static bool _class_request(usb_device_interface_t *iface, usb_request_t *req, void **pdata, unsigned *plength);

static const usb_device_interface_driver_t _driver = { .Initialize = _init,
	.FillInterfaceAssociationDescriptor = _fill_ia_desc,
	.FillInterfaceDescriptor = _fill_if_desc,
	.FillClassDescriptor = _fill_class_desc,
	.FillEndpointDescriptor = _fill_ep_desc,
	.Start = _start, .Stop = _stop,
	.ClassRequest = _class_request };
const usb_device_interface_driver_t *__usb_cdc_acm_device_driver = &_driver;

// data interface
static bool _init_data(usb_device_interface_t *iface, const void *instance_data);
static unsigned _fill_if_desc_data(usb_device_interface_t *iface, usb_interface_descriptor_t *if_desc, unsigned buffer_size);
static unsigned _fill_ep_desc_data(usb_device_interface_t *iface, unsigned ep_index, usb_endpoint_descriptor_t *ep_desc, unsigned buffer_size);
static bool _start_data(usb_device_interface_t *iface, unsigned char alternate_setting, dispatcher_context_t *context);
static void _stop_data(usb_device_interface_t *iface);

static const usb_device_interface_driver_t _data_driver = { .Initialize = _init_data,
	.FillInterfaceDescriptor = _fill_if_desc_data,
	.FillEndpointDescriptor = _fill_ep_desc_data,
	.Start = _start_data, .Stop = _stop_data };

// io device
static io_error_t _open(io_entry_t *io, const char *path, io_flags_t flags);
static void _close(io_entry_t *io);
static int _read(io_entry_t *io, unsigned char *buffer, unsigned length);
static int _write(io_entry_t *io, const unsigned char *buffer, unsigned length);

static const io_driver_t _io_driver = {
	.Open = _open, .Close = _close,
	.Read = _read, .Write = _write };

static unsigned _device_count = 0;

static inline unsigned _int_ep(cdc_acm_context_t *acm)
{
	return CDC_ACM_INT_EP + (acm->Unit << 1);
}

static inline unsigned _bulk_ep(cdc_acm_context_t *acm)
{
	return CDC_ACM_BULK_EP + (acm->Unit << 1);
}

__weak void usb_cdc_acm_hook_line_state(cdc_acm_context_t *acm, bool dtr, bool rts)
{
	// nothing
}

// usb driver: communication interface --------------------

static bool _init(usb_device_interface_t *iface, const void *instance_data)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)exos_mem_alloc(sizeof(cdc_acm_context_t), EXOS_MEMF_CLEAR);
	if (acm == nullptr)
	{
		_verbose(VERBOSE_ERROR, "not enough memory!");
		return false;
	}

	usb_device_config_add_string(&iface->Name, "CDC-ACM serial port");

	acm->Interface = iface;
	iface->DriverContext = acm;
	acm->Unit = _device_count++;
	acm->LineCoding = (usb_cdc_line_coding_t) { .DTERate = HTOUSB32(115200), .DataBits = 8 };

	exos_mutex_create(&acm->Lock);
	exos_event_create(&acm->TxEvent, EXOS_EVENTF_AUTORESET);
	exos_event_create(&acm->RxEvent, EXOS_EVENTF_AUTORESET);

	sprintf(acm->DeviceName, "usbcdc%d", acm->Unit);
	exos_io_add_device(&acm->DeviceNode, acm->DeviceName, &_io_driver, acm);

	usb_device_interface_create(&acm->DataInterface, &_data_driver);
	usb_device_config_add_interface(iface->Configuration, &acm->DataInterface, acm);
	return true;
}

static unsigned _fill_ia_desc(usb_device_interface_t *iface, usb_interface_association_descriptor_t *iad, unsigned buffer_size)
{
	ASSERT(buffer_size >= sizeof(usb_interface_association_descriptor_t), KERNEL_ERROR_KERNEL_PANIC);
	iad->Header = (usb_descriptor_header_t) { .Length = sizeof(usb_interface_association_descriptor_t),
		.DescriptorType = USB_DESCRIPTOR_TYPE_INTERFACE_ASSOCIATION };
	iad->FirstInterface = iface->Index;
	iad->InterfaceCount = 2;
	iad->FunctionClass = USB_CLASS_COMM;
	iad->FunctionSubclass = USB_CDC_SUBCLASS_ACM;
	iad->FunctionProtocol = USB_CDC_PROTOCOL_NONE;
	iad->FunctionNameIndex = iface->Name.Index;
	return iad->Header.Length;
}

static unsigned _fill_if_desc(usb_device_interface_t *iface, usb_interface_descriptor_t *if_desc, unsigned buffer_size)
{
	ASSERT(buffer_size >= sizeof(usb_interface_descriptor_t), KERNEL_ERROR_KERNEL_PANIC);

	if_desc->NumEndpoints = 1;
	if_desc->InterfaceClass = USB_CLASS_COMM;
	if_desc->InterfaceSubClass = USB_CDC_SUBCLASS_ACM;
	if_desc->Protocol = USB_CDC_PROTOCOL_NONE;	// NOTE: no AT commands (modem managers leave it alone)
	if_desc->InterfaceNameIndex = iface->Name.Index;
	return sizeof(usb_interface_descriptor_t);
}

static unsigned _fill_class_desc(usb_device_interface_t *iface, usb_descriptor_header_t *class_desc, unsigned buffer_size)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);

	const unsigned char cs_interface = USB_REQTYPE_CLASS | USB_DESCRIPTOR_TYPE_INTERFACE;
	void *ptr = (void *)class_desc;
	unsigned size = 0;
	ASSERT(buffer_size >= sizeof(usb_cdc_func_header_descriptor_t) + sizeof(usb_cdc_call_management_descriptor_t) +
		sizeof(usb_cdc_acm_functional_descriptor_t) + sizeof(usb_cdc_union_functional_descriptor_t) + 1, KERNEL_ERROR_KERNEL_PANIC);

	usb_cdc_func_header_descriptor_t *fhdr = (usb_cdc_func_header_descriptor_t *)(ptr + size);
	fhdr->Header = (usb_descriptor_header_t) { .Length = sizeof(usb_cdc_func_header_descriptor_t),
		.DescriptorType = cs_interface };
	fhdr->DescriptorSubtype = USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_HEADER;
	fhdr->CDC = HTOUSB16(0x0120);	// CDC 1.2
	size += fhdr->Header.Length;

	usb_cdc_call_management_descriptor_t *cm = (usb_cdc_call_management_descriptor_t *)(ptr + size);
	cm->Header = (usb_descriptor_header_t) { .Length = sizeof(usb_cdc_call_management_descriptor_t),
		.DescriptorType = cs_interface };
	cm->DescriptorSubtype = USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_CALL_MANAGEMENT;
	cm->Capabilities = 0;	// no call management
	cm->DataInterface = acm->DataInterface.Index;
	size += cm->Header.Length;

	usb_cdc_acm_functional_descriptor_t *acmf = (usb_cdc_acm_functional_descriptor_t *)(ptr + size);
	acmf->Header = (usb_descriptor_header_t) { .Length = sizeof(usb_cdc_acm_functional_descriptor_t),
		.DescriptorType = cs_interface };
	acmf->DescriptorSubtype = USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_ACM;
	acmf->Capabilities = USB_CDC_ACM_CAPSF_LINE_CODING;
	size += acmf->Header.Length;

	usb_cdc_union_functional_descriptor_t *ufd = (usb_cdc_union_functional_descriptor_t *)(ptr + size);
	ufd->Header = (usb_descriptor_header_t) { .Length = sizeof(usb_cdc_union_functional_descriptor_t) + 1,
		.DescriptorType = cs_interface };
	ufd->DescriptorSubtype = USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_UFD;
	ufd->ControlInterface = iface->Index;
	ufd->SubordinateInterface[0] = acm->DataInterface.Index;
	size += ufd->Header.Length;

	return size;
}

static unsigned _fill_ep_desc(usb_device_interface_t *iface, unsigned ep_index, usb_endpoint_descriptor_t *ep_desc, unsigned buffer_size)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);
	ASSERT(buffer_size >= sizeof(usb_endpoint_descriptor_t), KERNEL_ERROR_KERNEL_PANIC);

	switch(ep_index)
	{
		case 0:	// notification (in) ep. NOTE: nothing is ever sent through it
			ep_desc->Address = USB_REQ_INDEX_EP_INPUT | _int_ep(acm);
			ep_desc->Attributes = USB_TT_INTERRUPT;
			ep_desc->MaxPacketSize = HTOUSB16(CDC_ACM_NOTIFY_PACKET_LENGTH);
			ep_desc->Interval = 16;	// ms
			return sizeof(usb_endpoint_descriptor_t);
	}
	return 0;
}

static bool _start(usb_device_interface_t *iface, unsigned char alternate_setting, dispatcher_context_t *context)
{
	// NOTE: the work is done by the data interface
	_verbose(VERBOSE_COMMENT, "[%d] USB start comm if -------", iface->Index);
	return true;
}

static void _stop(usb_device_interface_t *iface)
{
	_verbose(VERBOSE_COMMENT, "[%d] USB stop comm if -------", iface->Index);
}

// lets go a thread that is waiting for room in the output buffer
static void _release_writers(cdc_acm_context_t *acm)
{
	exos_mutex_lock(&acm->Lock);
	if (acm->Entry != nullptr)
		exos_event_set(&acm->Entry->OutputEvent);
	exos_mutex_unlock(&acm->Lock);
}

static bool _class_request(usb_device_interface_t *iface, usb_request_t *req, void **pdata, unsigned *plength)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);

	bool dtr, rts;
	switch(req->RequestCode)
	{
		case USB_CDC_ACM_REQUEST_SET_LINE_CODING:
			// NOTE: there is no uart behind, the values are only kept for the host to read back
			if (*plength >= sizeof(usb_cdc_line_coding_t))
				memcpy(&acm->LineCoding, *pdata, sizeof(usb_cdc_line_coding_t));
			return true;
		case USB_CDC_ACM_REQUEST_GET_LINE_CODING:
			*pdata = &acm->LineCoding;
			*plength = sizeof(usb_cdc_line_coding_t);
			return true;
		case USB_CDC_ACM_REQUEST_SET_CONTROL_LINE_STATE:
			dtr = (req->Value & USB_CDC_ACM_LINE_STATE_DTR) != 0;
			rts = (req->Value & USB_CDC_ACM_LINE_STATE_RTS) != 0;
			_verbose(VERBOSE_DEBUG, "[%d] dtr=%d rts=%d", iface->Index, dtr, rts);
			acm->Dtr = dtr;
			if (dtr)
				exos_event_set(&acm->TxEvent);	// send what was written meanwhile
			else
				_release_writers(acm);
			usb_cdc_acm_hook_line_state(acm, dtr, rts);
			return true;
		case USB_CDC_ACM_REQUEST_SEND_BREAK:
			return true;
	}
	return false;
}

// usb driver: data interface --------------------

static bool _init_data(usb_device_interface_t *iface, const void *instance_data)
{
	ASSERT(instance_data != nullptr, KERNEL_ERROR_NULL_POINTER);
	iface->DriverContext = (void *)instance_data;
	return true;
}

static unsigned _fill_if_desc_data(usb_device_interface_t *iface, usb_interface_descriptor_t *if_desc, unsigned buffer_size)
{
	ASSERT(buffer_size >= sizeof(usb_interface_descriptor_t), KERNEL_ERROR_KERNEL_PANIC);

	if_desc->NumEndpoints = 2;
	if_desc->InterfaceClass = USB_CLASS_DATA;
	if_desc->InterfaceSubClass = 0;
	if_desc->Protocol = USB_DATA_PROTOCOL_NONE;
	if_desc->InterfaceNameIndex = 0;
	return sizeof(usb_interface_descriptor_t);
}

static unsigned _fill_ep_desc_data(usb_device_interface_t *iface, unsigned ep_index, usb_endpoint_descriptor_t *ep_desc, unsigned buffer_size)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);
	ASSERT(buffer_size >= sizeof(usb_endpoint_descriptor_t), KERNEL_ERROR_KERNEL_PANIC);

	switch(ep_index)
	{
		case 0:	// tx (in) ep
			ep_desc->Address = USB_REQ_INDEX_EP_INPUT | _bulk_ep(acm);
			ep_desc->Attributes = USB_TT_BULK;
			ep_desc->MaxPacketSize = HTOUSB16(CDC_ACM_MAX_PACKET_LENGTH);
			ep_desc->Interval = 0;
			return sizeof(usb_endpoint_descriptor_t);
		case 1:	// rx (out) ep
			ep_desc->Address = _bulk_ep(acm);
			ep_desc->Attributes = USB_TT_BULK;
			ep_desc->MaxPacketSize = HTOUSB16(CDC_ACM_MAX_PACKET_LENGTH);
			ep_desc->Interval = 0;
			return sizeof(usb_endpoint_descriptor_t);
	}
	return 0;
}

static void _tx_dispatch(dispatcher_context_t *context, dispatcher_t *dispatcher)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)dispatcher->CallbackState;
	unsigned timeout = EXOS_TIMEOUT_NEVER;

	usb_io_status_t sta = acm->TxIo.Status;
	if (sta == USB_IOSTA_IN_WAIT || sta == USB_IOSTA_IN_COMPLETE)
	{
		// a packet is waiting for the host to take it
		if (dispatcher->State == DISPATCHER_TIMEOUT)
		{
			// NOTE: the port is open on the host but nobody reads it; stop
			// holding the writers until it moves again
			acm->TxStalled = true;
			_release_writers(acm);
		}
		else if (!acm->TxStalled)
		{
			timeout = CDC_ACM_WRITE_TIMEOUT;
		}
	}
	else if (sta == USB_IOSTA_ERROR)
	{
		// NOTE: bus reset or disconnection; the interface will be stopped
		_verbose(VERBOSE_DEBUG, "tx error (stop)");
		acm->TxIo.Status = USB_IOSTA_UNKNOWN;
		acm->TxStalled = false;
		acm->Ready = false;
		_release_writers(acm);
	}
	else
	{
		acm->TxStalled = false;
		if (acm->Ready && acm->Dtr)
		{
			unsigned length = 0;
			exos_mutex_lock(&acm->Lock);
			if (acm->Entry != nullptr)
				length = exos_io_buffer_read(&acm->Output, acm->TxData, TX_PACKET_LENGTH);
			exos_mutex_unlock(&acm->Lock);

			if (length != 0)
			{
				acm->TxIo.Data = acm->TxData;
				acm->TxIo.Length = length;
				usb_set_tx_buffer(_bulk_ep(acm), &acm->TxIo);
				timeout = CDC_ACM_WRITE_TIMEOUT;
			}
		}
	}

	exos_dispatcher_add(context, dispatcher, timeout);
}

static void _rx_dispatch(dispatcher_context_t *context, dispatcher_t *dispatcher)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)dispatcher->CallbackState;

	if (acm->RxIo.Status == USB_IOSTA_DONE)
	{
		exos_mutex_lock(&acm->Lock);
		if (acm->Entry != nullptr && acm->RxIo.Done != 0)
		{
			// NOTE: there is no flow control; what does not fit is lost
			exos_io_buffer_write(&acm->Input, acm->RxData, acm->RxIo.Done);
		}
		exos_mutex_unlock(&acm->Lock);

		acm->RxIo.Data = acm->RxData;
		acm->RxIo.Length = CDC_ACM_MAX_PACKET_LENGTH;
		usb_set_rx_buffer(_bulk_ep(acm), &acm->RxIo);

		exos_dispatcher_add(context, dispatcher, EXOS_TIMEOUT_NEVER);
	}
	else
	{
		_verbose(VERBOSE_DEBUG, "rx stopped! -----");
	}
}

static bool _start_data(usb_device_interface_t *iface, unsigned char alternate_setting, dispatcher_context_t *context)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr && context != nullptr, KERNEL_ERROR_NULL_POINTER);
	acm->DispatcherContext = context;
	acm->Thread = __running_thread;	// the usb device thread

	acm->Dtr = false;
	acm->TxStalled = false;
	exos_event_reset(&acm->RxEvent);
	exos_event_reset(&acm->TxEvent);

	acm->RxIo = (usb_io_buffer_t) { .Event = &acm->RxEvent,
		.Data = acm->RxData, .Length = CDC_ACM_MAX_PACKET_LENGTH };
	exos_dispatcher_create(&acm->RxDispatcher, &acm->RxEvent, _rx_dispatch, acm);
	exos_dispatcher_add(context, &acm->RxDispatcher, EXOS_TIMEOUT_NEVER);
	usb_set_rx_buffer(_bulk_ep(acm), &acm->RxIo);

	acm->TxIo = (usb_io_buffer_t) { .Event = &acm->TxEvent };
	exos_dispatcher_create(&acm->TxDispatcher, &acm->TxEvent, _tx_dispatch, acm);
	exos_dispatcher_add(context, &acm->TxDispatcher, EXOS_TIMEOUT_NEVER);

	acm->Ready = true;
	_verbose(VERBOSE_COMMENT, "[%d] USB start data if -------", iface->Index);
	return true;
}

static void _stop_data(usb_device_interface_t *iface)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)iface->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);

	acm->Ready = false;
	acm->Dtr = false;
	acm->TxStalled = false;
	exos_dispatcher_remove(acm->DispatcherContext, &acm->RxDispatcher);
	exos_dispatcher_remove(acm->DispatcherContext, &acm->TxDispatcher);

	// NOTE: the io device stays open; output is buffered until the host is back
	_release_writers(acm);
	usb_cdc_acm_hook_line_state(acm, false, false);

	_verbose(VERBOSE_COMMENT, "[%d] USB stop data if -------", iface->Index);
}

// io driver --------------------

static io_error_t _open(io_entry_t *io, const char *path, io_flags_t flags)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)io->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);

	io_error_t res;
	exos_mutex_lock(&acm->Lock);
	if (acm->Entry == nullptr)
	{
		exos_io_buffer_create(&acm->Output, acm->OutputBuffer, CDC_ACM_OUTPUT_BUFFER, nullptr, &io->OutputEvent);
		exos_io_buffer_create(&acm->Input, acm->InputBuffer, CDC_ACM_INPUT_BUFFER, &io->InputEvent, nullptr);
		acm->Entry = io;

		// NOTE: a write waits for room in the buffer (not for the host), a
		// read for data; exos_io_set_timeout() changes it
		io->Timeout = CDC_ACM_WRITE_TIMEOUT;
		res = IO_OK;
	}
	else res = IO_ERROR_ALREADY_LOCKED;
	exos_mutex_unlock(&acm->Lock);
	return res;
}

static void _close(io_entry_t *io)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)io->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);

	exos_mutex_lock(&acm->Lock);
	if (acm->Entry == io)
		acm->Entry = nullptr;
	exos_mutex_unlock(&acm->Lock);
}

static int _read(io_entry_t *io, unsigned char *buffer, unsigned length)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)io->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);
	if (acm->Entry != io)
		return -1;

	return exos_io_buffer_read(&acm->Input, buffer, length);
}

static int _write(io_entry_t *io, const unsigned char *buffer, unsigned length)
{
	cdc_acm_context_t *acm = (cdc_acm_context_t *)io->DriverContext;
	ASSERT(acm != nullptr, KERNEL_ERROR_NULL_POINTER);
	if (acm->Entry != io)
		return -1;
	if (length == 0)
		return 0;

	unsigned done = exos_io_buffer_write(&acm->Output, buffer, length);
	if (done != 0)
		exos_event_set(&acm->TxEvent);

	bool listening = acm->Ready && acm->Dtr && !acm->TxStalled;
	if (done < length && (!listening || __running_thread == acm->Thread))
	{
		// NOTE: nobody is listening and the buffer is full: the rest is dropped
		// (never hold the caller for a host that is not there). The usb device
		// thread (a debug message of the usb stack) cannot wait for itself
		done = length;
	}
	return done;
}
