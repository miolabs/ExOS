// Apple ECP frame and VAS application selection, on the PN532 driver

#include "pn532_ecp.h"
#include <kernel/panic.h>
#include <string.h>

#define COMMAND_TIMEOUT 1000	// ms
#define ECP_TIMEOUT 30			// ms, to send the frame (nothing answers it)

// registers of the contactless front end (UM0701-02, 8.6.23)
#define REG_CIU_TX_MODE 0x6302		// bit 7: CRC added on transmit
#define REG_CIU_RX_MODE 0x6303		// bit 7: CRC checked on receive
#define REG_CIU_BIT_FRAMING 0x633D	// bits 0..2: bits of the last byte (0 = all)

#define STATUS_TIMEOUT 0x01	// the target did not answer

#define ECP_HEADER 0x6A
#define ECP_VERSION_1 0x01

// ISO 14443-3 CRC_A, low byte first as it is transmitted
static void _crc_a(const unsigned char *data, unsigned length, unsigned char crc[2])
{
	unsigned short value = 0x6363;
	for (unsigned i = 0; i < length; i++)
	{
		unsigned char byte = data[i] ^ (value & 0xFF);
		byte ^= byte << 4;
		value = (value >> 8) ^ (byte << 8) ^ (byte << 3) ^ (byte >> 4);
	}
	crc[0] = value & 0xFF;
	crc[1] = value >> 8;
}

pn532_error_t pn532_ecp_send(pn532_context_t *pn, pn532_ecp_mode_t mode)
{
	ASSERT(pn != NULL, KERNEL_ERROR_NULL_POINTER);

	// a standard type A frame of whole bytes, with our own CRC. NOTE: a card
	// session leaves the CRC of the PN532 on, the registers are set every time
	static const unsigned char raw[] = {
		REG_CIU_TX_MODE >> 8, REG_CIU_TX_MODE & 0xFF, 0x00,
		REG_CIU_RX_MODE >> 8, REG_CIU_RX_MODE & 0xFF, 0x00,
		REG_CIU_BIT_FRAMING >> 8, REG_CIU_BIT_FRAMING & 0xFF, 0x00 };
	pn532_error_t error = pn532_command(pn, PN532_CMD_WRITE_REGISTER, raw, sizeof(raw),
		NULL, 0, NULL, COMMAND_TIMEOUT);
	if (error != PN532_OK)
		return error;

	unsigned char frame[5 + 2] = { ECP_HEADER, ECP_VERSION_1, 0x00, 0x00, mode };
	_crc_a(frame, 5, &frame[5]);

	unsigned char status;
	unsigned length;
	error = pn532_command(pn, PN532_CMD_IN_COMMUNICATE_THRU, frame, sizeof(frame),
		&status, 1, &length, ECP_TIMEOUT);
	// NOTE: nothing answers an ECP frame, and the PN532 (seen with firmware
	// 1.6) then keeps waiting instead of reporting a timeout. The frame is on
	// air long before ours; pn532_command() has aborted the wait
	if (error == PN532_ERROR_TIMEOUT)
		return PN532_OK;
	if (error != PN532_OK)
		return error;
	if (length != 1)
		return PN532_ERROR_FRAME;

	// nothing answers an ECP frame: the timeout is the normal result
	pn->Status = status & 0x3F;
	return (pn->Status == 0 || pn->Status == STATUS_TIMEOUT) ? PN532_OK : PN532_ERROR_STATUS;
}

pn532_error_t pn532_vas_select(pn532_context_t *pn, const pn532_target_t *target,
	unsigned char *response, unsigned response_size, unsigned *presponse_length)
{
	ASSERT(response != NULL || response_size == 0, KERNEL_ERROR_NULL_POINTER);

	static const unsigned char select[] = { 0x00, 0xA4, 0x04, 0x00, 10,
		'O', 'S', 'E', '.', 'V', 'A', 'S', '.', '0', '1', 0x00 };
	unsigned char answer[PN532_MAX_DATA - 1];
	unsigned length;
	if (response_size > sizeof(answer) - 2)
		return PN532_ERROR_FRAME;
	pn532_error_t error = pn532_data_exchange(pn, target, select, sizeof(select),
		answer, response_size + 2, &length);
	if (error != PN532_OK)
		return error;

	// the status word (SW1 SW2) ends the answer
	if (length < 2)
		return PN532_ERROR_FRAME;
	length -= 2;
	if (answer[length] != 0x90 || answer[length + 1] != 0x00)
		return PN532_ERROR_STATUS;

	if (length != 0)
		memcpy(response, answer, length);
	if (presponse_length != NULL)
		*presponse_length = length;
	return PN532_OK;
}
