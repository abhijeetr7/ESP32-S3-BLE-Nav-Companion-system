/*
 * nav_packets.h — BLE companion protocol codec (framing + payload structs)
 *
 * Pure C99, no Arduino/ESP-IDF dependencies, so it can be unit-tested on the
 * host with tools/protocol_test.py (compiled via gcc + ctypes).
 *
 * Mirrors docs/BLE_PROTOCOL.md (protocol version 1). Keep all three in sync:
 *   - this file + nav_packets.c        (firmware)
 *   - app/lib/core/protocol.dart       (companion app)
 *   - tools/protocol_test.py            (conformance test)
 */
#ifndef NAV_PACKETS_H
#define NAV_PACKETS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Constants (spec §3)                                                 */
/* ------------------------------------------------------------------ */

#define NAVC_PROTO_VERSION   0x01u
#define NAVC_MAGIC           0xA7u
/* Fixed header (magic, version, type, len, seq) is 6 bytes; the 2-byte
 * CRC16 trailer goes AFTER the payload so the CRC covers one contiguous
 * block (TYPE, LEN, SEQ, payload). */
#define NAVC_HEADER_SIZE     6u
#define NAVC_TRAILER_SIZE    2u
#define NAVC_MAX_PAYLOAD     72u
#define NAVC_MAX_PACKET      (NAVC_HEADER_SIZE + NAVC_MAX_PAYLOAD + NAVC_TRAILER_SIZE)

#define NAVC_ETA_DEST_INVALID 0xFFFFu

/* Packet types (spec §3.2) */
enum {
    NAVC_PKT_NAV_TURN      = 0x01,
    NAVC_PKT_NAV_STATUS    = 0x02,
    NAVC_PKT_NAV_ROUTE     = 0x03,
    NAVC_PKT_CALL_EVENT    = 0x10,
    NAVC_PKT_MEDIA_INFO    = 0x20,
    NAVC_PKT_MEDIA_POS     = 0x21,
    NAVC_PKT_CMD_TO_DEVICE = 0x30,
    NAVC_PKT_CMD_FROM_DEV  = 0x31,
    NAVC_PKT_DEBUG_MSG     = 0x7E,
    NAVC_PKT_ACK           = 0x7F,
};

/* Field length limits (spec §5-§8) */
#define NAVC_MAX_STREET_LEN   24u
#define NAVC_MAX_STATUS_MSG  40u
#define NAVC_MAX_DEST_LEN    40u
#define NAVC_MAX_NUMBER_LEN  20u
#define NAVC_MAX_NAME_LEN    32u
#define NAVC_MAX_TITLE_LEN   30u
#define NAVC_MAX_ARTIST_LEN  30u
#define NAVC_MAX_DEBUG_LEN   56u

/* ------------------------------------------------------------------ */
/* Value enums (spec §4)                                               */
/* ------------------------------------------------------------------ */

/* Turn type (spec §4.1). Mirrored in protocol.dart and tools/protocol_test.py. */
enum {
    NAVC_TURN_CONTINUE      = 0x00,
    NAVC_TURN_SLIGHT_LEFT   = 0x01,
    NAVC_TURN_LEFT          = 0x02,
    NAVC_TURN_SHARP_LEFT    = 0x03,
    NAVC_TURN_SLIGHT_RIGHT  = 0x04,
    NAVC_TURN_RIGHT         = 0x05,
    NAVC_TURN_SHARP_RIGHT   = 0x06,
    NAVC_TURN_UTURN_LEFT    = 0x07,
    NAVC_TURN_UTURN_RIGHT   = 0x08,
    NAVC_TURN_FORK_LEFT     = 0x10,
    NAVC_TURN_FORK_RIGHT    = 0x11,
    NAVC_TURN_MERGE_LEFT    = 0x12,
    NAVC_TURN_MERGE_RIGHT   = 0x13,
    NAVC_TURN_RAMP_LEFT     = 0x14,
    NAVC_TURN_RAMP_RIGHT   = 0x15,
    NAVC_TURN_ROUNDABOUT    = 0x18,
    NAVC_TURN_ARRIVE        = 0x20,
    NAVC_TURN_DEPART        = 0x21,
    NAVC_TURN_UNKNOWN       = 0xFF,
};

