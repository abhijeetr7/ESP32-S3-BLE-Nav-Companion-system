/*
 * companion_ble.cpp — GATT server for the Nav Companion protocol.
 *
 * Uses NimBLE-Arduino 1.4.x (pinned in platformio.ini). The whole profile
 * is defined by docs/BLE_PROTOCOL.md:
 *
 *   Service 8e7c2dae-c001-4b0d-b516-f5256031a111 "Companion Navigation"
 *     NavData      (c002) phone->device, write      : NAV_TURN/STATUS/ROUTE
 *     CallData     (c003) phone->device, write      : CALL_EVENT
 *     MediaInfo    (c004) phone->device, write      : MEDIA_INFO/MEDIA_POS
 *     MediaCommand (c005) device->phone, read+notify: CMD_FROM_DEVICE
 *     DeviceStatus (c006) device->phone, read+notify: fixed 12-byte block
 *     DeviceCmd    (c007) phone->device, write      : CMD_TO_DEVICE
 *
 * Writes arrive on the NimBLE host task: they are parsed with nav_packets.c
 * and forwarded to the UI event queue (navc_ui_push_event) — LVGL is only
 * ever touched from the Arduino loop (ui tick), never from here.
 */
#include "companion_ble.h"

#include <Arduino.h>

#include <NimBLEDevice.h>

#include "nav_packets.h"
#include "ui.h"

/* --- UUIDs (docs/BLE_PROTOCOL.md §2) --- */
#define UUID_SVC    "8e7c2dae-c001-4b0d-b516-f5256031a111"
#define UUID_NAV    "8e7c2dae-c002-4b0d-b516-f5256031a111"
#define UUID_CALL   "8e7c2dae-c003-4b0d-b516-f5256031a111"
#define UUID_MEDIA  "8e7c2dae-c004-4b0d-b516-f5256031a111"
#define UUID_MCMD   "8e7c2dae-c005-4b0d-b516-f5256031a111"
#define UUID_STATUS "8e7c2dae-c006-4b0d-b516-f5256031a111"
#define UUID_CMD    "8e7c2dae-c007-4b0d-b516-f5256031a111"

#define NAVC_BLE_NAME "NavCompanion S3"

static NimBLEServer *s_server;
static NimBLECharacteristic *s_ch_nav, *s_ch_call, *s_ch_media, *s_ch_mcmd,
                             *s_ch_status, *s_ch_cmd;
static bool s_connected = false;
static uint8_t s_dropped = 0;      /* framing/CRC failures since boot */
static uint16_t s_rcmd_seq = 0;    /* SEQ for CMD_FROM_DEVICE packets */

/* ------------------------------------------------------------------ */
/* helpers                                                            */
/* ------------------------------------------------------------------ */

static bool push_connected(bool connected)
{
    navc_evt_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.kind = NAVC_EVT_CONNECT;
    ev.e.connected = connected;
    return navc_ui_push_event(&ev);
}

/* ------------------------------------------------------------------ */
/* status block (§7)                                                  */
/* ------------------------------------------------------------------ */

static void build_status(uint8_t *b)
{
    uint32_t up = millis() / 1000u;
    b[0] = NAVC_PROTO_VERSION;
    b[1] = NAVC_FW_MAJOR;
    b[2] = NAVC_FW_MINOR;
    b[3] = NAVC_FW_PATCH;
    b[4] = 0xFF;                       /* no battery gauge (USB powered) */
    b[5] = navc_ui_current_screen();
    b[6] = (uint8_t)(up & 0xFFu);      /* uptime_s u16 LE */
    b[7] = (uint8_t)((up >> 8) & 0xFFu);
    b[8] = s_dropped;
    b[9] = (uint8_t)((s_connected ? 0x01 : 0x00) |
                     (navc_ui_nav_active() ? 0x02 : 0x00) |
                     (navc_ui_call_active() ? 0x04 : 0x00) |
                     (navc_ui_media_active() ? 0x08 : 0x00) |
                     (navc_ui_snoozed() ? 0x10 : 0x00));
    b[10] = 0x00;
    b[11] = 0x00;
}

static void publish_status(void)
{
    uint8_t b[12];
    build_status(b);
    s_ch_status->setValue(b, sizeof(b));
    if (s_connected && s_ch_status->getSubscribedCount() > 0) {
        s_ch_status->notify();
    }
}

void navc_ble_notify_status(void)
{
    if (s_ch_status != NULL) {
        publish_status();
    }
}

/* ------------------------------------------------------------------ */
/* server callbacks                                                   */
/* ------------------------------------------------------------------ */

class NavcServerCb : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *srv, ble_gap_conn_desc *desc) override
    {
        (void)srv;
        (void)desc;
        s_connected = true;
        push_connected(true);
        /* keep the profile consistent for the new central */
        publish_status();
    }

    void onDisconnect(NimBLEServer *srv, ble_gap_conn_desc *desc) override
    {
        (void)srv;
        (void)desc;
        s_connected = false;
        push_connected(false);
        NimBLEDevice::startAdvertising();   /* go back on air immediately */
    }

    void onMTUChange(uint16_t mtu, ble_gap_conn_desc *desc) override
    {
        (void)desc;
        (void)mtu;
        /* MTU >= 89 is required for the largest packet (see §2.4); the app
         * requests 185, iOS negotiates automatically. */
    }
};

/* ------------------------------------------------------------------ */
/* write dispatch                                                     */
/* ------------------------------------------------------------------ */

