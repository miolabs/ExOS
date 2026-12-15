// Bluetooth LE peripheral (support/bluetooth/ble/peripheral.h) on Nordic's
// SoftDevice. Needs a firmware built with EXOS_NRF52_SOFTDEVICE.

#include <support/bluetooth/ble/peripheral.h>
#include <support/nrf52/softdevice.h>
#include <support/nrf52/softdevice/nrf.h>
#include <kernel/thread.h>
#include <kernel/panic.h>
#include <ble.h>
#include <ble_gap.h>
#include <ble_gatts.h>
#include <ble_hci.h>
#include <nrf_error.h>
#include <string.h>

int debug_printf(const char *format, ...);

#define THREAD_STACK 2048
static exos_thread_t _thread;
static unsigned char _stack[THREAD_STACK] __attribute__((aligned(16)));
static void *_service(void *arg);

#define EVENT_SIZE BLE_EVT_LEN_MAX(BLE_GATT_ATT_MTU_DEFAULT)
static uint32_t _event_buffer[(EVENT_SIZE + 3) / 4];	// NOTE: has to be word aligned

static const ble_peripheral_config_t *_config;
static volatile uint16_t _conn = BLE_CONN_HANDLE_INVALID;
static uint8_t _adv_handle = BLE_GAP_ADV_SET_HANDLE_NOT_SET;
static uint8_t _adv_data[BLE_GAP_ADV_SET_DATA_SIZE_MAX];
static uint8_t _scan_data[BLE_GAP_ADV_SET_DATA_SIZE_MAX];

#define ADV_TYPE_FLAGS 0x01
#define ADV_TYPE_128BIT_SERVICE_UUID_COMPLETE 0x07
#define ADV_TYPE_SHORT_LOCAL_NAME 0x08
#define ADV_TYPE_COMPLETE_LOCAL_NAME 0x09
#define ADV_FLAGS_LE_ONLY_GENERAL_DISCOVERABLE 0x06

#define DEFAULT_ADV_INTERVAL 100	// ms

static bool _ok(uint32_t error, const char *what)
{
	if (error == NRF_SUCCESS)
		return true;
	debug_printf("ble: %s failed, error 0x%x\n", what, (unsigned)error);
	return false;
}

// the SoftDevice keeps a table of 128 bit "base" uuids and refers to one of
// ours as an entry of it plus 16 bits (bytes 12 and 13, little endian)
static bool _add_uuid(const gatt_uuid_t *uuid, ble_uuid_t *sd_uuid)
{
	ble_uuid128_t base;
	for (unsigned i = 0; i < 16; i++)
		base.uuid128[i] = uuid->Bytes[15 - i];
	sd_uuid->uuid = base.uuid128[12] | (base.uuid128[13] << 8);
	base.uuid128[12] = base.uuid128[13] = 0;
	return _ok(sd_ble_uuid_vs_add(&base, &sd_uuid->type), "uuid_vs_add");
}

static bool _add_characteristic(uint16_t service, gatt_characteristic_t *ch)
{
	ble_uuid_t uuid;
	if (!_add_uuid(ch->UUID, &uuid))
		return false;
	if (ch->MaxLength == 0 || ch->MaxLength > GATT_CHAR_MAX_LENGTH)
		return false;

	ble_gatts_attr_md_t cccd_md = { .vloc = BLE_GATTS_VLOC_STACK };
	BLE_GAP_CONN_SEC_MODE_SET_OPEN(&cccd_md.read_perm);
	BLE_GAP_CONN_SEC_MODE_SET_OPEN(&cccd_md.write_perm);

	ble_gatts_char_md_t char_md = {
		.char_props.read = (ch->Flags & GATT_CHARF_READ) != 0,
		.char_props.write = (ch->Flags & GATT_CHARF_WRITE) != 0,
		.char_props.write_wo_resp = (ch->Flags & GATT_CHARF_WRITE_NO_RESPONSE) != 0,
		.char_props.notify = (ch->Flags & GATT_CHARF_NOTIFY) != 0,
		.p_cccd_md = (ch->Flags & GATT_CHARF_NOTIFY) ? &cccd_md : NULL };

	ble_gatts_attr_md_t attr_md = { .vloc = BLE_GATTS_VLOC_STACK, .vlen = 1 };
	BLE_GAP_CONN_SEC_MODE_SET_OPEN(&attr_md.read_perm);
	if (ch->Flags & (GATT_CHARF_WRITE | GATT_CHARF_WRITE_NO_RESPONSE))
		BLE_GAP_CONN_SEC_MODE_SET_OPEN(&attr_md.write_perm);
	else
		BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&attr_md.write_perm);

	ble_gatts_attr_t attr = { .p_uuid = &uuid, .p_attr_md = &attr_md,
		.init_len = 0, .max_len = ch->MaxLength };

	ble_gatts_char_handles_t handles;
	if (!_ok(sd_ble_gatts_characteristic_add(service, &char_md, &attr, &handles), "characteristic_add"))
		return false;

	ch->ValueHandle = handles.value_handle;
	ch->CccdHandle = (ch->Flags & GATT_CHARF_NOTIFY) ? handles.cccd_handle : BLE_GATT_HANDLE_INVALID;
	ch->Subscribed = false;
	return true;
}

