// SPDX-License-Identifier: Apache-2.0
#include "include/snap_link.h"

#include <stdio.h>
#include <string.h>

void snap_link_init(snap_link_t *link, uint64_t self_id)
{
    memset(link, 0, sizeof(*link));
    link->self_id = self_id;
    link->rssi = INT8_MIN;
    link->calibration = SNAP_CAL_CALIBRATING;
}

static void reset_partner_stats(snap_link_t *link)
{
    link->dock_count = 0;
    link->pings_received = 0;
    link->pings_since_apart = 0;
    link->has_rx = false;
    link->has_detach = false;
    link->rssi = INT8_MIN;
    link->rtt_ms = 0;
}

void snap_link_on_attached(snap_link_t *link, uint64_t peer_id, uint32_t session_id,
                           snap_edge_t local_edge, snap_edge_t peer_edge,
                           uint16_t rotation, uint32_t now_ms)
{
    if (peer_id == 0 || peer_id == link->self_id || session_id == 0 ||
            (peer_id == link->partner_id && session_id == link->docked_session)) {
        return;
    }
    if (peer_id != link->partner_id) {
        /* Docking with a different board makes it the new partner. */
        link->partner_id = peer_id;
        reset_partner_stats(link);
    }
    link->docked = true;
    link->docked_session = session_id;
    link->local_edge = local_edge;
    link->peer_edge = peer_edge;
    link->rotation = rotation == 180 ? 180 : 0;
    link->dock_count++;
    link->has_detach = false;
    /* A committed handshake is proof the partner is alive right now. */
    link->has_rx = true;
    link->last_rx_ms = now_ms;
}

void snap_link_on_detached(snap_link_t *link, uint64_t peer_id, uint32_t session_id,
                           uint32_t now_ms)
{
    if (!link->docked || peer_id != link->partner_id ||
            session_id != link->docked_session) {
        return; /* stale or unrelated session */
    }
    link->docked = false;
    link->has_detach = true;
    link->detach_ms = now_ms;
    link->pings_since_apart = 0;
}

bool snap_link_on_rx(snap_link_t *link, uint64_t source_id, int8_t rssi, uint32_t now_ms)
{
    if (link->partner_id == 0 || source_id != link->partner_id) {
        return false;
    }
    link->pings_received++;
    if (!link->docked && link->has_detach) {
        link->pings_since_apart++;
    }
    link->has_rx = true;
    link->last_rx_ms = now_ms;
    link->rssi = rssi;
    return true;
}

void snap_link_on_rtt(snap_link_t *link, uint64_t source_id, uint32_t rtt_ms)
{
    if (link->partner_id == 0 || source_id != link->partner_id) {
        return;
    }
    link->rtt_ms = rtt_ms > UINT16_MAX ? UINT16_MAX : (uint16_t)rtt_ms;
}

void snap_link_set_sensor(snap_link_t *link, snap_cal_t calibration,
                          uint8_t detected_edges, bool saturated)
{
    link->calibration = calibration;
    link->detected_edges = detected_edges & 0x0F;
    link->saturated = saturated;
}

bool snap_link_has_partner(const snap_link_t *link)
{
    return link->partner_id != 0;
}

void snap_link_view(const snap_link_t *link, uint32_t now_ms, snap_link_view_t *out)
{
    memset(out, 0, sizeof(*out));
    const uint32_t since_rx = link->has_rx ? (uint32_t)(now_ms - link->last_rx_ms) :
                              SNAP_LINK_NEVER;
    snap_phase_t phase;
    if (link->partner_id == 0) {
        phase = SNAP_PHASE_SEARCHING;
    } else if (link->docked) {
        phase = SNAP_PHASE_DOCKED;
    } else if (since_rx != SNAP_LINK_NEVER && since_rx <= SNAP_LINK_LOST_MS) {
        phase = SNAP_PHASE_APART;
    } else {
        phase = SNAP_PHASE_LOST;
    }
    out->phase = phase;
    out->calibration = link->calibration;
    out->detected_edges = link->detected_edges;
    out->saturated = link->saturated;
    out->self_id = link->self_id;
    out->partner_id = link->partner_id;
    out->local_edge = link->local_edge;
    out->peer_edge = link->peer_edge;
    out->rotation = link->rotation;
    out->dock_count = link->dock_count;
    out->pings_received = link->pings_received;
    out->pings_since_apart = link->pings_since_apart;
    out->ms_since_rx = since_rx;
    out->apart_ms = (phase == SNAP_PHASE_APART || phase == SNAP_PHASE_LOST) &&
                    link->has_detach ? (uint32_t)(now_ms - link->detach_ms) : 0;
    out->rssi = link->rssi;
    out->rtt_ms = link->rtt_ms;
}

const char *snap_edge_name(snap_edge_t edge)
{
    switch (edge) {
    case SNAP_EDGE_TOP:
        return "TOP";
    case SNAP_EDGE_RIGHT:
        return "RIGHT";
    case SNAP_EDGE_BOTTOM:
        return "BOTTOM";
    case SNAP_EDGE_LEFT:
        return "LEFT";
    default:
        return "-";
    }
}

const char *snap_phase_name(snap_phase_t phase)
{
    switch (phase) {
    case SNAP_PHASE_SEARCHING:
        return "SNAP TO PAIR";
    case SNAP_PHASE_DOCKED:
        return "DOCKED";
    case SNAP_PHASE_APART:
        return "APART - LINKED";
    case SNAP_PHASE_LOST:
        return "SIGNAL LOST";
    default:
        return "?";
    }
}

const char *snap_cal_name(snap_cal_t calibration)
{
    switch (calibration) {
    case SNAP_CAL_CALIBRATING:
        return "CALIBRATING";
    case SNAP_CAL_READY:
        return "READY";
    case SNAP_CAL_FAILED:
        return "CAL FAILED";
    case SNAP_CAL_UNAVAILABLE:
        return "NO SENSOR";
    default:
        return "?";
    }
}

char *snap_pose_text(snap_edge_t local_edge, snap_edge_t peer_edge, uint16_t rotation,
                     char *out, size_t out_len)
{
    if (local_edge == SNAP_EDGE_NONE) {
        snprintf(out, out_len, "no dock yet");
    } else {
        snprintf(out, out_len, "%s > %s  %u", snap_edge_name(local_edge),
                 snap_edge_name(peer_edge), (unsigned)rotation);
    }
    return out;
}

char *snap_edges_text(uint8_t mask, char *out, size_t out_len)
{
    snprintf(out, out_len, "%c %c %c %c",
             (mask & SNAP_EDGE_MASK_TOP) ? 'T' : '-',
             (mask & SNAP_EDGE_MASK_RIGHT) ? 'R' : '-',
             (mask & SNAP_EDGE_MASK_BOTTOM) ? 'B' : '-',
             (mask & SNAP_EDGE_MASK_LEFT) ? 'L' : '-');
    return out;
}

char *snap_short_id(uint64_t id, char *out, size_t out_len)
{
    if (id == 0) {
        snprintf(out, out_len, "------");
    } else {
        snprintf(out, out_len, "%06X", (unsigned)(id & 0xFFFFFFU));
    }
    return out;
}
