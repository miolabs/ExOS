#ifndef EXOS_SUPPORT_NFC_PN532_ECP_H
#define EXOS_SUPPORT_NFC_PN532_ECP_H

// Apple ECP (Enhanced Contactless Polling) for the PN532, and the selection
// of the VAS application (Wallet passes) of a phone.
//
// An iPhone that sees the ECP frame of a VAS reader answers the poll that
// follows without the user opening Wallet. The PN532 does not know the frame,
// it is sent raw (as the open source Home Key readers do).
//
// NOTE: the frame comes from public reverse engineering, not from Apple's
// specification; check it against that when it is available.

#include "pn532.h"

#define PN532_CMD_WRITE_REGISTER 0x08
#define PN532_CMD_IN_COMMUNICATE_THRU 0x42

// what the reader asks the phone for (last byte of the ECP v1 VAS frame)
typedef enum
{
	PN532_ECP_VAS_OR_PAYMENT = 0x00,
	PN532_ECP_VAS_AND_PAYMENT = 0x01,
	PN532_ECP_VAS_ONLY = 0x02,
	PN532_ECP_PAYMENT_ONLY = 0x03,
} pn532_ecp_mode_t;

// sends one ECP frame; the RF field has to be on (pn532_rf_field()).
// Call it before every pn532_read_passive_target(), with a short timeout in
// that one (200 ms or so) for the frame to be repeated
pn532_error_t pn532_ecp_send(pn532_context_t *pn, pn532_ecp_mode_t mode);

// selects the VAS application (OSE.VAS.01) of a target with PN532_SAKF_ISO14443_4.
// response gets the answer without its status word; PN532_ERROR_STATUS if
// that is not 90 00. response_size can be up to PN532_MAX_DATA - 3
pn532_error_t pn532_vas_select(pn532_context_t *pn, const pn532_target_t *target,
	unsigned char *response, unsigned response_size, unsigned *presponse_length);

#endif // EXOS_SUPPORT_NFC_PN532_ECP_H
