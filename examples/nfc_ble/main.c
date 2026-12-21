// nfc_ble -- an NFC reader that a tablet or phone uses over Bluetooth LE.
//
// Reads cards and tags with a PN532 module (wired as in nfc_reader) and
// publishes the one on the reader in a Bluetooth LE characteristic, see
// nfc_ble.h. The app in examples/nfc_ble/ios shows them on an iPad / iPhone.
//
// Built with NFC_READER_VAS (cmake -DNFC_READER_VAS=ON) it also polls as an
// Apple VAS reader, as nfc_reader does: an iPhone answers without Wallet being
// opened, and is published with NFC_BLE_TAGF_WALLET when it accepts the
// selection of its Wallet passes application. Cards and tags are read the
// same either way.
//
// Leds: blue while a central is connected, green while a tag is on the reader,
// red if the PN532 does not answer.
//
// Firmware only, for a board with Bluetooth LE (EXOS_NRF52_SOFTDEVICE).

#include "nfc_ble.h"
#include <support/nfc/pn532.h>
#ifdef NFC_READER_VAS
#include <support/nfc/pn532_ecp.h>
// NOTE: the ECP frame only goes out between polls, so the poll is short
#define POLL_TIMEOUT 200	// ms
#define POLL_MISSES 3
#else
#define POLL_TIMEOUT 300	// ms
#define POLL_MISSES 2
#endif
#include <support/bluetooth/ble/peripheral.h>
#include <kernel/io.h>
#include <time.h>
#include <stdbool.h>
#include <stdio.h>
#include <board.h>

#ifndef NFC_READER_DEVICE
#define NFC_READER_DEVICE "/dev/uart0/115200"
#endif

static const gatt_uuid_t _service_uuid = NFC_BLE_SERVICE_UUID;
static const gatt_uuid_t _tag_uuid = NFC_BLE_TAG_UUID;

static gatt_characteristic_t _characteristics[] = {
	{ .UUID = &_tag_uuid, .Flags = GATT_CHARF_READ | GATT_CHARF_NOTIFY,
		.MaxLength = NFC_BLE_TAG_MAX_LENGTH } };
#define TAG_CHARACTERISTIC (&_characteristics[0])

// NOTE: called from the thread of the ble driver
static void _connected(void)
{
	board_led_set(LED_USB, true);
	printf("nfc_ble: central connected\n");
}

static void _disconnected(void)
{
	board_led_set(LED_USB, false);
	printf("nfc_ble: central disconnected\n");
}

static const ble_peripheral_handler_t _handler = {
	.Connected = _connected, .Disconnected = _disconnected };

static const ble_peripheral_config_t _ble_config = {
	.Name = NFC_BLE_NAME, .ServiceUUID = &_service_uuid,
	.Characteristics = _characteristics, .CharacteristicCount = 1,
	.Handler = &_handler };

static void _sleep_ms(unsigned ms)
{
	struct timespec ts = { .tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L };
	nanosleep(&ts, &ts);
}

// a phone gives a new random id (4 bytes, the first is 08) every time it is
// activated, which is at every poll
static bool _random_id(const pn532_target_t *target)
{
	return target->UIDLength == 4 && target->UID[0] == 0x08;
}

static bool _same_tag(const pn532_target_t *a, const pn532_target_t *b)
{
	if (a->UIDLength != b->UIDLength)
		return false;
	if (_random_id(a) && _random_id(b) && a->SAK == b->SAK)
		return true;
	for (unsigned i = 0; i < a->UIDLength; i++)
		if (a->UID[i] != b->UID[i]) return false;
	return true;
}

