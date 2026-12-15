// nfc_reader -- reads NFC cards and tags with a PN532 module.
//
// Prints the type and the id of every card or tag that comes near the antenna,
// and the start of its memory when it can be read without knowing a key (MIFARE
// Ultralight / NTAG, and MIFARE Classic cards that still have the factory key).
// The status led is on while a tag is in the field.
//
// Built with NFC_READER_VAS (cmake -DNFC_READER_VAS=ON) it also polls as an
// Apple VAS reader (ECP frame before every poll), so that an iPhone answers
// without Wallet being opened, and tries to select the phone's VAS application
// (Wallet passes). Cards and tags are read the same either way. NOTE: the VAS
// part comes from public reverse engineering, see support/nfc/pn532_ecp.h.
//
// The PN532 module is used over its serial interface (HSU: both mode switches
// of the usual "PN532 NFC RFID module V3" off), on the board's uart:
//
//   module VCC -> 3V3      module TXD (SDA pin) -> uart RX
//   module GND -> GND      module RXD (SCL pin) -> uart TX
//
// Firmware only. The console has to be somewhere else than that uart (usb, on
// the XIAO nRF52840: TX = D6, RX = D7).

#include <support/nfc/pn532.h>
#ifdef NFC_READER_VAS
#include <support/nfc/pn532_ecp.h>
#endif
#include <kernel/io.h>
#include <unistd.h>
#include <time.h>
#include <stdbool.h>
#include <stdio.h>
#include <board.h>

#ifndef NFC_READER_DEVICE
#define NFC_READER_DEVICE "/dev/uart0/115200"
#endif