static bool _advertise()
{
	return _ok(sd_ble_gap_adv_start(_adv_handle, BLE_CONN_CFG_TAG_DEFAULT), "adv_start");
}

static bool _setup_advertising(const ble_peripheral_config_t *config)
{
	// advertising packet: flags and the service (what a central scans for);
	// scan response: the name
	unsigned length = 0;
	_adv_data[length++] = 2;
	_adv_data[length++] = ADV_TYPE_FLAGS;
	_adv_data[length++] = ADV_FLAGS_LE_ONLY_GENERAL_DISCOVERABLE;
	_adv_data[length++] = 1 + 16;
	_adv_data[length++] = ADV_TYPE_128BIT_SERVICE_UUID_COMPLETE;
	for (unsigned i = 0; i < 16; i++)
		_adv_data[length++] = config->ServiceUUID->Bytes[15 - i];

	unsigned name_length = strlen(config->Name);
	unsigned adv_name_length = name_length;
	if (adv_name_length > sizeof(_scan_data) - 2)
		adv_name_length = sizeof(_scan_data) - 2;
	_scan_data[0] = 1 + adv_name_length;
	_scan_data[1] = (adv_name_length == name_length) ? ADV_TYPE_COMPLETE_LOCAL_NAME : ADV_TYPE_SHORT_LOCAL_NAME;
	memcpy(&_scan_data[2], config->Name, adv_name_length);

	// NOTE: the SoftDevice keeps pointers to the data, not a copy
	static ble_gap_adv_data_t data;
	data = (ble_gap_adv_data_t) {
		.adv_data = { .p_data = _adv_data, .len = length },
		.scan_rsp_data = { .p_data = _scan_data, .len = 2 + adv_name_length } };

	unsigned interval = config->AdvertisingInterval != 0 ? config->AdvertisingInterval : DEFAULT_ADV_INTERVAL;
	ble_gap_adv_params_t params = {
		.properties.type = BLE_GAP_ADV_TYPE_CONNECTABLE_SCANNABLE_UNDIRECTED,
		.interval = (interval * 8) / 5,	// units of 0.625 ms
		.duration = 0,	// until a central connects
		.filter_policy = BLE_GAP_ADV_FP_ANY,
		.primary_phy = BLE_GAP_PHY_1MBPS };
	return _ok(sd_ble_gap_adv_set_configure(&_adv_handle, &data, &params), "adv_set_configure");
}

bool ble_peripheral_start(const ble_peripheral_config_t *config)
{
	ASSERT(config != NULL && config->Name != NULL && config->ServiceUUID != NULL, KERNEL_ERROR_NULL_POINTER);
	ASSERT(config->Characteristics != NULL || config->CharacteristicCount == 0, KERNEL_ERROR_NULL_POINTER);
	if (_config != NULL)
		return false;

	// NOTE: default configuration (one link as peripheral, default attribute
	// table). The SoftDevice says here how much RAM that takes
	uint32_t ram_start = EXOS_NRF52_SOFTDEVICE_RAM_START;
	uint32_t error = sd_ble_enable(&ram_start);
	if (error == NRF_ERROR_NO_MEM)
	{
		debug_printf("ble: the SoftDevice needs RAM up to 0x%x, it has up to 0x%x (EXOS_NRF52_SOFTDEVICE_RAM)\n",
			(unsigned)ram_start, (unsigned)EXOS_NRF52_SOFTDEVICE_RAM_START);
		return false;
	}
	if (!_ok(error, "ble_enable"))
		return false;

	ble_gap_conn_sec_mode_t name_perm;
	BLE_GAP_CONN_SEC_MODE_SET_NO_ACCESS(&name_perm);	// not writable by the central
	if (!_ok(sd_ble_gap_device_name_set(&name_perm, (const uint8_t *)config->Name, strlen(config->Name)), "device_name_set"))
		return false;

	ble_uuid_t uuid;
	uint16_t service;
	if (!_add_uuid(config->ServiceUUID, &uuid) ||
		!_ok(sd_ble_gatts_service_add(BLE_GATTS_SRVC_TYPE_PRIMARY, &uuid, &service), "service_add"))
		return false;
	for (unsigned i = 0; i < config->CharacteristicCount; i++)
	{
		if (!_add_characteristic(service, &config->Characteristics[i]))
			return false;
	}

	if (!_setup_advertising(config))
		return false;

	_config = config;
	exos_thread_create(&_thread, 1, _stack, THREAD_STACK, _service, NULL);
	return _advertise();
}

bool ble_peripheral_is_connected(void)
{
	return _conn != BLE_CONN_HANDLE_INVALID;
}

bool ble_peripheral_set_value(gatt_characteristic_t *ch, const void *data, unsigned length)
{
	ASSERT(ch != NULL && (data != NULL || length == 0), KERNEL_ERROR_NULL_POINTER);
	if (_config == NULL || length > ch->MaxLength)
		return false;

	ble_gatts_value_t value = { .len = length, .p_value = (uint8_t *)data };
	return sd_ble_gatts_value_set(BLE_CONN_HANDLE_INVALID, ch->ValueHandle, &value) == NRF_SUCCESS;
}

