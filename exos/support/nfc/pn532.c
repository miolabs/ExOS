// NXP PN532 NFC controller, on its serial interface (HSU)
//
// Frames (UM0701-02, 6.2.1):
//   command   00 00 FF LEN LCS D4 <command> <params...> DCS 00
//   ack       00 00 FF 00 FF 00
//   response  00 00 FF LEN LCS D5 <command + 1> <data...> DCS 00
//   error     00 00 FF 01 FF 7F 81 00
// LEN counts from D4/D5 to the last data byte, LCS = -LEN, DCS = -(sum of them).

#include "pn532.h"
#include <kernel/panic.h>
#include <string.h>

#define TFI_HOST_TO_PN532 0xD4
#define TFI_PN532_TO_HOST 0xD5
#define TFI_ERROR 0x7F

#define ACK_TIMEOUT 50			// ms; the PN532 acknowledges within 15 ms
#define COMMAND_TIMEOUT 1000	// ms, for the commands that do not wait for a tag
#define WRITE_TIMEOUT 100		// ms

#define MIFARE_CMD_READ 0x30
#define MIFARE_CMD_WRITE 0xA0
#define ULTRALIGHT_CMD_WRITE 0xA2

static const unsigned char _ack[] = { 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00 };

void pn532_create(pn532_context_t *pn, io_entry_t *io)
{
	ASSERT(pn != NULL && io != NULL, KERNEL_ERROR_NULL_POINTER);
	*pn = (pn532_context_t) { .Io = io };
}

static bool _write(pn532_context_t *pn, const unsigned char *data, unsigned length)
{
	exos_io_set_timeout(pn->Io, WRITE_TIMEOUT);
	return exos_io_write(pn->Io, data, length) == (int)length;
}

static pn532_error_t _read(pn532_context_t *pn, unsigned char *data, unsigned length, unsigned timeout)
{
	// NOTE: the timeout applies to every wait for more input, good enough for
	// frames that arrive in one burst
	exos_io_set_timeout(pn->Io, timeout);
	int done = exos_io_read(pn->Io, data, length);
	if (done < 0)
		return PN532_ERROR_IO;
	return done == (int)length ? PN532_OK : PN532_ERROR_TIMEOUT;
}

static void _flush_input(pn532_context_t *pn)
{
	unsigned char discard[16];
	exos_io_set_timeout(pn->Io, 0);
	while (exos_io_read(pn->Io, discard, sizeof(discard)) > 0);
}

// Reads a frame; *plength = 0 for an ack, else data gets TFI and what follows
static pn532_error_t _read_frame(pn532_context_t *pn, unsigned char *data, unsigned size,
	unsigned *plength, unsigned timeout)
{
	pn532_error_t error;
	unsigned char byte;

	// start code (00 FF), after any number of preamble bytes
	unsigned char prev = 0xFF;
	unsigned skipped = 0;
	while (1)
	{
		error = _read(pn, &byte, 1, timeout);
		if (error != PN532_OK)
			return error;
		if (prev == 0x00 && byte == 0xFF)
			break;
		prev = byte;
		if (++skipped > 64)
			return PN532_ERROR_FRAME;
		timeout = ACK_TIMEOUT;	// the rest of the frame follows right away
	}

	unsigned char head[2];	// LEN, LCS
	error = _read(pn, head, sizeof(head), ACK_TIMEOUT);
	if (error != PN532_OK)
		return error;

	unsigned length = head[0];
	if (length == 0 && head[1] == 0xFF)	// ack; NOTE: its postamble is skipped as preamble of the next frame
	{
		*plength = 0;
		return PN532_OK;
	}
	// NOTE: this also rejects extended frames (FF FF), no command used here gets one
	if (((length + head[1]) & 0xFF) != 0)
		return PN532_ERROR_FRAME;

	unsigned char sum = 0;
	for (unsigned i = 0; i < length + 1; i++)	// data and DCS
	{
		error = _read(pn, &byte, 1, ACK_TIMEOUT);
		if (error != PN532_OK)
			return error;
		sum += byte;
		if (i < length && i < size)
			data[i] = byte;
	}
	if (sum != 0 || length > size)
		return PN532_ERROR_FRAME;

	*plength = length;
	return PN532_OK;
}