/* NAV_TURN flags (spec §5.1) */
enum {
    NAVC_TURN_F_HAS_NEXT     = 0x01,
    NAVC_TURN_F_HAS_STREET   = 0x02,
    NAVC_TURN_F_FINAL        = 0x04,
    NAVC_TURN_F_ETA_DEST     = 0x08,
};

/* NAV_STATUS state (spec §5.2) */
enum {
    NAVC_NAV_STOPPED    = 0x00,
    NAVC_NAV_ACTIVE     = 0x01,
    NAVC_NAV_REROUTING  = 0x02,
    NAVC_NAV_ARRIVED    = 0x03,
    NAVC_NAV_OFF_ROUTE  = 0x04,
};

/* NAV_STATUS source (spec §5.2) */
enum {
    NAVC_SRC_UNKNOWN   = 0x00,
    NAVC_SRC_GMAPS     = 0x01,
    NAVC_SRC_WAZE      = 0x02,
    NAVC_SRC_MAPBOX    = 0x03,
    NAVC_SRC_GDIR      = 0x04,
    NAVC_SRC_SIM       = 0x05,
};

/* CALL_EVENT state (spec §6) */
enum {
    NAVC_CALL_IDLE     = 0x00,
    NAVC_CALL_RINGING  = 0x01,
    NAVC_CALL_ACTIVE   = 0x02,
};

/* Media playback state (spec §8.1) */
enum {
    NAVC_MEDIA_STOPPED  = 0x00,
    NAVC_MEDIA_PLAYING  = 0x01,
    NAVC_MEDIA_PAUSED   = 0x02,
};

/* Screens (spec §4.3) */
enum {
    NAVC_SCREEN_BOOT   = 0x00,
    NAVC_SCREEN_STATUS = 0x01,
    NAVC_SCREEN_NAV    = 0x02,
    NAVC_SCREEN_CALL   = 0x03,
    NAVC_SCREEN_MUSIC  = 0x04,
};

/* CMD_TO_DEVICE commands (spec §10.1) */
enum {
    NAVC_CMD_PING           = 0x01,
    NAVC_CMD_SET_BRIGHTNESS = 0x02,
    NAVC_CMD_SHOW_SCREEN    = 0x03,
    NAVC_CMD_SET_UNITS      = 0x04,
    NAVC_CMD_SET_CLOCK_24H  = 0x05,
    NAVC_CMD_SET_TIME       = 0x06,
    NAVC_CMD_SNOOZE_NAV     = 0x07,
    NAVC_CMD_REQUEST_STATUS = 0x08,
};

/* CMD_FROM_DEVICE commands (spec §10.2) */
enum {
    NAVC_RCMD_MEDIA_CMD = 0x01,
    NAVC_RCMD_PONG      = 0x02,
    NAVC_RCMD_CALL_CTRL  = 0x03,
    NAVC_RCMD_ACK        = 0x04,
};

/* Media buttons (payload of RCMD_MEDIA_CMD) */
enum {
    NAVC_BTN_PLAYPAUSE = 0x00,
    NAVC_BTN_NEXT      = 0x01,
    NAVC_BTN_PREV      = 0x02,
    NAVC_BTN_VOL_UP    = 0x03,
    NAVC_BTN_VOL_DOWN  = 0x04,
    NAVC_BTN_STOP      = 0x05,
};

/* Call control actions (payload of RCMD_CALL_CTRL) */
enum {
    NAVC_CALL_ACTION_ANSWER  = 0x00,
    NAVC_CALL_ACTION_DECLINE = 0x01,
};

/* ------------------------------------------------------------------ */
/* CRC-16/CCITT-FALSE (spec §3.1): poly 0x1021, init 0xFFFF           */
/* ------------------------------------------------------------------ */

uint16_t navc_crc16(const uint8_t *data, size_t len);

/* ------------------------------------------------------------------ */
/* Framing                                                             */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t  type;      /* NAVC_PKT_*                                   */
    uint8_t  len;       /* payload length, 0..NAVC_MAX_PAYLOAD           */
    uint16_t seq;       /* per-type rolling counter                     */
    const uint8_t *payload; /* points into the input buffer, or NULL    */
} navc_packet_t;

