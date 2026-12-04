#ifndef USB_DEVICE_CDC_ACM_H
#define USB_DEVICE_CDC_ACM_H

// usb device function: CDC-ACM virtual serial port, as an io device.
//
// Each instance (interface created with __usb_cdc_acm_device_driver and added
// to a configuration) shows up as /dev/usbcdc<n>, n = 0, 1... and takes two
// interface numbers (communication + data) and three endpoints.
//
// The io device is meant to be usable as a console (STDOUT_STREAM):
//  - it can be opened at any time, whether the usb cable is there or not, and
//    stays open when the host goes away and comes back.
//  - while no program has the port open on the host (DTR not set), output is
//    kept up to the size of the buffer (the oldest part) and the rest is
//    dropped; it is sent when the port is opened.
//  - a write waits (CDC_ACM_WRITE_TIMEOUT) for room in the buffer only while
//    the host is actually taking data.

#include <usb/configuration.h>
#include <usb/device.h>
#include <usb/classes/cdc.h>
#include <kernel/dispatch.h>
#include <kernel/iobuffer.h>
#include <kernel/io.h>
#include <kernel/mutex.h>

extern const usb_device_interface_driver_t *__usb_cdc_acm_device_driver;

#ifndef CDC_ACM_INT_EP
#define CDC_ACM_INT_EP 1	// notification (in) endpoint of the first instance
#endif
#ifndef CDC_ACM_BULK_EP
#define CDC_ACM_BULK_EP 2	// data (in + out) endpoint of the first instance
#endif
// NOTE: instance n uses the endpoints CDC_ACM_INT_EP + 2n and CDC_ACM_BULK_EP + 2n

#define CDC_ACM_MAX_PACKET_LENGTH 64
#define CDC_ACM_NOTIFY_PACKET_LENGTH 16

#ifndef CDC_ACM_INPUT_BUFFER
#define CDC_ACM_INPUT_BUFFER 128
#endif
#ifndef CDC_ACM_OUTPUT_BUFFER
#define CDC_ACM_OUTPUT_BUFFER 512
#endif

#ifndef CDC_ACM_WRITE_TIMEOUT
#define CDC_ACM_WRITE_TIMEOUT 100	// ms
#endif

typedef enum
{
	USB_CDC_ACM_REQUEST_SET_LINE_CODING = 0x20,
	USB_CDC_ACM_REQUEST_GET_LINE_CODING = 0x21,
	USB_CDC_ACM_REQUEST_SET_CONTROL_LINE_STATE = 0x22,
	USB_CDC_ACM_REQUEST_SEND_BREAK = 0x23,
} usb_cdc_acm_request_code_t;

#define USB_CDC_ACM_LINE_STATE_DTR (1<<0)
#define USB_CDC_ACM_LINE_STATE_RTS (1<<1)

typedef struct __packed
{
	usb32_t DTERate;			// bits per second
	unsigned char CharFormat;	// 0 = 1 stop bit, 1 = 1.5, 2 = 2
	unsigned char ParityType;	// 0 = none, 1 = odd, 2 = even, 3 = mark, 4 = space
	unsigned char DataBits;
} usb_cdc_line_coding_t;

typedef struct __packed
{
	usb_descriptor_header_t Header;
	unsigned char DescriptorSubtype;	// USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_CALL_MANAGEMENT
	unsigned char Capabilities;
	unsigned char DataInterface;
} usb_cdc_call_management_descriptor_t;

typedef struct __packed
{
	usb_descriptor_header_t Header;
	unsigned char DescriptorSubtype;	// USB_CDC_FUNC_DESCRIPTOR_SUBTYPE_ACM
	unsigned char Capabilities;
} usb_cdc_acm_functional_descriptor_t;

#define USB_CDC_ACM_CAPSF_LINE_CODING (1<<1)	// supports get/set line coding, set control line state

typedef struct
{
	usb_device_interface_t *Interface;
	usb_device_interface_t DataInterface;
	dispatcher_context_t *DispatcherContext;
	exos_thread_t *Thread;

	unsigned char Unit;
	bool Ready;			// configured by the host (data interface started)
	bool Dtr;			// a program has the port open on the host
	bool TxStalled;		// the host does not take the data that it was given
	usb_cdc_line_coding_t LineCoding;

	io_tree_device_t DeviceNode;
	char DeviceName[12];
	mutex_t Lock;
	io_entry_t *Entry;
	io_buffer_t Output;
	io_buffer_t Input;

	usb_io_buffer_t TxIo;
	event_t TxEvent;
	dispatcher_t TxDispatcher;

	usb_io_buffer_t RxIo;
	event_t RxEvent;
	dispatcher_t RxDispatcher;

	unsigned char TxData[CDC_ACM_MAX_PACKET_LENGTH];
	unsigned char RxData[CDC_ACM_MAX_PACKET_LENGTH];
	unsigned char OutputBuffer[CDC_ACM_OUTPUT_BUFFER];
	unsigned char InputBuffer[CDC_ACM_INPUT_BUFFER];
} cdc_acm_context_t;

// optional callback (usb device thread): the host changed DTR / RTS
void usb_cdc_acm_hook_line_state(cdc_acm_context_t *acm, bool dtr, bool rts);

#endif // USB_DEVICE_CDC_ACM_H
