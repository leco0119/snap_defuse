// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "mosaico_peer_session.h"
#include "snap_link.h"

/* Private, zero-initialized, one per two-board link. All calls run on the
 * link task. A BSP session is provisional until both applications agree. */
typedef struct {
    mosaico_peer_session_event_t session;
    uint32_t opened_ms;
    uint32_t closed_ms;
    uint32_t last_send_ms;
    bool active;
    bool counted;
    bool sent;
    bool done;
} snap_dock_t;

void snap_dock_open(snap_dock_t *dock, const snap_link_t *link,
                    const mosaico_peer_session_event_t *event, uint32_t now_ms);
/* True only for the end of a visible, counted dock. */
bool snap_dock_close(snap_dock_t *dock, snap_link_t *link, uint64_t peer_id,
                     uint32_t session_id, uint32_t now_ms);
/* True only on a newly accepted count. Late reconciliation leaves active false. */
bool snap_dock_receive(snap_dock_t *dock, snap_link_t *link,
                       const mosaico_peer_message_t *msg, uint32_t now_ms);
esp_err_t snap_dock_tick(snap_dock_t *dock, const snap_link_t *link, uint32_t now_ms);