// target = NULL: no tag
static void _publish(const pn532_target_t *target, unsigned char flags)
{
	unsigned char value[NFC_BLE_TAG_MAX_LENGTH];
	unsigned length = 0;
	if (target != NULL)
	{
		value[length++] = NFC_BLE_STATE_TAG;
		value[length++] = target->SAK;
		value[length++] = target->ATQA >> 8;
		value[length++] = target->ATQA & 0xFF;
		value[length++] = target->UIDLength;
		for (unsigned i = 0; i < target->UIDLength; i++)
			value[length++] = target->UID[i];
		value[length++] = flags;

		printf("nfc_ble: tag");
		for (unsigned i = 0; i < target->UIDLength; i++)
			printf(" %02X", target->UID[i]);
		printf(" (SAK %02X)%s\n", target->SAK,
			(flags & NFC_BLE_TAGF_WALLET) ? ", Wallet passes application" : "");
	}
	else
	{
		value[length++] = NFC_BLE_STATE_NO_TAG;
		printf("nfc_ble: tag removed\n");
	}

	// NOTE: sets the value for a central that reads it, and notifies one that
	// has subscribed
	ble_peripheral_notify(TAG_CHARACTERISTIC, value, length);
}

int main(void)
{
	printf("nfc_ble: starting\n");

	if (ble_peripheral_start(&_ble_config))
		printf("nfc_ble: advertising as \"%s\"\n", NFC_BLE_NAME);
	else
		printf("nfc_ble: bluetooth did not start\n");
	unsigned char no_tag = NFC_BLE_STATE_NO_TAG;
	ble_peripheral_set_value(TAG_CHARACTERISTIC, &no_tag, 1);

	static io_entry_t io;
	io_error_t io_error = exos_io_open_path(&io, NFC_READER_DEVICE, IOF_WRITE);
	// NOTE: main never returns, a board resets when it does
	while (io_error != IO_OK)
	{
		printf("nfc_ble: cannot open %s (error %d)\n", NFC_READER_DEVICE, (int)io_error);
		_sleep_ms(2000);
	}

	pn532_context_t pn;
	pn532_create(&pn, &io);

	while (1)
	{
		pn532_version_t version;
		pn532_error_t error = pn532_initialize(&pn, &version);
		if (error != PN532_OK)
		{
			printf("nfc_ble: no PN532 on %s (error %d); check the wiring and the mode switches\n",
				NFC_READER_DEVICE, (int)error);
			board_led_set(LED_AUX, true);
			_sleep_ms(2000);
			continue;
		}
		board_led_set(LED_AUX, false);
		printf("nfc_ble: PN5%02X firmware %u.%u, waiting for a tag\n",
			version.IC, version.Version, version.Revision);

#ifdef NFC_READER_VAS
		// the ECP frame needs the field on
		pn532_rf_field(&pn, true);
		printf("nfc_ble: polling as an Apple VAS reader\n");
#endif

		pn532_target_t last = { .UIDLength = 0 };
		unsigned missed = 0;
		while (1)
		{
			pn532_target_t target;
#ifdef NFC_READER_VAS
			// NOTE: its result does not matter, nothing answers it
			pn532_ecp_send(&pn, PN532_ECP_VAS_ONLY);
#endif
			error = pn532_read_passive_target(&pn, &target, POLL_TIMEOUT);
			if (error == PN532_OK)
			{
				missed = 0;
				board_led_set(LED_STATUS, true);
				if (!_same_tag(&target, &last))
				{
					unsigned char flags = 0;
#ifdef NFC_READER_VAS
					if (target.SAK & PN532_SAKF_ISO14443_4)
					{
						unsigned char answer[PN532_MAX_DATA - 3];
						unsigned length;
						if (pn532_vas_select(&pn, &target, answer, sizeof(answer), &length) == PN532_OK)
							flags |= NFC_BLE_TAGF_WALLET;
					}
#endif
					_publish(&target, flags);
					last = target;
				}
				_sleep_ms(200);
			}
			else if (error == PN532_ERROR_TIMEOUT)
			{
				// NOTE: a tag that stays is found on every poll, so a couple
				// of misses in a row mean that it has gone
				if (last.UIDLength != 0 && ++missed >= POLL_MISSES)
				{
					_publish(NULL, 0);
					last.UIDLength = 0;
				}
				board_led_set(LED_STATUS, false);
			}
			else
			{
				printf("nfc_ble: reader error %d\n", (int)error);
				board_led_set(LED_STATUS, false);
				break;	// start over
			}
		}
	}
	return 0;
}
