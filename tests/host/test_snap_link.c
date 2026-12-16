// SPDX-License-Identifier: Apache-2.0
/* Host unit tests for the pure-C link model and ping codec.
 * Build/run: see tests/host/README.md (plain C compiler, no ESP-IDF). */
#include <stdio.h>
#include <string.h>

#include "snap_link.h"
#include "snap_ping.h"

static int failures;
static int checks;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        failures++; \
        fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define SELF 0x0000A1B2C3D4E5F6ULL
#define PEER 0x0000112233445566ULL
#define OTHER 0x0000998877665544ULL

static snap_link_view_t view_at(const snap_link_t *link, uint32_t now)
{
    snap_link_view_t v;
    snap_link_view(link, now, &v);
    return v;
}

static void test_initial_state(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    const snap_link_view_t v = view_at(&link, 1000);
    CHECK(v.phase == SNAP_PHASE_SEARCHING);
    CHECK(v.partner_id == 0);
    CHECK(v.ms_since_rx == SNAP_LINK_NEVER);
    CHECK(v.calibration == SNAP_CAL_CALIBRATING);
    CHECK(!snap_link_has_partner(&link));
}

static void test_rx_ignored_without_partner(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    CHECK(!snap_link_on_rx(&link, PEER, -40, 100));
    CHECK(view_at(&link, 100).pings_received == 0);
}

static void test_attach_learns_partner_and_pose(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 7, SNAP_EDGE_RIGHT, SNAP_EDGE_LEFT, 0, 500);
    const snap_link_view_t v = view_at(&link, 600);
    CHECK(v.phase == SNAP_PHASE_DOCKED);
    CHECK(v.partner_id == PEER);
    CHECK(v.local_edge == SNAP_EDGE_RIGHT);
    CHECK(v.peer_edge == SNAP_EDGE_LEFT);
    CHECK(v.rotation == 0);
    CHECK(v.dock_count == 1);
    CHECK(v.ms_since_rx == 100);
    CHECK(snap_link_has_partner(&link));
}

static void test_attach_rejects_self_and_zero(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, 0, 1, SNAP_EDGE_TOP, SNAP_EDGE_BOTTOM, 0, 10);
    snap_link_on_attached(&link, SELF, 1, SNAP_EDGE_TOP, SNAP_EDGE_BOTTOM, 0, 10);
    CHECK(view_at(&link, 20).phase == SNAP_PHASE_SEARCHING);
}

/* The core question for the game: does the link survive pulling apart? */
static void test_partner_kept_after_separation(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 7, SNAP_EDGE_RIGHT, SNAP_EDGE_LEFT, 0, 1000);
    snap_link_on_detached(&link, PEER, 7, 2000);

    snap_link_view_t v = view_at(&link, 2000);
    CHECK(v.phase == SNAP_PHASE_APART);
    CHECK(v.partner_id == PEER);
    CHECK(v.pings_since_apart == 0);
    CHECK(v.local_edge == SNAP_EDGE_RIGHT); /* last pose retained */

    CHECK(snap_link_on_rx(&link, PEER, -55, 2200));
    CHECK(snap_link_on_rx(&link, PEER, -60, 2400));
    v = view_at(&link, 2500);
    CHECK(v.phase == SNAP_PHASE_APART);
    CHECK(v.pings_since_apart == 2);
    CHECK(v.rssi == -60);
    CHECK(v.apart_ms == 500);
}

static void test_lost_after_silence_and_recovers(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 7, SNAP_EDGE_TOP, SNAP_EDGE_BOTTOM, 0, 0);
    snap_link_on_detached(&link, PEER, 7, 100);
    CHECK(snap_link_on_rx(&link, PEER, -50, 200));
    CHECK(view_at(&link, 200 + SNAP_LINK_LOST_MS).phase == SNAP_PHASE_APART);
    CHECK(view_at(&link, 201 + SNAP_LINK_LOST_MS).phase == SNAP_PHASE_LOST);
    CHECK(snap_link_on_rx(&link, PEER, -50, 5000));
    CHECK(view_at(&link, 5000).phase == SNAP_PHASE_APART);
}

static void test_redock_updates_pose_and_count(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 7, SNAP_EDGE_RIGHT, SNAP_EDGE_LEFT, 0, 0);
    snap_link_on_detached(&link, PEER, 7, 100);
    snap_link_on_attached(&link, PEER, 9, SNAP_EDGE_RIGHT, SNAP_EDGE_RIGHT, 180, 900);
    const snap_link_view_t v = view_at(&link, 900);
    CHECK(v.phase == SNAP_PHASE_DOCKED);
    CHECK(v.dock_count == 2);
    CHECK(v.peer_edge == SNAP_EDGE_RIGHT);
    CHECK(v.rotation == 180);
    CHECK(v.apart_ms == 0);
}

static void test_duplicate_confirmation_is_idempotent(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 9, SNAP_EDGE_LEFT, SNAP_EDGE_LEFT, 180, 100);
    snap_link_on_attached(&link, PEER, 9, SNAP_EDGE_LEFT, SNAP_EDGE_LEFT, 180, 105);
    CHECK(view_at(&link, 105).dock_count == 1);
    snap_link_on_detached(&link, PEER, 9, 120);
    snap_link_on_attached(&link, PEER, 9, SNAP_EDGE_LEFT, SNAP_EDGE_LEFT, 180, 130);
    CHECK(view_at(&link, 130).phase == SNAP_PHASE_APART);
    CHECK(view_at(&link, 130).dock_count == 1);
}

