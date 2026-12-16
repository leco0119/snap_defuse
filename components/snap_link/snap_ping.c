// SPDX-License-Identifier: Apache-2.0
#include "snap_ping.h"

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

size_t snap_ping_encode(const snap_ping_t *ping, uint8_t *out, size_t out_len)
{
    if (!ping || !out || out_len < SNAP_PING_WIRE_SIZE ||
            (ping->kind != SNAP_PING_KIND_PING && ping->kind != SNAP_PING_KIND_PONG)) {
        return 0;
    }
    put_u32(out, SNAP_PING_MAGIC);
    out[4] = (uint8_t)ping->kind;
    put_u32(out + 5, ping->sequence);
    put_u32(out + 9, ping->timestamp_ms);
    return SNAP_PING_WIRE_SIZE;
}

bool snap_ping_decode(const uint8_t *data, size_t len, snap_ping_t *out)
{
    if (!data || !out || len != SNAP_PING_WIRE_SIZE || get_u32(data) != SNAP_PING_MAGIC) {
        return false;
    }
    const uint8_t kind = data[4];
    if (kind != SNAP_PING_KIND_PING && kind != SNAP_PING_KIND_PONG) {
        return false;
    }
    out->kind = (snap_ping_kind_t)kind;
    out->sequence = get_u32(data + 5);
    out->timestamp_ms = get_u32(data + 9);
    return true;
}
