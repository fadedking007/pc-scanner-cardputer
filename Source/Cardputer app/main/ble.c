// Bluetooth with the same names and numbers as the Flipper's serial service, so the PC program can't tell the difference.
#include "board.h"
#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <host/ble_hs.h>
#include <host/util/util.h>
#include <nimble/nimble_port.h>
#include <nimble/nimble_port_freertos.h>
#include <esp_random.h>
#include <services/gap/ble_svc_gap.h>
#include <services/gatt/ble_svc_gatt.h>
#include <string.h>

void ble_store_config_init(void);

static StreamBufferHandle_t heard;
static uint8_t said[64];
static uint16_t said_n, link = BLE_HS_CONN_HANDLE_NONE, out_handle;
static volatile uint32_t code;
static uint8_t own_type;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;

// 8fe5b3d5-2e7f-4a98-2a48-7acc60fe0000 and its two parts
static const ble_uuid128_t service = BLE_UUID128_INIT(0, 0, 0xfe, 0x60, 0xcc, 0x7a, 0x48, 0x2a, 0x98, 0x4a, 0x7f, 0x2e, 0xd5, 0xb3, 0xe5, 0x8f);
static const ble_uuid128_t in = BLE_UUID128_INIT(0, 0, 0xfe, 0x62, 0x8e, 0x22, 0x45, 0x41, 0x9d, 0x4c, 0x21, 0xed, 0xae, 0x82, 0xed, 0x19);
static const ble_uuid128_t out = BLE_UUID128_INIT(0, 0, 0xfe, 0x61, 0x8e, 0x22, 0x45, 0x41, 0x9d, 0x4c, 0x21, 0xed, 0xae, 0x82, 0xed, 0x19);

static int on_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt* c, void* arg) {
    if(c->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        for(struct os_mbuf* m = c->om; m; m = SLIST_NEXT(m, om_next)) xStreamBufferSend(heard, m->om_data, m->om_len, 0);
        return 0;
    }
    if(c->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        uint8_t copy[sizeof(said)];
        portENTER_CRITICAL(&lock);
        uint16_t n = said_n;
        memcpy(copy, said, n);
        portEXIT_CRITICAL(&lock);
        return os_mbuf_append(c->om, copy, n) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
    }
    return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &service.u,
     .characteristics =
         (struct ble_gatt_chr_def[]){
             {.uuid = &in.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN},
             {.uuid = &out.u, .access_cb = on_access, .val_handle = &out_handle, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN},
             {0}}},
    {0}};

static void advertise(void);

static int on_gap(struct ble_gap_event* e, void* arg) {
    switch(e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if(e->connect.status) {
            advertise();
            break;
        }
        link = e->connect.conn_handle;
        // Quick, for the speedometer: 7.5 to 15 ms
        struct ble_gap_upd_params fast = {.itvl_min = 6, .itvl_max = 12, .latency = 0, .supervision_timeout = 400};
        ble_gap_update_params(link, &fast);
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        link = BLE_HS_CONN_HANDLE_NONE;
        code = 0;
        advertise();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        code = 0;
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if(e->passkey.params.action == BLE_SM_IOACT_DISP) {
            struct ble_sm_io io = {.action = BLE_SM_IOACT_DISP, .passkey = 100000 + esp_random() % 900000};
            code = io.passkey;
            ble_sm_inject_io(e->passkey.conn_handle, &io);
        }
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        // The PC forgot us, so forget the PC too and start over
        struct ble_gap_conn_desc who;
        if(ble_gap_conn_find(e->repeat_pairing.conn_handle, &who) == 0) ble_store_util_delete_peer(&who.peer_id_addr);
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    default:
        break;
    }
    return 0;
}

static void advertise(void) {
    struct ble_hs_adv_fields f = {.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP};
    const char* name = ble_svc_gap_device_name();
    f.name = (const uint8_t*)name;
    f.name_len = strlen(name);
    f.name_is_complete = 1;
    f.appearance = 0x0080;
    f.appearance_is_present = 1;
    ble_gap_adv_set_fields(&f);
    struct ble_hs_adv_fields more = {.uuids128 = &service, .num_uuids128 = 1, .uuids128_is_complete = 1};
    ble_gap_adv_rsp_set_fields(&more);
    struct ble_gap_adv_params p = {.conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN, .itvl_min = 160, .itvl_max = 240};
    ble_gap_adv_start(own_type, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
}

static void on_sync(void) {
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &own_type);
    advertise();
}

static void host_task(void* arg) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_start(void) {
    heard = xStreamBufferCreate(2048, 1);
    if(nimble_port_init() != ESP_OK) return;
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_gatts_count_cfg(services);
    ble_gatts_add_svcs(services);
    ble_svc_gap_device_name_set("PC Scan Card");
    ble_store_config_init();
    ble_att_set_preferred_mtu(250);
    nimble_port_freertos_init(host_task);
}

size_t air_read(uint8_t* to, size_t max) {
    return heard ? xStreamBufferReceive(heard, to, max, 0) : 0;
}

void ble_say(const char* s, size_t n) {
    if(n > sizeof(said)) n = sizeof(said);
    portENTER_CRITICAL(&lock);
    memcpy(said, s, n);
    said_n = n;
    portEXIT_CRITICAL(&lock);
}

bool ble_connected(void) {
    return link != BLE_HS_CONN_HANDLE_NONE;
}

uint32_t ble_code(void) {
    return code;
}
