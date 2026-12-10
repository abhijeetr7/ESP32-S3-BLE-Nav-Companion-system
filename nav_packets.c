/*
 * nav_packets.c — BLE companion protocol codec implementation.
 *
 * Pure C99 (no platform headers) so tools/protocol_test.py can compile and run
 * it on the host against the golden vectors of docs/BLE_PROTOCOL.md.
 */
#include "nav_packets.h"

#include <string.h>

/* ---------------- CRC-16/CCITT-FALSE ---------------- */

uint16_t navc_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 0x8000u) {
                crc = (uint16_t)((crc << 1) ^ 0x1021u);
            } else {
                crc = (uint16_t)(crc << 1);
            }
        }
    }
    return crc;
}

/* ---------------- little-endian readers ---------------- */

static uint16_t rd_u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* ---------------- framing ---------------- */

navc_err_t navc_parse_packet(const uint8_t *data, size_t size, navc_packet_t *out)
{
    if (size < NAVC_HEADER_SIZE + NAVC_TRAILER_SIZE) {
        return NAVC_ERR_SHORT;
    }
    if (data[0] != NAVC_MAGIC) {
        return NAVC_ERR_MAGIC;
    }
    if (data[1] != NAVC_PROTO_VERSION) {
        return NAVC_ERR_VERSION;
    }
    uint8_t len = data[3];
    if (len > NAVC_MAX_PAYLOAD) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (size != (size_t)NAVC_HEADER_SIZE + len + NAVC_TRAILER_SIZE) {
        return NAVC_ERR_SHORT;
    }
    /* CRC trailer covers the contiguous bytes TYPE..payload: [2 .. 6+len) */
    uint16_t crc = navc_crc16(&data[2], (size_t)4 + len);
    uint16_t recv = rd_u16(&data[NAVC_HEADER_SIZE + len]);
    if (crc != recv) {
        return NAVC_ERR_CRC;
    }
    out->type    = data[2];
    out->len     = len;
    out->seq     = rd_u16(&data[4]);
    out->payload = (len > 0) ? &data[NAVC_HEADER_SIZE] : NULL;
    return NAVC_ERR_OK;
}

size_t navc_build_packet(uint8_t *out, size_t cap, uint8_t type, uint16_t seq,
                         const uint8_t *payload, size_t payload_len)
{
    if (payload_len > NAVC_MAX_PAYLOAD) {
        return 0;
    }
    size_t total = NAVC_HEADER_SIZE + payload_len + NAVC_TRAILER_SIZE;
    if (cap < total) {
        return 0;
    }
    out[0] = NAVC_MAGIC;
    out[1] = NAVC_PROTO_VERSION;
    out[2] = type;
    out[3] = (uint8_t)payload_len;
    wr_u16(&out[4], seq);
    if (payload_len > 0) {
        memcpy(&out[NAVC_HEADER_SIZE], payload, payload_len);
    }
    /* CRC trailer over TYPE, LEN, SEQ, payload = bytes [2 .. 6+len) */
    uint16_t crc = navc_crc16(&out[2], (size_t)4 + payload_len);
    wr_u16(&out[NAVC_HEADER_SIZE + payload_len], crc);
    return total;
}

/* ---------------- string helper: bounded NUL-terminated copy ---------------- */

static navc_err_t copy_str(char *dst, size_t cap, const uint8_t *src, size_t n)
{
    if (n >= cap) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
    return NAVC_ERR_OK;
}

/* ---------------- NAV_TURN (spec §5.1) ---------------- */

navc_err_t navc_parse_turn(const uint8_t *p, size_t len, navc_turn_t *out)
{
    if (len < 15) {
        return NAVC_ERR_SHORT;
    }
    out->turn_type     = p[0];
    out->turn_modifier = p[1];
    out->flags         = p[2];
    out->turn_seq      = p[3];
    out->distance_cm   = rd_u32(&p[4]);
    out->eta_to_turn_s = rd_u16(&p[8]);
    out->eta_dest_min  = rd_u16(&p[10]);
    out->speed_kmh_x10 = rd_u16(&p[12]);

    uint8_t street_len = p[14];
    if (street_len > NAVC_MAX_STREET_LEN) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (len < (size_t)15 + street_len) {
        return NAVC_ERR_SHORT;
    }
    navc_err_t e = copy_str(out->street, sizeof(out->street), &p[15], street_len);
    if (e != NAVC_ERR_OK) {
        return e;
    }

    size_t off = (size_t)15 + street_len;
    out->has_next = (out->flags & NAVC_TURN_F_HAS_NEXT) != 0;
    if (out->has_next) {
        if (len < off + 2) {
            return NAVC_ERR_SHORT;
        }
        out->next_type     = p[off];
        out->next_modifier = p[off + 1];
    } else {
        out->next_type     = NAVC_TURN_UNKNOWN;
        out->next_modifier = 0;
    }
    return NAVC_ERR_OK;
}

/* ---------------- NAV_STATUS (spec §5.2) ---------------- */

