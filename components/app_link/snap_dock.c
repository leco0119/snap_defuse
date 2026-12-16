// SPDX-License-Identifier: Apache-2.0
#include "snap_dock.h"

/* In the 2026-12-16 captures a side approach paired BOTTOM for up to 280 ms.
 * Use the same hold on BOTH boards, including the TOP end of TOP/BOTTOM. */
#define BOTTOM_HOLD_MS 350U
#define RETRY_MS 100U
#define RECONCILE_MS SNAP_LINK_LOST_MS

/* GAME_EVENT: 'S', 'D', version, kind, little-endian absolute dock count.
 * The radio header carries both device IDs, session and mirrored pose. */
enum { DOCK_READY = 1, DOCK_COUNT, DOCK_ACK, DOCK_WIRE_SIZE = 8 };

static bool settled(const snap_dock_t *dock, uint32_t now)
{
    const mosaico_peer_session_event_t *s = &dock->session;
    return (s->local_edge != MOSAICO_EDGE_BOTTOM && s->peer_edge != MOSAICO_EDGE_BOTTOM) ||
           now - dock->opened_ms >= BOTTOM_HOLD_MS;
}

void snap_dock_open(snap_dock_t *dock, const snap_link_t *link,
                    const mosaico_peer_session_event_t *event, uint32_t now)
{
    if (!event->session_id || !event->peer_id || event->peer_id == link->self_id ||
            (dock->session.session_id == event->session_id && dock->session.peer_id == event->peer_id) ||
            (link->docked_session == event->session_id && link->partner_id == event->peer_id) ||
            link->docked) {
        return;
    }
    *dock = (snap_dock_t){.session = *event, .opened_ms = now, .active = true};
}

bool snap_dock_close(snap_dock_t *dock, snap_link_t *link, uint64_t peer_id,
                     uint32_t session_id, uint32_t now)
{
    if (!dock->active || dock->session.peer_id != peer_id || dock->session.session_id != session_id) {
        return false;
    }
    dock->active = false;
    dock->closed_ms = now;
    if (dock->counted) {
        snap_link_on_detached(link, peer_id, session_id, now);
    }
    return dock->counted;
}

static bool current(const snap_dock_t *dock, uint32_t now)
{
    return dock->session.session_id && (dock->active || now - dock->closed_ms < RECONCILE_MS);
}

bool snap_dock_receive(snap_dock_t *dock, snap_link_t *link,
                       const mosaico_peer_message_t *msg, uint32_t now)
{
    const mosaico_peer_session_event_t *s = &dock->session;
    const uint8_t *p = msg->payload;
    if (!current(dock, now) || msg->type != MOSAICO_PEER_MSG_GAME_EVENT ||
            msg->target_id != link->self_id || msg->source_id != s->peer_id ||
            msg->session_id != s->session_id || msg->local_edge != s->peer_edge ||
            msg->peer_edge != s->local_edge || msg->relative_rotation != s->relative_rotation ||
            msg->payload_len != DOCK_WIRE_SIZE || p[0] != 'S' || p[1] != 'D' || p[2] != 1) {
        return false;
    }
    const uint32_t count = (uint32_t)p[4] | ((uint32_t)p[5] << 8) |
                           ((uint32_t)p[6] << 16) | ((uint32_t)p[7] << 24);
    const bool leader = link->self_id < s->peer_id;
    if (leader) {
        if (p[3] == DOCK_ACK && dock->counted && count == link->dock_count) {
            dock->done = true;
        }
        if (p[3] != DOCK_READY || count || !dock->active || !settled(dock, now) || dock->counted) {
            return false;
        }
    } else {
        if (p[3] != DOCK_COUNT || !count) {
            return false;
        }
        if (dock->counted) {
            if (count == link->dock_count) {
                dock->done = false; /* DOCK_ACK may have been lost. */
            }
            return false;
        }
        if (!dock->sent) {
            return false; /* Never requested this decision. */
        }
    }

    /* Only the lower ID allocates the next count. Repeating its absolute
     * decision also resynchronizes the next dock after a lost exchange. */
    snap_link_on_attached(link, s->peer_id, s->session_id, (snap_edge_t)s->local_edge,
                          (snap_edge_t)s->peer_edge, s->relative_rotation, now);
    if (!leader) {
        link->dock_count = count;
    }
    dock->counted = true;
    dock->sent = false;
    if (!dock->active) {
        /* Release overtook DOCK_COUNT. Keep the last pose without re-docking. */
        snap_link_on_detached(link, s->peer_id, s->session_id, dock->closed_ms);
    }
    return true;
}

esp_err_t snap_dock_tick(snap_dock_t *dock, const snap_link_t *link, uint32_t now)
{
    if (!current(dock, now) || dock->done || (dock->sent && now - dock->last_send_ms < RETRY_MS)) {
        return ESP_OK;
    }
    const mosaico_peer_session_event_t *s = &dock->session;
    const bool leader = link->self_id < s->peer_id;
    if (!dock->counted && (leader || !dock->active || !settled(dock, now))) {
        return ESP_OK;
    }
    const uint8_t kind = !dock->counted ? DOCK_READY : (leader ? DOCK_COUNT : DOCK_ACK);
    const uint32_t count = dock->counted ? link->dock_count : 0;
    const uint8_t wire[DOCK_WIRE_SIZE] = {
        'S', 'D', 1, kind, (uint8_t)count, (uint8_t)(count >> 8),
        (uint8_t)(count >> 16), (uint8_t)(count >> 24),
    };
    dock->last_send_ms = now;
    dock->sent = true;
    const esp_err_t err = mosaico_peer_link_send_broadcast_to(
        MOSAICO_PEER_MSG_GAME_EVENT, s->peer_id, s->session_id, s->local_edge, s->peer_edge,
        s->relative_rotation, wire, sizeof(wire));
    dock->done = kind == DOCK_ACK && err == ESP_OK;
    return err;
}
