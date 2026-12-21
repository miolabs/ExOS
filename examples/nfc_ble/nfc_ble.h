#ifndef EXAMPLES_NFC_BLE_H
#define EXAMPLES_NFC_BLE_H

// Bluetooth LE service of the nfc_ble example (the iPad app in
// examples/nfc_ble/ios uses the same numbers).
//
//   service  7A3E0001-5C1B-4F0A-9D2E-6B8C4E1F2A90
//   tag      7A3E0002-5C1B-4F0A-9D2E-6B8C4E1F2A90   read, notify
//
// The value of "tag" describes the tag that is on the reader:
//
//   byte 0      state: 0 = no tag, 1 = tag present
//   byte 1      SAK (type of tag, see PN532_SAK_xxx)
//   byte 2..3   ATQA, high byte first
//   byte 4      length of the id (4, 7 or 10)
//   byte 5...   id
//   then        flags (NFC_BLE_TAGF_xxx)
//
// With no tag only byte 0 is sent.

#define NFC_BLE_NAME "ExOS NFC"

#define NFC_BLE_UUID(n) { { 0x7A, 0x3E, 0x00, n, 0x5C, 0x1B, 0x4F, 0x0A, \
	0x9D, 0x2E, 0x6B, 0x8C, 0x4E, 0x1F, 0x2A, 0x90 } }
#define NFC_BLE_SERVICE_UUID NFC_BLE_UUID(0x01)
#define NFC_BLE_TAG_UUID NFC_BLE_UUID(0x02)

#define NFC_BLE_STATE_NO_TAG 0
#define NFC_BLE_STATE_TAG 1

// an iPhone / Apple Watch: it accepted the selection of its Wallet passes
// (VAS) application. Only a firmware built with NFC_READER_VAS looks for it
#define NFC_BLE_TAGF_WALLET (1<<0)

#define NFC_BLE_TAG_MAX_LENGTH (5 + 10 + 1)

#endif // EXAMPLES_NFC_BLE_H