pn532_error_t pn532_command(pn532_context_t *pn, unsigned char command,
	const unsigned char *params, unsigned params_length,
	unsigned char *response, unsigned response_size, unsigned *presponse_length,
	unsigned timeout)
{
	ASSERT(pn != NULL && pn->Io != NULL, KERNEL_ERROR_NULL_POINTER);
	ASSERT(params != NULL || params_length == 0, KERNEL_ERROR_NULL_POINTER);
	if (params_length > PN532_MAX_DATA)
		return PN532_ERROR_FRAME;

	unsigned char frame[8 + PN532_MAX_DATA + 1];
	unsigned length = 0;
	frame[length++] = 0x00;
	frame[length++] = 0x00;
	frame[length++] = 0xFF;
	frame[length++] = params_length + 2;
	frame[length++] = -(params_length + 2);
	unsigned char sum = TFI_HOST_TO_PN532 + command;
	frame[length++] = TFI_HOST_TO_PN532;
	frame[length++] = command;
	for (unsigned i = 0; i < params_length; i++)
	{
		frame[length++] = params[i];
		sum += params[i];
	}
	frame[length++] = -sum;
	frame[length++] = 0x00;

	_flush_input(pn);
	if (!_write(pn, frame, length))
		return PN532_ERROR_IO;

	unsigned char data[2 + PN532_MAX_DATA];
	unsigned data_length;
	pn532_error_t error = _read_frame(pn, data, sizeof(data), &data_length, ACK_TIMEOUT);
	if (error != PN532_OK || data_length != 0)
		return (error == PN532_ERROR_IO) ? error : PN532_ERROR_NO_ACK;

	error = _read_frame(pn, data, sizeof(data), &data_length, timeout);
	if (error == PN532_ERROR_TIMEOUT)
	{
		// an ack from the host aborts the command in progress (6.2.1.3)
		_write(pn, _ack, sizeof(_ack));
		return error;
	}
	if (error != PN532_OK)
		return error;

	if (data_length == 1 && data[0] == TFI_ERROR)
		return PN532_ERROR_SYNTAX;
	if (data_length < 2 || data[0] != TFI_PN532_TO_HOST || data[1] != (unsigned char)(command + 1))
		return PN532_ERROR_FRAME;

	data_length -= 2;
	if (data_length > response_size)
		return PN532_ERROR_FRAME;
	if (data_length != 0)
		memcpy(response, &data[2], data_length);
	if (presponse_length != NULL)
		*presponse_length = data_length;
	return PN532_OK;
}