static const unsigned char _factory_key[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

static void _sleep_ms(unsigned ms)
{
	struct timespec ts = { .tv_sec = ms / 1000, .tv_nsec = (ms % 1000) * 1000000L };
	nanosleep(&ts, &ts);
}

static void _print_hex(const unsigned char *data, unsigned length)
{
	for (unsigned i = 0; i < length; i++)
		printf(i == 0 ? "%02X" : " %02X", data[i]);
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

static const char *_error_text(pn532_error_t error)
{
	switch(error)
	{
		case PN532_OK:				return "ok";
		case PN532_ERROR_IO:		return "serial port error";
		case PN532_ERROR_TIMEOUT:	return "no answer";
		case PN532_ERROR_NO_ACK:	return "command not acknowledged";
		case PN532_ERROR_FRAME:		return "bad frame";
		case PN532_ERROR_SYNTAX:	return "command rejected";
		case PN532_ERROR_STATUS:	return "command failed";
	}
	return "?";
}

static const char *_type_text(const pn532_target_t *target)
{
	switch(target->SAK)
	{
		case PN532_SAK_MIFARE_ULTRALIGHT:	return "MIFARE Ultralight / NTAG";
		case PN532_SAK_MIFARE_CLASSIC_1K:	return "MIFARE Classic 1K";
		case PN532_SAK_MIFARE_MINI:			return "MIFARE Mini";
		case PN532_SAK_MIFARE_CLASSIC_4K:	return "MIFARE Classic 4K";
	}
	if (target->SAK & PN532_SAKF_ISO14443_4)
		return "ISO 14443-4 (DESFire, bank card, phone...)";
	return "unknown type";
}

static void _read_ultralight(pn532_context_t *pn, const pn532_target_t *target)
{
	// pages 0..15, four pages (16 bytes) at a time: serial number, lock bits,
	// capability container and the start of the user memory
	for (unsigned page = 0; page < 16; page += 4)
	{
		unsigned char data[PN532_MIFARE_BLOCK_SIZE];
		pn532_error_t error = pn532_mifare_read(pn, target, page, data);
		if (error != PN532_OK)
		{
			printf("  page %u: %s\n", page, _error_text(error));
			break;
		}
		for (unsigned i = 0; i < 4; i++)
		{
			printf("  page %2u: ", page + i);
			_print_hex(&data[i * 4], 4);
			printf("\n");
		}

		if (page == 0)
		{
			// capability container (page 3): E1, version, size / 8, access
			const unsigned char *cc = &data[12];
			if (cc[0] == 0xE1)
				printf("  NFC Forum type 2 tag, %u bytes of memory\n", cc[2] * 8);
		}
	}
}

static void _read_classic(pn532_context_t *pn, const pn532_target_t *target)
{
	// block 4: the first block of sector 1 (sector 0 holds the manufacturer data)
	const unsigned block = 4;
	pn532_error_t error = pn532_mifare_authenticate(pn, target, block, PN532_MIFARE_KEY_A, _factory_key);
	if (error != PN532_OK)
	{
		if (error == PN532_ERROR_STATUS)
			printf("  block %u: not readable with the factory key (status 0x%02X)\n", block, pn->Status);
		else
			printf("  block %u: %s\n", block, _error_text(error));
		return;
	}

	unsigned char data[PN532_MIFARE_BLOCK_SIZE];
	error = pn532_mifare_read(pn, target, block, data);
	if (error != PN532_OK)
	{
		printf("  block %u: %s\n", block, _error_text(error));
		return;
	}
	printf("  block %u: ", block);
	_print_hex(data, sizeof(data));
	printf("\n");
}

#ifdef NFC_READER_VAS

// NOTE: the ECP frame only goes out between polls, so the poll is short
#define POLL_TIMEOUT 200	// ms
#define POLL_MISSES 3

static void _select_vas(pn532_context_t *pn, const pn532_target_t *target)
{
	unsigned char answer[PN532_MAX_DATA - 3];
	unsigned length;
	pn532_error_t error = pn532_vas_select(pn, target, answer, sizeof(answer), &length);
	if (error == PN532_OK)
	{
		printf("  VAS application selected: ");
		_print_hex(answer, length);
		printf("\n");
	}
	else if (error == PN532_ERROR_STATUS)
		printf("  no VAS application (not a phone with Wallet passes, or it did not accept)\n");
	else
		printf("  VAS selection: %s\n", _error_text(error));
}

#else

#define POLL_TIMEOUT 300	// ms
#define POLL_MISSES 2

#endif

static void _report(pn532_context_t *pn, const pn532_target_t *target)
{
	printf("nfc_reader: %s, id ", _type_text(target));
	_print_hex(target->UID, target->UIDLength);
	printf(" (ATQA %04X, SAK %02X)\n", target->ATQA, target->SAK);

	switch(target->SAK)
	{
		case PN532_SAK_MIFARE_ULTRALIGHT:
			_read_ultralight(pn, target);
			break;
		case PN532_SAK_MIFARE_CLASSIC_1K:
		case PN532_SAK_MIFARE_MINI:
		case PN532_SAK_MIFARE_CLASSIC_4K:
			_read_classic(pn, target);
			break;
#ifdef NFC_READER_VAS
		default:
			if (target->SAK & PN532_SAKF_ISO14443_4)
				_select_vas(pn, target);
			break;
#endif
	}
}

int main(void)
{
	printf("nfc_reader: starting\n");

	static io_entry_t io;
	io_error_t io_error = exos_io_open_path(&io, NFC_READER_DEVICE, IOF_WRITE);
	if (io_error != IO_OK)
	{
		// NOTE: never return, a board resets when main() does
		while (1)
		{
			printf("nfc_reader: cannot open %s (error %d)\n", NFC_READER_DEVICE, (int)io_error);
			_sleep_ms(2000);
		}
	}

	pn532_context_t pn;
	pn532_create(&pn, &io);

	while (1)
	{
		pn532_version_t version;
		pn532_error_t error = pn532_initialize(&pn, &version);
		if (error != PN532_OK)
		{
			printf("nfc_reader: no PN532 on %s (%s); check the wiring and the mode switches\n",
				NFC_READER_DEVICE, _error_text(error));
			board_led_set(LED_AUX, true);
			_sleep_ms(2000);
			continue;
		}
		board_led_set(LED_AUX, false);
		printf("nfc_reader: PN5%02X firmware %u.%u, waiting for a tag\n",
			version.IC, version.Version, version.Revision);

#ifdef NFC_READER_VAS
		// the ECP frame needs the field on, and says here once if the PN532
		// takes it
		pn532_rf_field(&pn, true);
		error = pn532_ecp_send(&pn, PN532_ECP_VAS_ONLY);
		if (error != PN532_OK)
			printf("nfc_reader: ECP frame not sent (%s), phones will need Wallet open\n", _error_text(error));
		printf("nfc_reader: polling as an Apple VAS reader\n");
#endif

		// last tag reported, to say it once while it stays in the field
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
					_report(&pn, &target);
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
					printf("nfc_reader: tag removed\n");
					last.UIDLength = 0;
				}
				board_led_set(LED_STATUS, false);
			}
			else
			{
				printf("nfc_reader: %s\n", _error_text(error));
				board_led_set(LED_STATUS, false);
				break;	// start over
			}
		}
	}
	return 0;
}