navc_err_t navc_parse_status(const uint8_t *p, size_t len, navc_status_t *out)
{
    if (len < 4) {
        return NAVC_ERR_SHORT;
    }
    out->state  = p[0];
    out->source = p[1];
    uint8_t n = p[3];
    if (n > NAVC_MAX_STATUS_MSG) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (len < (size_t)4 + n) {
        return NAVC_ERR_SHORT;
    }
    return copy_str(out->msg, sizeof(out->msg), &p[4], n);
}

/* ---------------- NAV_ROUTE (spec §5.3) ---------------- */

navc_err_t navc_parse_route(const uint8_t *p, size_t len, navc_route_t *out)
{
    if (len < 7) {
        return NAVC_ERR_SHORT;
    }
    out->total_distance_cm = rd_u32(&p[0]);
    out->total_time_min    = rd_u16(&p[4]);
    uint8_t n = p[6];
    if (n > NAVC_MAX_DEST_LEN) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (len < (size_t)7 + n) {
        return NAVC_ERR_SHORT;
    }
    return copy_str(out->destination, sizeof(out->destination), &p[7], n);
}

/* ---------------- CALL_EVENT (spec §6) ---------------- */

navc_err_t navc_parse_call(const uint8_t *p, size_t len, navc_call_t *out)
{
    if (len < 4) {
        return NAVC_ERR_SHORT;
    }
    out->state = p[0];
    uint8_t number_len = p[2];
    uint8_t name_len   = p[3];
    if (number_len > NAVC_MAX_NUMBER_LEN || name_len > NAVC_MAX_NAME_LEN) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (len < (size_t)4 + number_len + name_len) {
        return NAVC_ERR_SHORT;
    }
    navc_err_t e = copy_str(out->number, sizeof(out->number), &p[4], number_len);
    if (e != NAVC_ERR_OK) {
        return e;
    }
    return copy_str(out->name, sizeof(out->name), &p[4 + number_len], name_len);
}

/* ---------------- MEDIA_INFO (spec §8.1) ---------------- */

navc_err_t navc_parse_media_info(const uint8_t *p, size_t len, navc_media_t *out)
{
    if (len < 8) {
        return NAVC_ERR_SHORT;
    }
    out->state      = p[0];
    out->duration_s  = rd_u16(&p[2]);
    out->position_s  = rd_u16(&p[4]);
    uint8_t title_len  = p[6];
    uint8_t artist_len = p[7];
    if (title_len > NAVC_MAX_TITLE_LEN || artist_len > NAVC_MAX_ARTIST_LEN) {
        return NAVC_ERR_PAYLOAD_LEN;
    }
    if (len < (size_t)8 + title_len + artist_len) {
        return NAVC_ERR_SHORT;
    }
    navc_err_t e = copy_str(out->title, sizeof(out->title), &p[8], title_len);
    if (e != NAVC_ERR_OK) {
        return e;
    }
    return copy_str(out->artist, sizeof(out->artist), &p[8 + title_len], artist_len);
}

/* ---------------- MEDIA_POS (spec §8.2) ---------------- */

navc_err_t navc_parse_media_pos(const uint8_t *p, size_t len, navc_media_pos_t *out)
{
    if (len != 4) {
        return NAVC_ERR_SHORT;
    }
    out->position_s = rd_u16(&p[0]);
    out->duration_s = rd_u16(&p[2]);
    return NAVC_ERR_OK;
}

/* ---------------- commands (spec §10) ---------------- */

navc_err_t navc_parse_cmd(const uint8_t *p, size_t len, navc_cmd_t *out)
{
    if (len < 1 || len > 5) {
        return NAVC_ERR_SHORT;
    }
    out->cmd = p[0];
    out->p0  = (len > 1) ? p[1] : 0;
    out->p1  = (len > 2) ? p[2] : 0;
    out->p2  = (len > 3) ? p[3] : 0;
    out->p3  = (len > 4) ? p[4] : 0;
    return NAVC_ERR_OK;
}

/* ---------------- device → phone encoders (spec §10.2) ---------------- */

size_t navc_build_media_cmd(uint8_t *out, size_t cap, uint16_t seq, uint8_t button)
{
    uint8_t payload[2] = { NAVC_RCMD_MEDIA_CMD, button };
    return navc_build_packet(out, cap, NAVC_PKT_CMD_FROM_DEV, seq, payload, sizeof(payload));
}

size_t navc_build_call_ctrl(uint8_t *out, size_t cap, uint16_t seq, uint8_t action)
{
    uint8_t payload[2] = { NAVC_RCMD_CALL_CTRL, action };
    return navc_build_packet(out, cap, NAVC_PKT_CMD_FROM_DEV, seq, payload, sizeof(payload));
}

size_t navc_build_pong(uint8_t *out, size_t cap, uint16_t seq)
{
    uint8_t payload[1] = { NAVC_RCMD_PONG };
    return navc_build_packet(out, cap, NAVC_PKT_CMD_FROM_DEV, seq, payload, sizeof(payload));
}