pn532_error_t pn532_initialize(pn532_context_t *pn, pn532_version_t *version)
{
	ASSERT(pn != NULL && pn->Io != NULL, KERNEL_ERROR_NULL_POINTER);

	// HSU wake up (7.2.11): the PN532 needs some time after the first edges on
	// its RX line before it takes a command, a long preamble gives it that
	static const unsigned char wakeup[] = { 0x55, 0x55,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	if (!_write(pn, wakeup, sizeof(wakeup)))
		return PN532_ERROR_IO;

	// normal mode (SAM not used), no timeout, no IRQ pin. NOTE: this is also
	// what takes the PN532 out of the low power mode it starts in
	static const unsigned char sam[] = { 0x01, 0x00, 0x00 };
	pn532_error_t error = pn532_command(pn, PN532_CMD_SAM_CONFIGURATION, sam, sizeof(sam),
		NULL, 0, NULL, COMMAND_TIMEOUT);
	if (error != PN532_OK && error != PN532_ERROR_IO)
	{
		// NOTE: a PN532 that kept its power while the host restarted may be
		// in the middle of a command (polling for a tag): abort it, try again
		_write(pn, _ack, sizeof(_ack));
		error = pn532_command(pn, PN532_CMD_SAM_CONFIGURATION, sam, sizeof(sam),
			NULL, 0, NULL, COMMAND_TIMEOUT);
	}
	if (error != PN532_OK)
		return error;

	unsigned char data[4];
	unsigned length;
	error = pn532_command(pn, PN532_CMD_GET_FIRMWARE_VERSION, NULL, 0,
		data, sizeof(data), &length, COMMAND_TIMEOUT);
	if (error != PN532_OK)
		return error;
	if (length != 4)
		return PN532_ERROR_FRAME;

	if (version != NULL)
		*version = (pn532_version_t) { .IC = data[0], .Version = data[1],
			.Revision = data[2], .Support = data[3] };
	return PN532_OK;
}

pn532_error_t pn532_read_passive_target(pn532_context_t *pn, pn532_target_t *target, unsigned timeout)
{
	ASSERT(pn != NULL && target != NULL, KERNEL_ERROR_NULL_POINTER);

	// one target, 106 kbps type A. NOTE: the PN532 keeps polling until it finds
	// one; our timeout aborts the command
	static const unsigned char params[] = { 0x01, 0x00 };
	unsigned char data[PN532_MAX_DATA];
	unsigned length;
	pn532_error_t error = pn532_command(pn, PN532_CMD_IN_LIST_PASSIVE_TARGET, params, sizeof(params),
		data, sizeof(data), &length, timeout);
	if (error != PN532_OK)
		return error;

	// NbTg, then: Tg, SENS_RES (2), SEL_RES, NFCIDLength, NFCID, [ATSLength, ATS]
	if (length < 1)
		return PN532_ERROR_FRAME;
	if (data[0] == 0)
		return PN532_ERROR_TIMEOUT;
	if (length < 6)
		return PN532_ERROR_FRAME;
	unsigned uid_length = data[5];
	if (uid_length > sizeof(target->UID) || length < 6 + uid_length)
		return PN532_ERROR_FRAME;

	*target = (pn532_target_t) { .Number = data[1],
		.ATQA = (data[2] << 8) | data[3], .SAK = data[4],
		.UIDLength = uid_length };
	memcpy(target->UID, &data[6], uid_length);
	return PN532_OK;
}

pn532_error_t pn532_data_exchange(pn532_context_t *pn, const pn532_target_t *target,
	const unsigned char *data, unsigned length,
	unsigned char *response, unsigned response_size, unsigned *presponse_length)
{
	ASSERT(pn != NULL && target != NULL, KERNEL_ERROR_NULL_POINTER);
	ASSERT(data != NULL || length == 0, KERNEL_ERROR_NULL_POINTER);
	if (length > PN532_MAX_DATA - 1 || response_size > PN532_MAX_DATA - 1)
		return PN532_ERROR_FRAME;

	unsigned char params[PN532_MAX_DATA];
	params[0] = target->Number;
	if (length != 0)
		memcpy(&params[1], data, length);

	unsigned char answer[PN532_MAX_DATA];
	unsigned answer_length;
	pn532_error_t error = pn532_command(pn, PN532_CMD_IN_DATA_EXCHANGE, params, length + 1,
		answer, response_size + 1, &answer_length, COMMAND_TIMEOUT);
	if (error != PN532_OK)
		return error;
	if (answer_length < 1)
		return PN532_ERROR_FRAME;

	// status (7.1): bits 0..5 are the error code (0x01 timeout, 0x14 mifare
	// authentication error...)
	pn->Status = answer[0] & 0x3F;
	if (pn->Status != 0)
		return PN532_ERROR_STATUS;

	answer_length--;
	if (answer_length != 0)
		memcpy(response, &answer[1], answer_length);
	if (presponse_length != NULL)
		*presponse_length = answer_length;
	return PN532_OK;
}

pn532_error_t pn532_release(pn532_context_t *pn)
{
	static const unsigned char params[] = { 0x00 };	// all the targets
	unsigned char status;
	unsigned length;
	pn532_error_t error = pn532_command(pn, PN532_CMD_IN_RELEASE, params, sizeof(params),
		&status, 1, &length, COMMAND_TIMEOUT);
	if (error != PN532_OK)
		return error;
	if (length != 1)
		return PN532_ERROR_FRAME;
	pn->Status = status & 0x3F;
	return pn->Status == 0 ? PN532_OK : PN532_ERROR_STATUS;
}

pn532_error_t pn532_rf_field(pn532_context_t *pn, bool on)
{
	// CfgItem 1: RF field; bit 0 = on, bit 1 = auto RFCA
	unsigned char params[] = { 0x01, on ? 0x01 : 0x00 };
	return pn532_command(pn, PN532_CMD_RF_CONFIGURATION, params, sizeof(params),
		NULL, 0, NULL, COMMAND_TIMEOUT);
}

pn532_error_t pn532_mifare_authenticate(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, pn532_mifare_key_t key_type, const unsigned char *key)
{
	ASSERT(target != NULL && key != NULL, KERNEL_ERROR_NULL_POINTER);

	// command, block, key (6), then the last four bytes of the uid
	unsigned char data[2 + 6 + 4];
	data[0] = key_type;
	data[1] = block;
	memcpy(&data[2], key, 6);
	if (target->UIDLength < 4)
		return PN532_ERROR_FRAME;
	memcpy(&data[8], &target->UID[target->UIDLength - 4], 4);
	return pn532_data_exchange(pn, target, data, sizeof(data), NULL, 0, NULL);
}

pn532_error_t pn532_mifare_read(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, unsigned char data[PN532_MIFARE_BLOCK_SIZE])
{
	unsigned char command[] = { MIFARE_CMD_READ, block };
	unsigned length;
	pn532_error_t error = pn532_data_exchange(pn, target, command, sizeof(command),
		data, PN532_MIFARE_BLOCK_SIZE, &length);
	if (error != PN532_OK)
		return error;
	return length == PN532_MIFARE_BLOCK_SIZE ? PN532_OK : PN532_ERROR_FRAME;
}

pn532_error_t pn532_mifare_write(pn532_context_t *pn, const pn532_target_t *target,
	unsigned block, const unsigned char data[PN532_MIFARE_BLOCK_SIZE])
{
	unsigned char command[2 + PN532_MIFARE_BLOCK_SIZE];
	command[0] = MIFARE_CMD_WRITE;
	command[1] = block;
	memcpy(&command[2], data, PN532_MIFARE_BLOCK_SIZE);
	return pn532_data_exchange(pn, target, command, sizeof(command), NULL, 0, NULL);
}

pn532_error_t pn532_ultralight_write(pn532_context_t *pn, const pn532_target_t *target,
	unsigned page, const unsigned char data[4])
{
	unsigned char command[2 + 4];
	command[0] = ULTRALIGHT_CMD_WRITE;
	command[1] = page;
	memcpy(&command[2], data, 4);
	return pn532_data_exchange(pn, target, command, sizeof(command), NULL, 0, NULL);
}
