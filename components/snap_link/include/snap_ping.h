// SPDX-License-Identifier: Apache-2.0
#pragma once

/*
 * Ping/pong wire format carried in a mosaico_peer_link APP_DATA payload.
 * Little-endian, fixed 13 bytes, versioned by the magic value.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SNAP_PING_MAGIC 0x31504E53U /* "SNP1" */
#define SNAP_PING_WIRE_SIZE 13U

typedef enum {
    SNAP_PING_KIND_PING = 1,
    SNAP_PING_KIND_PONG = 2,
} snap_ping_kind_t;

typedef struct {
    snap_ping_kind_t kind;
    uint32_t sequence;
    uint32_t timestamp_ms; /* sender clock for PING; echoed sender clock for PONG */
} snap_ping_t;

/** Encode into out (>= SNAP_PING_WIRE_SIZE). Returns bytes written or 0. */
size_t snap_ping_encode(const snap_ping_t *ping, uint8_t *out, size_t out_len);

/** Decode; rejects wrong size, magic or kind. */
bool snap_ping_decode(const uint8_t *data, size_t len, snap_ping_t *out);

#ifdef __cplusplus
}
#endif