bool ble_peripheral_notify(gatt_characteristic_t *ch, const void *data, unsigned length)
{
	if (!ble_peripheral_set_value(ch, data, length))
		return false;

	uint16_t conn = _conn;
	if (conn == BLE_CONN_HANDLE_INVALID || !ch->Subscribed)
		return false;

	uint16_t hvx_length = length;
	ble_gatts_hvx_params_t params = { .handle = ch->ValueHandle,
		.type = BLE_GATT_HVX_NOTIFICATION, .p_len = &hvx_length, .p_data = (const uint8_t *)data };
	return sd_ble_gatts_hvx(conn, &params) == NRF_SUCCESS;
}

static gatt_characteristic_t *_find(uint16_t handle, bool *pcccd)
{
	for (unsigned i = 0; i < _config->CharacteristicCount; i++)
	{
		gatt_characteristic_t *ch = &_config->Characteristics[i];
		if (handle == ch->ValueHandle)
		{
			*pcccd = false;
			return ch;
		}
		if (handle == ch->CccdHandle && handle != BLE_GATT_HANDLE_INVALID)
		{
			*pcccd = true;
			return ch;
		}
	}
	return NULL;
}

static void _unsubscribe_all()
{
	for (unsigned i = 0; i < _config->CharacteristicCount; i++)
		_config->Characteristics[i].Subscribed = false;
}

static void _handle(const ble_evt_t *evt)
{
	const ble_peripheral_handler_t *handler = _config->Handler;
	uint16_t conn = evt->evt.common_evt.conn_handle;	// NOTE: same place in the gap, gatts and gattc events

	switch(evt->header.evt_id)
	{
		case BLE_GAP_EVT_CONNECTED:
			_conn = evt->evt.gap_evt.conn_handle;
			_unsubscribe_all();
			if (handler != NULL && handler->Connected != NULL)
				handler->Connected();
			break;

		case BLE_GAP_EVT_DISCONNECTED:
			_conn = BLE_CONN_HANDLE_INVALID;
			_unsubscribe_all();
			if (handler != NULL && handler->Disconnected != NULL)
				handler->Disconnected();
			_advertise();
			break;

		// what a central may ask for, and has to be answered:
		case BLE_GAP_EVT_SEC_PARAMS_REQUEST:	// pairing
			sd_ble_gap_sec_params_reply(conn, BLE_GAP_SEC_STATUS_PAIRING_NOT_SUPP, NULL, NULL);
			break;
		case BLE_GAP_EVT_PHY_UPDATE_REQUEST:
		{
			static const ble_gap_phys_t phys = { .tx_phys = BLE_GAP_PHY_AUTO, .rx_phys = BLE_GAP_PHY_AUTO };
			sd_ble_gap_phy_update(conn, &phys);
			break;
		}
		case BLE_GAP_EVT_DATA_LENGTH_UPDATE_REQUEST:
			sd_ble_gap_data_length_update(conn, NULL, NULL);
			break;
		case BLE_GATTS_EVT_EXCHANGE_MTU_REQUEST:
			sd_ble_gatts_exchange_mtu_reply(conn, BLE_GATT_ATT_MTU_DEFAULT);
			break;
		case BLE_GATTS_EVT_SYS_ATTR_MISSING:	// no stored subscriptions (no bonding)
			sd_ble_gatts_sys_attr_set(conn, NULL, 0, 0);
			break;

		case BLE_GATTS_EVT_WRITE:
		{
			const ble_gatts_evt_write_t *write = &evt->evt.gatts_evt.params.write;
			bool cccd;
			gatt_characteristic_t *ch = _find(write->handle, &cccd);
			if (ch == NULL)
				break;
			if (cccd)
			{
				ch->Subscribed = (write->len >= 1) && (write->data[0] & BLE_GATT_HVX_NOTIFICATION);
				if (handler != NULL && handler->Subscribed != NULL)
					handler->Subscribed(ch, ch->Subscribed);
			}
			else if (handler != NULL && handler->Written != NULL)
			{
				handler->Written(ch, write->data, write->len);
			}
			break;
		}

		case BLE_GATTS_EVT_TIMEOUT:
		case BLE_GATTC_EVT_TIMEOUT:
			sd_ble_gap_disconnect(conn, BLE_HCI_REMOTE_USER_TERMINATED_CONNECTION);
			break;
	}
}

static void *_service(void *arg)
{
	event_t *event = nrf52_softdevice_event();
	while (1)
	{
		// NOTE: the timeout only covers an event that could have been missed
		exos_event_wait(event, 1000);
		while (1)
		{
			uint16_t length = sizeof(_event_buffer);
			if (sd_ble_evt_get((uint8_t *)_event_buffer, &length) != NRF_SUCCESS)
				break;
			_handle((const ble_evt_t *)_event_buffer);
		}
	}
	return NULL;
}