static void test_stale_detach_ignored(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 9, SNAP_EDGE_LEFT, SNAP_EDGE_RIGHT, 0, 0);
    snap_link_on_detached(&link, PEER, 7, 50);    /* old session id */
    snap_link_on_detached(&link, OTHER, 9, 50);   /* wrong peer */
    CHECK(view_at(&link, 60).phase == SNAP_PHASE_DOCKED);
}

static void test_new_board_replaces_partner(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 1, SNAP_EDGE_LEFT, SNAP_EDGE_RIGHT, 0, 0);
    CHECK(snap_link_on_rx(&link, PEER, -40, 10));
    snap_link_on_detached(&link, PEER, 1, 20);
    snap_link_on_attached(&link, OTHER, 2, SNAP_EDGE_TOP, SNAP_EDGE_BOTTOM, 0, 30);
    const snap_link_view_t v = view_at(&link, 40);
    CHECK(v.partner_id == OTHER);
    CHECK(v.dock_count == 1);
    CHECK(v.pings_received == 0);
    CHECK(!snap_link_on_rx(&link, PEER, -40, 50)); /* old partner now ignored */
}

static void test_rtt_only_from_partner(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 1, SNAP_EDGE_LEFT, SNAP_EDGE_RIGHT, 0, 0);
    snap_link_on_rtt(&link, OTHER, 99);
    CHECK(view_at(&link, 0).rtt_ms == 0);
    snap_link_on_rtt(&link, PEER, 12);
    CHECK(view_at(&link, 0).rtt_ms == 12);
    snap_link_on_rtt(&link, PEER, 100000);
    CHECK(view_at(&link, 0).rtt_ms == UINT16_MAX);
}

static void test_clock_wraparound(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_on_attached(&link, PEER, 1, SNAP_EDGE_LEFT, SNAP_EDGE_RIGHT, 0, 0xFFFFFF00U);
    snap_link_on_detached(&link, PEER, 1, 0xFFFFFF80U);
    CHECK(snap_link_on_rx(&link, PEER, -40, 0xFFFFFFF0U));
    const snap_link_view_t v = view_at(&link, 0x00000010U);
    CHECK(v.phase == SNAP_PHASE_APART);
    CHECK(v.ms_since_rx == 0x20);
    CHECK(v.apart_ms == 0x90);
}

static void test_sensor_and_text_helpers(void)
{
    snap_link_t link;
    snap_link_init(&link, SELF);
    snap_link_set_sensor(&link, SNAP_CAL_READY, 0xFF, true);
    const snap_link_view_t v = view_at(&link, 0);
    CHECK(v.calibration == SNAP_CAL_READY);
    CHECK(v.detected_edges == 0x0F);
    CHECK(v.saturated);

    char buf[32];
    CHECK(strcmp(snap_edges_text(SNAP_EDGE_MASK_RIGHT, buf, sizeof(buf)), "- R - -") == 0);
    CHECK(strcmp(snap_pose_text(SNAP_EDGE_RIGHT, SNAP_EDGE_LEFT, 0, buf, sizeof(buf)),
                 "RIGHT > LEFT  0") == 0);
    CHECK(strcmp(snap_pose_text(SNAP_EDGE_NONE, SNAP_EDGE_NONE, 0, buf, sizeof(buf)),
                 "no dock yet") == 0);
    CHECK(strcmp(snap_short_id(0x0000112233445566ULL, buf, sizeof(buf)), "445566") == 0);
    CHECK(strcmp(snap_short_id(0, buf, sizeof(buf)), "------") == 0);
    CHECK(strcmp(snap_phase_name(SNAP_PHASE_APART), "APART - LINKED") == 0);
}

static void test_ping_codec(void)
{
    uint8_t wire[32];
    const snap_ping_t ping = {.kind = SNAP_PING_KIND_PONG, .sequence = 0x01020304,
                              .timestamp_ms = 0xA0B0C0D0};
    const size_t n = snap_ping_encode(&ping, wire, sizeof(wire));
    CHECK(n == SNAP_PING_WIRE_SIZE);
    snap_ping_t out;
    CHECK(snap_ping_decode(wire, n, &out));
    CHECK(out.kind == SNAP_PING_KIND_PONG);
    CHECK(out.sequence == 0x01020304);
    CHECK(out.timestamp_ms == 0xA0B0C0D0);

    CHECK(!snap_ping_decode(wire, n - 1, &out));
    wire[0] ^= 1;
    CHECK(!snap_ping_decode(wire, n, &out));
    wire[0] ^= 1;
    wire[4] = 9;
    CHECK(!snap_ping_decode(wire, n, &out));
    const snap_ping_t bad = {.kind = 7};
    CHECK(snap_ping_encode(&bad, wire, sizeof(wire)) == 0);
    CHECK(snap_ping_encode(&ping, wire, 4) == 0);
}

int main(void)
{
    test_initial_state();
    test_rx_ignored_without_partner();
    test_attach_learns_partner_and_pose();
    test_attach_rejects_self_and_zero();
    test_partner_kept_after_separation();
    test_lost_after_silence_and_recovers();
    test_redock_updates_pose_and_count();
    test_duplicate_confirmation_is_idempotent();
    test_stale_detach_ignored();
    test_new_board_replaces_partner();
    test_rtt_only_from_partner();
    test_clock_wraparound();
    test_sensor_and_text_helpers();
    test_ping_codec();
    if (failures) {
        fprintf(stderr, "%d of %d checks failed\n", failures, checks);
        return 1;
    }
    printf("snap_link: all %d checks passed\n", checks);
    return 0;
}