static void handle_packet(const uint8_t *data, size_t len, uint8_t stream)
{
    navc_packet_t pkt;
    navc_err_t e = navc_parse_packet(data, len, &pkt);
    if (e != NAVC_ERR_OK) {
        s_dropped++;
        return;
    }

    navc_evt_t ev;
    memset(&ev, 0, sizeof(ev));

    switch (pkt.type) {
    case NAVC_PKT_NAV_TURN:
        if (navc_parse_turn(pkt.payload, pkt.len, &ev.e.turn) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_TURN;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_NAV_STATUS:
        if (navc_parse_status(pkt.payload, pkt.len, &ev.e.status) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_STATUS;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_NAV_ROUTE:
        if (navc_parse_route(pkt.payload, pkt.len, &ev.e.route) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_ROUTE;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_CALL_EVENT:
        if (navc_parse_call(pkt.payload, pkt.len, &ev.e.call) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_CALL;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_MEDIA_INFO:
        if (navc_parse_media_info(pkt.payload, pkt.len, &ev.e.media) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_MEDIA_INFO;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_MEDIA_POS:
        if (navc_parse_media_pos(pkt.payload, pkt.len, &ev.e.media_pos) == NAVC_ERR_OK) {
            ev.kind = NAVC_EVT_MEDIA_POS;
            navc_ui_push_event(&ev);
        }
        break;

    case NAVC_PKT_CMD_TO_DEVICE: {
        if (navc_parse_cmd(pkt.payload, pkt.len, &ev.e.cmd) == NAVC_ERR_OK) {
            /* PING and REQUEST_STATUS are answered right here; the rest go
             * to the UI (brightness/time/units/screens/snooze). */
            if (ev.e.cmd.cmd == NAVC_CMD_PING) {
                navc_ble_send_pong();
            } else if (ev.e.cmd.cmd == NAVC_CMD_REQUEST_STATUS) {
                publish_status();
            } else {
                ev.kind = NAVC_EVT_CMD;
                navc_ui_push_event(&ev);
            }
        }
        break;
    }

    case NAVC_PKT_DEBUG_MSG:
        if (pkt.len <= sizeof(ev.e.debug.text)) {
            ev.kind = NAVC_EVT_DEBUG;
            ev.e.debug.len = (uint8_t)pkt.len;
            memcpy(ev.e.debug.text, pkt.payload, pkt.len);
            ev.e.debug.text[pkt.len] = '\0';
            navc_ui_push_event(&ev);
        }
        break;

    default:
        /* unknown/reserved types are ignored (forward compat, §3.2) */
        break;
    }
    (void)stream;
}

class NavcCharCb : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *ch, ble_gap_conn_desc *desc) override
    {
        (void)desc;
        std::string v = ch->getValue();
        handle_packet((const uint8_t *)v.data(), v.size(), 0);
    }

    void onRead(NimBLECharacteristic *ch, ble_gap_conn_desc *desc) override
    {
        (void)desc;
        if (ch == s_ch_status) {
            publish_status();
        }
    }
};

/* ------------------------------------------------------------------ */
/* device -> phone                                                     */
/* ------------------------------------------------------------------ */

static bool notify_rcmd(const uint8_t *buf, size_t len)
{
    if (!s_connected || s_ch_mcmd == NULL || s_ch_mcmd->getSubscribedCount() == 0) {
        return false;
    }
    s_ch_mcmd->setValue(buf, len);
    s_ch_mcmd->notify();
    return true;
}

bool navc_ble_send_media_cmd(uint8_t button)
{
    uint8_t buf[NAVC_MAX_PACKET];
    size_t n = navc_build_media_cmd(buf, sizeof(buf), s_rcmd_seq++, button);
    return n > 0 && notify_rcmd(buf, n);
}

bool navc_ble_send_call_ctrl(uint8_t action)
{
    uint8_t buf[NAVC_MAX_PACKET];
    size_t n = navc_build_call_ctrl(buf, sizeof(buf), s_rcmd_seq++, action);
    return n > 0 && notify_rcmd(buf, n);
}

bool navc_ble_send_pong(void)
{
    uint8_t buf[NAVC_MAX_PACKET];
    size_t n = navc_build_pong(buf, sizeof(buf), s_rcmd_seq++);
    return n > 0 && notify_rcmd(buf, n);
}

bool navc_ble_is_connected(void)
{
    return s_connected;
}

/* ------------------------------------------------------------------ */
/* init                                                               */
/* ------------------------------------------------------------------ */

static NimBLECharacteristic *make_ch(NimBLEService *svc, const char *uuid,
                                     uint32_t props, NimBLECharacteristicCallbacks *cb)
{
    NimBLECharacteristic *ch = svc->createCharacteristic(uuid, props);
    ch->setCallbacks(cb);
    return ch;
}

void navc_ble_init(void)
{
    NimBLEDevice::init(NAVC_BLE_NAME);
    NimBLEDevice::setMTU(185);

    s_server = NimBLEDevice::createServer();
    s_server->setCallbacks(new NavcServerCb());

    NimBLEService *svc = s_server->createService(UUID_SVC);

    NavcCharCb *cb = new NavcCharCb();
    s_ch_nav   = make_ch(svc, UUID_NAV,    NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_NR, cb);
    s_ch_call  = make_ch(svc, UUID_CALL,   NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_NR, cb);
    s_ch_media = make_ch(svc, UUID_MEDIA,  NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_NR, cb);
    s_ch_cmd   = make_ch(svc, UUID_CMD,    NIMBLE_PROPERTY::WRITE |
                                          NIMBLE_PROPERTY::WRITE_NR, cb);
    s_ch_mcmd  = make_ch(svc, UUID_MCMD,   NIMBLE_PROPERTY::READ |
                                          NIMBLE_PROPERTY::NOTIFY, cb);
    s_ch_status = make_ch(svc, UUID_STATUS, NIMBLE_PROPERTY::READ |
                                           NIMBLE_PROPERTY::NOTIFY, cb);

    svc->start();

    publish_status();

    NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(UUID_SVC);
    adv->start();
}
