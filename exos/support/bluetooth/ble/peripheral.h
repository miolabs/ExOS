#ifndef EXOS_BLE_PERIPHERAL_H
#define EXOS_BLE_PERIPHERAL_H

// Bluetooth LE peripheral with a GATT server: the device advertises a
// service, a central (a phone, a tablet) connects to it and reads, writes or
// subscribes to its characteristics.
//
// This is the interface; the implementation belongs to the chip:
//   support/nrf52/ble_softdevice.c   nRF52 with Nordic's SoftDevice
// (the older support/bluetooth/ble/server.h is the nRF8001 one.)
//
// NOTE: the types are gatt_xxx so that they do not clash with the names of a
// vendor stack (Nordic's ble_uuid_t...).
//
// One service, one connection at a time, no pairing / encryption.

#include <stdbool.h>

// 128 bit UUID, bytes in the order they are written:
// 6E400001-B5A3-F393-E0A9-E50E24DCCA9E is { 0x6E, 0x40, 0x00, 0x01, 0xB5, ... }
typedef struct
{
	unsigned char Bytes[16];
} gatt_uuid_t;

typedef enum
{
	GATT_CHARF_READ = 1 << 0,
	GATT_CHARF_WRITE = 1 << 1,				// with response
	GATT_CHARF_WRITE_NO_RESPONSE = 1 << 2,
	GATT_CHARF_NOTIFY = 1 << 3,
} gatt_char_flags_t;

// what fits in a notification (and in a value) with the default ATT MTU
#define GATT_CHAR_MAX_LENGTH 20

typedef struct
{
	const gatt_uuid_t *UUID;
	gatt_char_flags_t Flags;
	unsigned short MaxLength;	// of the value, up to GATT_CHAR_MAX_LENGTH
	// filled in by the driver
	unsigned short ValueHandle;
	unsigned short CccdHandle;
	bool Subscribed;			// the central wants notifications
} gatt_characteristic_t;

// NOTE: the handlers are called from the driver's thread
typedef struct
{
	void (*Connected)(void);
	void (*Disconnected)(void);
	void (*Subscribed)(gatt_characteristic_t *characteristic, bool subscribed);
	void (*Written)(gatt_characteristic_t *characteristic, const unsigned char *data, unsigned length);
} ble_peripheral_handler_t;

typedef struct
{
	const char *Name;			// shown by the central when it scans
	const gatt_uuid_t *ServiceUUID;
	gatt_characteristic_t *Characteristics;
	unsigned CharacteristicCount;
	const ble_peripheral_handler_t *Handler;	// may be NULL (and any of its members)
	unsigned AdvertisingInterval;	// ms; 0 for the default (100 ms)
} ble_peripheral_config_t;

// Creates the service and starts advertising it; advertising starts again
// when the central disconnects. The configuration (and what it points to) has
// to stay valid. Call it once
bool ble_peripheral_start(const ble_peripheral_config_t *config);

bool ble_peripheral_is_connected(void);

// sets the value that the central gets when it reads the characteristic
bool ble_peripheral_set_value(gatt_characteristic_t *characteristic, const void *data, unsigned length);

// sets the value and sends it to the central, if it is connected and has
// subscribed to the characteristic (false if not, or if it cannot be queued)
bool ble_peripheral_notify(gatt_characteristic_t *characteristic, const void *data, unsigned length);

#endif // EXOS_BLE_PERIPHERAL_H