/*
 * Parse and validate one framed packet (magic, version, length, CRC).
 * On success returns NAVC_ERR_OK and fills `out` (payload aliases `data`).
 * On failure returns a NAVC_ERR_* and leaves `out` untouched.
 */
typedef enum {
    NAVC_ERR_OK = 0,
    NAVC_ERR_SHORT,        /* fewer than header bytes, or 8+len != size  */
    NAVC_ERR_MAGIC,
    NAVC_ERR_VERSION,
    NAVC_ERR_PAYLOAD_LEN,  /* LEN > NAVC_MAX_PAYLOAD                     */
    NAVC_ERR_CRC,
} navc_err_t;

navc_err_t navc_parse_packet(const uint8_t *data, size_t size, navc_packet_t *out);

/* Build a framed packet. Returns total size, or 0 if payload too long. */
size_t navc_build_packet(uint8_t *out, size_t cap, uint8_t type, uint16_t seq,
                         const uint8_t *payload, size_t payload_len);

/* ------------------------------------------------------------------ */
/* Payload structs + parsers                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t  turn_type;
    uint8_t  turn_modifier;
    uint8_t  flags;
    uint8_t  turn_seq;
    uint32_t distance_cm;
    uint16_t eta_to_turn_s;
    uint16_t eta_dest_min;   /* NAVC_ETA_DEST_INVALID when not valid */
    uint16_t speed_kmh_x10;
    char     street[NAVC_MAX_STREET_LEN + 1];      /* NUL-terminated copy */
    bool     has_next;
    uint8_t  next_type;
    uint8_t  next_modifier;
} navc_turn_t;

navc_err_t navc_parse_turn(const uint8_t *p, size_t len, navc_turn_t *out);

typedef struct {
    uint8_t state;       /* NAVC_NAV_*            */
    uint8_t source;      /* NAVC_SRC_*           */
    char    msg[NAVC_MAX_STATUS_MSG + 1];
} navc_status_t;

navc_err_t navc_parse_status(const uint8_t *p, size_t len, navc_status_t *out);

typedef struct {
    uint32_t total_distance_cm;
    uint16_t total_time_min;
    char     destination[NAVC_MAX_DEST_LEN + 1];
} navc_route_t;

navc_err_t navc_parse_route(const uint8_t *p, size_t len, navc_route_t *out);

typedef struct {
    uint8_t state;       /* NAVC_CALL_*          */
    char    number[NAVC_MAX_NUMBER_LEN + 1];
    char    name[NAVC_MAX_NAME_LEN + 1];  /* "" when no contact name */
} navc_call_t;

navc_err_t navc_parse_call(const uint8_t *p, size_t len, navc_call_t *out);

typedef struct {
    uint8_t  state;      /* NAVC_MEDIA_*         */
    uint16_t duration_s;
    uint16_t position_s;
    char     title[NAVC_MAX_TITLE_LEN + 1];
    char     artist[NAVC_MAX_ARTIST_LEN + 1];
} navc_media_t;

navc_err_t navc_parse_media_info(const uint8_t *p, size_t len, navc_media_t *out);

typedef struct {
    uint16_t position_s;
    uint16_t duration_s;   /* 0 = keep previous duration */
} navc_media_pos_t;

navc_err_t navc_parse_media_pos(const uint8_t *p, size_t len, navc_media_pos_t *out);

/* Generic command parser: returns cmd + param bytes (up to 4, zero-padded). */
typedef struct {
    uint8_t cmd;
    uint8_t p0, p1, p2, p3;    /* param[0..n-1], rest zero */
} navc_cmd_t;

navc_err_t navc_parse_cmd(const uint8_t *p, size_t len, navc_cmd_t *out);

/*
 * Encode helpers (device → phone only needs these three).
 * All return the wire size or 0 on overflow.
 */
size_t navc_build_media_cmd(uint8_t *out, size_t cap, uint16_t seq, uint8_t button);
size_t navc_build_call_ctrl(uint8_t *out, size_t cap, uint16_t seq, uint8_t action);
size_t navc_build_pong(uint8_t *out, size_t cap, uint16_t seq);

#ifdef __cplusplus
}
#endif

#endif /* NAV_PACKETS_H */
