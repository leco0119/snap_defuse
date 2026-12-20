// SPDX-License-Identifier: Apache-2.0
#pragma once

/*
 * Pure-C link state model for Snap & Defuse.
 *
 * No ESP-IDF, FreeRTOS or radio dependencies: the device adapter (app_link)
 * feeds it contact-session and ping events, and the same code runs in host
 * unit tests and the PC simulator.
 *
 * Key rule this model encodes: a partner is learned from a committed magnetic
 * contact and is KEPT after the boards separate. Separation (detach) moves the
 * link to APART, not back to SEARCHING; only a contact with a different board
 * replaces the partner.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Values intentionally match mosaico_edge_t for the four cardinal edges. */
typedef enum {
    SNAP_EDGE_NONE = 0,
    SNAP_EDGE_TOP,
    SNAP_EDGE_RIGHT,
    SNAP_EDGE_BOTTOM,
    SNAP_EDGE_LEFT,
} snap_edge_t;

typedef enum {
    SNAP_PHASE_SEARCHING = 0, /* no partner yet */
    SNAP_PHASE_DOCKED,        /* committed magnetic session with the partner */
    SNAP_PHASE_APART,         /* separated, partner still heard over ESP-NOW */
    SNAP_PHASE_LOST,          /* separated and nothing heard for SNAP_LINK_LOST_MS */
} snap_phase_t;

typedef enum {
    SNAP_CAL_CALIBRATING = 0,
    SNAP_CAL_READY,
    SNAP_CAL_FAILED,
    SNAP_CAL_UNAVAILABLE, /* magnetometers missing or unreadable */
} snap_cal_t;

#define SNAP_LINK_LOST_MS 1500U
#define SNAP_LINK_NEVER UINT32_MAX

/* Edge mask bits, same layout as mosaico_edge_mask_t. */
#define SNAP_EDGE_MASK_TOP    (1U << 0)
#define SNAP_EDGE_MASK_RIGHT  (1U << 1)
#define SNAP_EDGE_MASK_BOTTOM (1U << 2)
#define SNAP_EDGE_MASK_LEFT   (1U << 3)

typedef struct {
    snap_phase_t phase;
    snap_cal_t calibration;
    uint8_t detected_edges; /* edges the local magnetometers currently confirm */
    bool saturated;
    uint64_t self_id;
    uint64_t partner_id;    /* 0 = none */
    /* Last committed dock pose (kept after separation). */
    snap_edge_t local_edge;
    snap_edge_t peer_edge;
    uint16_t rotation;      /* 0 or 180 */
    uint32_t dock_count;    /* committed docks with the current partner */
    uint32_t pings_received;    /* pings/pongs from partner, total */
    uint32_t pings_since_apart; /* received since the last separation */
    uint32_t ms_since_rx;       /* SNAP_LINK_NEVER if nothing received */
    uint32_t apart_ms;          /* time since separation; 0 unless APART/LOST */
    int8_t rssi;
    uint16_t rtt_ms;
} snap_link_view_t;

typedef struct {
    uint64_t self_id;
    uint64_t partner_id;
    bool docked;
    uint32_t docked_session;
    uint32_t manual_session; /* Dedicated wireless link only. Never a physical dock. */
    snap_edge_t local_edge;
    snap_edge_t peer_edge;
    uint16_t rotation;
    uint32_t dock_count;
    uint32_t pings_received;
    uint32_t pings_since_apart;
    bool has_rx;
    uint32_t last_rx_ms;
    bool has_detach;
    uint32_t detach_ms;
    int8_t rssi;
    uint16_t rtt_ms;
    snap_cal_t calibration;
    uint8_t detected_edges;
    bool saturated;
} snap_link_t;

void snap_link_init(snap_link_t *link, uint64_t self_id);

/** Apply one confirmed dock. A repeat of the last peer/session is ignored even after release. */
void snap_link_on_attached(snap_link_t *link, uint64_t peer_id, uint32_t session_id,
                           snap_edge_t local_edge, snap_edge_t peer_edge,
                           uint16_t rotation, uint32_t now_ms);

/** The contact session for this peer/session ended (release or stale). */
void snap_link_on_detached(snap_link_t *link, uint64_t peer_id, uint32_t session_id,
                           uint32_t now_ms);

/** A ping or pong arrived. Returns true if it came from the current partner. */
bool snap_link_on_rx(snap_link_t *link, uint64_t source_id, int8_t rssi, uint32_t now_ms);

/** Record a measured round trip (pong for one of our pings). */
void snap_link_on_rtt(snap_link_t *link, uint64_t source_id, uint32_t rtt_ms);

void snap_link_set_sensor(snap_link_t *link, snap_cal_t calibration,
                          uint8_t detected_edges, bool saturated);

/** Whether pings should be sent (a partner is known). */
bool snap_link_has_partner(const snap_link_t *link);

void snap_link_view(const snap_link_t *link, uint32_t now_ms, snap_link_view_t *out);

/* ---- Text helpers shared by the device UI and the simulator ---- */

const char *snap_edge_name(snap_edge_t edge);
const char *snap_phase_name(snap_phase_t phase);
const char *snap_cal_name(snap_cal_t calibration);

/** "RIGHT > LEFT 0" style pose text. Returns out. */
char *snap_pose_text(snap_edge_t local_edge, snap_edge_t peer_edge, uint16_t rotation,
                     char *out, size_t out_len);

/** "T R B L" with '-' for absent edges, e.g. "- R - -". Returns out. */
char *snap_edges_text(uint8_t mask, char *out, size_t out_len);

/** Last 6 hex digits of a device ID, or "------" for 0. Returns out. */
char *snap_short_id(uint64_t id, char *out, size_t out_len);

#ifdef __cplusplus
}
#endif
