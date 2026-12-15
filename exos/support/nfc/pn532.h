#ifndef EXOS_SUPPORT_NFC_PN532_H
#define EXOS_SUPPORT_NFC_PN532_H

// NXP PN532 NFC controller (reader/writer for 13.56 MHz cards and tags)
//
// The host link is the PN532's serial interface (HSU, 115200 8N1): the driver
// takes an io entry that the application has opened, e.g. "/dev/uart0/115200".
// Calls block the calling thread and are not reentrant (one thread per
// context, or a lock of the application's own).
//
// Reference: NXP UM0701-02, "PN532 User Manual".

#include <kernel/io.h>
#include <stdbool.h>

typedef enum
{
	PN532_OK = 0,
	PN532_ERROR_IO,			// the host link failed
	PN532_ERROR_TIMEOUT,	// no (complete) answer in time
	PN532_ERROR_NO_ACK,		// the command was not acknowledged
	PN532_ERROR_FRAME,		// bad checksum, unexpected or oversized frame
	PN532_ERROR_SYNTAX,		// the PN532 rejected the command (error frame)
	PN532_ERROR_STATUS,		// the command failed, see pn532_context_t.Status
} pn532_error_t;

// commands (UM0701-02, 7)
#define PN532_CMD_GET_FIRMWARE_VERSION 0x02
#define PN532_CMD_SAM_CONFIGURATION 0x14
#define PN532_CMD_RF_CONFIGURATION 0x32
#define PN532_CMD_IN_DATA_EXCHANGE 0x40
#define PN532_CMD_IN_LIST_PASSIVE_TARGET 0x4A
#define PN532_CMD_IN_RELEASE 0x52

// longest command / response body (after the command code) handled here.
// NOTE: a whole frame has to fit in the input buffer of the host link
#define PN532_MAX_DATA 40

typedef struct
{
	io_entry_t *Io;
	unsigned char Status;	// status byte of the last command that has one (0 = success)
} pn532_context_t;

typedef struct
{
	unsigned char IC;		// 0x32 for a PN532
	unsigned char Version;
	unsigned char Revision;
	unsigned char Support;	// bit 0: ISO 14443 A, bit 1: ISO 14443 B, bit 2: ISO 18092
} pn532_version_t;

// an ISO 14443 type A target (MIFARE, NTAG, ...)
typedef struct
{
	unsigned char Number;	// logical number given by the PN532 (Tg)
	unsigned short ATQA;	// SENS_RES
	unsigned char SAK;		// SEL_RES
	unsigned char UIDLength;	// 4, 7 or 10
	unsigned char UID[10];
} pn532_target_t;

#define PN532_SAK_MIFARE_ULTRALIGHT 0x00	// also NTAG21x
#define PN532_SAK_MIFARE_CLASSIC_1K 0x08
#define PN532_SAK_MIFARE_MINI 0x09
#define PN532_SAK_MIFARE_CLASSIC_4K 0x18
#define PN532_SAKF_ISO14443_4 0x20			// DESFire, bank cards, phones...

typedef enum
{
	PN532_MIFARE_KEY_A = 0x60,
	PN532_MIFARE_KEY_B = 0x61,
} pn532_mifare_key_t;

#define PN532_MIFARE_BLOCK_SIZE 16

void pn532_create(pn532_context_t *pn, io_entry_t *io);

// wakes the PN532 up (it powers up asleep on HSU), checks that it answers and
// sets it up as a reader. Call it first; version may be NULL
pn532_error_t pn532_initialize(pn532_context_t *pn, pn532_version_t *version);

// sends a command and waits for its response (up to timeout, in ms).
// response gets the bytes that follow the response code
pn532_error_t pn532_command(pn532_context_t *pn, unsigned char command,
	const unsigned char *params, unsigned params_length,
	unsigned char *response, unsigned response_size, unsigned *presponse_length,
	unsigned timeout);

// waits up to timeout (ms) for a type A card or tag in the field.
// Returns PN532_ERROR_TIMEOUT if there is none
pn532_error_t pn532_read_passive_target(pn532_context_t *pn, pn532_target_t *target, unsigned timeout);

// exchanges data with a target found by pn532_read_passive_target()
pn532_error_t pn532_data_exchange(pn532_context_t *pn, const pn532_target_t *target,
	const unsigned char *data, unsigned length,
	unsigned char *response, unsigned response_size, unsigned *presponse_length);

// deselects the target(s)
pn532_error_t pn532_release(pn532_context_t *pn);

// switches the RF field (a tag is powered by it)
pn532_error_t pn532_rf_field(pn532_context_t *pn, bool on);

// MIFARE Classic: a sector has to be authenticated before its blocks are read
// or written. key is 6 bytes
pn532_error_t pn532_mifare_authenticate(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, pn532_mifare_key_t key_type, const unsigned char *key);

// MIFARE read: 16 bytes, which are one block of a MIFARE Classic, or four
// pages (starting at "block") of a MIFARE Ultralight / NTAG
pn532_error_t pn532_mifare_read(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, unsigned char data[PN532_MIFARE_BLOCK_SIZE]);

// MIFARE Classic: writes a block (16 bytes)
pn532_error_t pn532_mifare_write(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, const unsigned char data[PN532_MIFARE_BLOCK_SIZE]);

// MIFARE Ultralight / NTAG: writes a page (4 bytes)
pn532_error_t pn532_ultralight_write(pn532_context_t *pn, const pn532_target_t *target,
	unsigned page, const unsigned char data[4]);

#endif // EXOS_SUPPORT_NFC_PN532_H
