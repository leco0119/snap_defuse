// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mosaico_peer_session.h"
#include "snap_dock.h"
#include "snap_mag.h"

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #x); \
    exit(EXIT_FAILURE); \
} } while (0)

typedef struct {
    snap_link_t model;
    snap_dock_t dock;
    mosaico_peer_message_t wire;
    unsigned frames;
    unsigned attaches, detaches;
} board_t;

static board_t boards[2];

static void init_pair(void)
{
    memset(boards, 0, sizeof(boards));
    snap_link_init(&boards[0].model, 0x020000000001ULL);
    snap_link_init(&boards[1].model, 0x020000000002ULL);
}

static void record_dock(board_t *b)
{
    b->attaches++;
    printf("accepted %u %08x %u %u %u\n", (unsigned)(b - boards), b->model.docked_session,
           (unsigned)b->model.local_edge, (unsigned)b->model.peer_edge, (unsigned)b->model.rotation);
}

static void open_one(unsigned i, uint32_t id, mosaico_edge_t local, mosaico_edge_t peer,
                     uint16_t rotation, uint32_t now)
{
    board_t *b = &boards[i];
    const mosaico_peer_session_event_t ev = {
        .type = MOSAICO_PEER_SESSION_EVENT_ATTACHED, .peer_id = boards[1 - i].model.self_id,
        .session_id = id, .local_edge = local, .peer_edge = peer, .relative_rotation = rotation,
    };
    snap_dock_open(&b->dock, &b->model, &ev, now);
}

static void close_one(unsigned i, uint32_t id, uint32_t now)
{
    board_t *b = &boards[i];
    if (snap_dock_close(&b->dock, &b->model, boards[1 - i].model.self_id, id, now)) {
        b->detaches++;
    }
}

/* The only substitute is the ESP-NOW transport. Capture one datagram per
 * endpoint per 10 ms link task cycle, including the actual wire payload. */
static unsigned sender;

esp_err_t mosaico_peer_link_send_broadcast_to(
    mosaico_peer_message_type_t type, uint64_t target, uint32_t session_id,
    mosaico_edge_t local, mosaico_edge_t peer, uint16_t rotation,
    const void *payload, size_t len)
{
    board_t *b = &boards[sender];
    CHECK(len <= sizeof(b->wire.payload));
    b->wire = (mosaico_peer_message_t){
        .type = type, .source_id = b->model.self_id, .target_id = target,
        .session_id = session_id, .local_edge = local, .peer_edge = peer,
        .relative_rotation = rotation, .payload_len = (uint8_t)len,
    };
    memcpy(b->wire.payload, payload, len);
    b->frames++;
    return ESP_OK;
}

static void deliver(unsigned i, const mosaico_peer_message_t *frame, uint32_t now)
{
    board_t *b = &boards[i];
    if (snap_dock_receive(&b->dock, &b->model, frame, now)) {
        record_dock(b);
    }
}

static void step(uint32_t now, unsigned drop_mask)
{
    for (sender = 0; sender < 2; ++sender) {
        board_t *b = &boards[sender];
        const unsigned before = b->frames;
        CHECK(snap_dock_tick(&b->dock, &b->model, now) == ESP_OK);
        if (b->frames > before && !(drop_mask & (1U << sender))) {
            deliver(1 - sender, &b->wire, now);
        }
    }
}

static void run_for(uint32_t from, uint32_t duration)
{
    for (uint32_t i = 0; i < duration; i += 10) {
        step(from + i, 0);
    }
}

static void same_edge(mosaico_edge_t edge, uint32_t id, uint32_t now)
{
    open_one(0, id, edge, edge, 180, now);
    open_one(1, id, edge, edge, 180, now);
}

static void test_one_sided_and_short_docks(void)
{
    init_pair();
    open_one(0, 0x1001U, MOSAICO_EDGE_BOTTOM, MOSAICO_EDGE_BOTTOM, 180, 100);
    close_one(0, 0x1001U, 110);
    CHECK(boards[0].model.dock_count == 0 && boards[0].model.partner_id == 0);
    same_edge(MOSAICO_EDGE_BOTTOM, 0x1002U, 200);
    run_for(200, 280);
    close_one(0, 0x1002U, 480);
    close_one(1, 0x1002U, 480);
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(boards[i].model.dock_count == 0 && boards[i].model.partner_id == 0);
        CHECK(boards[i].attaches == 0 && boards[i].detaches == 0);
    }
    same_edge(MOSAICO_EDGE_RIGHT, 21, 500);
    run_for(500, 100);
    close_one(0, 21, 600);
    close_one(1, 21, 600);
    same_edge(MOSAICO_EDGE_BOTTOM, 22, 700);
    run_for(700, 180);
    close_one(0, 22, 880);
    close_one(1, 22, 880);
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(!boards[i].model.docked && boards[i].model.dock_count == 1);
        CHECK(boards[i].model.local_edge == SNAP_EDGE_RIGHT);
        CHECK(boards[i].model.detach_ms == 600 && boards[i].detaches == 1);
    }
}

static void test_peer_required_and_no_stale_revival(void)
{
    init_pair();
    open_one(0, 1, MOSAICO_EDGE_LEFT, MOSAICO_EDGE_LEFT, 180, 100);
    run_for(100, 600);
    CHECK(!boards[0].model.partner_id && !boards[1].model.partner_id);
    open_one(1, 1, MOSAICO_EDGE_LEFT, MOSAICO_EDGE_LEFT, 180, 700);
    step(700, 2); /* drop first request */
    const mosaico_peer_message_t request = boards[1].wire;
    mosaico_peer_message_t bad = request;
    bad.peer_edge = MOSAICO_EDGE_RIGHT;
    deliver(0, &bad, 710);
    bad = request;
    bad.target_id++;
    deliver(0, &bad, 720);
    bad = request;
    bad.session_id++;
    deliver(0, &bad, 730);
    bad = request;
    bad.payload_len = 1;
    deliver(0, &bad, 740);
    CHECK(!boards[0].model.partner_id);
    run_for(750, 150);
    CHECK(boards[0].model.docked && boards[1].model.docked);
    const mosaico_peer_message_t first = boards[0].wire;
    deliver(1, &first, 910);
    close_one(0, 1, 920);
    close_one(1, 1, 920);
    deliver(0, &request, 930);
    deliver(1, &first, 930);
    CHECK(!boards[1].model.docked && boards[1].attaches == 1);
    same_edge(MOSAICO_EDGE_RIGHT, 2, 950);
    deliver(1, &first, 951);
    run_for(960, 250);
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(boards[i].model.docked && boards[i].model.dock_count == 2);
        CHECK(boards[i].model.local_edge == SNAP_EDGE_RIGHT);
        CHECK(boards[i].attaches == 2 && boards[i].detaches == 1);
    }
}

static void test_bottom_requires_both_peers_stable(void)
{
    init_pair();
    const uint32_t first = UINT32_MAX - 200;
    open_one(0, 7, MOSAICO_EDGE_BOTTOM, MOSAICO_EDGE_TOP, 0, first);
    open_one(1, 7, MOSAICO_EDGE_TOP, MOSAICO_EDGE_BOTTOM, 0, first + 40);
    run_for(first + 40, 350);
    CHECK(!boards[0].model.docked && !boards[1].model.docked);
    run_for(first + 390, 100);
    CHECK(boards[0].model.dock_count == 1 && boards[1].model.dock_count == 1);
    CHECK(boards[0].model.local_edge == SNAP_EDGE_BOTTOM);
    CHECK(boards[1].model.local_edge == SNAP_EDGE_TOP);
}

static void test_release_overtakes_decision(void)
{
    init_pair();
    same_edge(MOSAICO_EDGE_RIGHT, 11, 0);
    step(0, 0);
    step(10, 1); /* drop first authoritative decision */
    CHECK(boards[0].model.dock_count == 1 && boards[1].model.dock_count == 0);
    close_one(0, 11, 20);
    close_one(1, 11, 25);
    run_for(30, 300);
    CHECK(boards[1].model.dock_count == 1 && !boards[1].model.docked);
    CHECK(boards[0].model.dock_count == 1 && !boards[0].model.docked);
    const unsigned frames = boards[0].frames;
    run_for(330, 300);
    CHECK(boards[0].frames == frames);
}

static void test_next_dock_recovers_missed_decision(void)
{
    init_pair();
    same_edge(MOSAICO_EDGE_LEFT, 1, 0);
    step(0, 0);
    step(10, 1);
    close_one(0, 1, 20);
    close_one(1, 1, 25);
    const mosaico_peer_message_t old = boards[0].wire;
    deliver(1, &old, 2000);
    CHECK(boards[1].model.dock_count == 0);
    same_edge(MOSAICO_EDGE_LEFT, 2, 2100);
    run_for(2100, 300);
    CHECK(boards[0].model.dock_count == 2 && boards[1].model.dock_count == 2);
}

/* Replay either the pre-fix BSP session events or the two classified sensor
 * streams. In sensor mode only, regenerate sessions through the real BSP.
 * These are two separate experiments to isolate the guard and the protocol. */
typedef struct {
    snap_mag_t mag;
    mosaico_mag_presence_tracker_t original;
    mosaico_mag_presence_tracker_t guarded;
    mosaico_peer_session_manager_t sessions;
    unsigned index;
    uint32_t clock;
} sensor_t;

static sensor_t sensors[2];

static void session_event(const mosaico_peer_session_event_t *ev, void *ctx)
{
    sensor_t *b = ctx;
    unsigned i = b->index;
    if (ev->type == MOSAICO_PEER_SESSION_EVENT_SEND) {
        const mosaico_peer_message_t message = {
            .type = ev->message_type, .source_id = boards[i].model.self_id,
            .target_id = ev->target_id, .session_id = ev->session_id,
            .local_edge = ev->local_edge, .peer_edge = ev->peer_edge,
            .relative_rotation = ev->relative_rotation,
        };
        esp_err_t ret = mosaico_peer_session_receive(&sensors[1 - i].sessions, &message, b->clock);
        if (ret != ESP_OK) {
            printf("rejected %u %08x\n", i, ev->session_id);
        }
    } else if (ev->type == MOSAICO_PEER_SESSION_EVENT_ATTACHED) {
        open_one(i, ev->session_id, ev->local_edge, ev->peer_edge,
                 ev->relative_rotation, b->clock);
    } else {
        close_one(i, ev->session_id, b->clock);
    }
}

static void presence_event(const mosaico_mag_presence_event_t *ev, void *ctx)
{
    const bool contact = ev->type == MOSAICO_MAG_PRESENCE_CONTACT;
    sensor_t *b = ctx;
    printf("guarded %u %u %u %u\n", b->index, (unsigned)contact, (unsigned)ev->edge, b->clock);
    if (contact) {
        CHECK(mosaico_peer_session_local_contact(&b->sessions, ev->edge, 0, b->clock) == ESP_OK);
    } else {
        CHECK(mosaico_peer_session_local_release(&b->sessions, ev->edge, b->clock) == ESP_OK);
    }
}

static void original_event(const mosaico_mag_presence_event_t *ev, void *ctx)
{
    const sensor_t *b = ctx;
    printf("original %u %u %u %u\n", b->index, (unsigned)(ev->type == MOSAICO_MAG_PRESENCE_CONTACT),
           (unsigned)ev->edge, b->clock);
}

static void init_sensors(void)
{
    init_pair();
    for (unsigned i = 0; i < 2; ++i) {
        sensor_t *b = &sensors[i];
        b->index = i;
        CHECK(snap_mag_init(&b->mag) == ESP_OK);
        CHECK(mosaico_mag_presence_tracker_init(&b->original, NULL, original_event, b) == ESP_OK);
        CHECK(mosaico_mag_presence_tracker_init(&b->guarded, NULL, presence_event, b) == ESP_OK);
        CHECK(mosaico_peer_session_init(&b->sessions, boards[i].model.self_id, NULL,
                                        session_event, b) == ESP_OK);
    }
}

static void test_sustained_bottom_pair(void)
{
    /* Two BSP bottom capture centroids, with their original Ry references.
     * Exercise sensor filtering -> presence -> BSP sessions -> counted dock. */
    const mosaico_mag_sample_t idle[2] = {
        {.left = {true, -999, INT16_MIN, 309}, .right = {true, -349, 38, 0}},
        {.left = {true, -620, INT16_MIN, -73}, .right = {true, -481, 183, 0}},
    };
    const mosaico_mag_sample_t bottom[2] = {
        {.left = {true, -885, 663, 586}, .right = {true, -548, 333, 0}},
        {.left = {true, -549, 601, 347}, .right = {true, -302, 472, 0}},
    };
    init_sensors();
    for (uint32_t now = 0; now < 5000; now += 10) {
        sensors[0].clock = sensors[1].clock = now;
        for (unsigned i = 0; i < 2; ++i) {
            sensor_t *s = &sensors[i];
            mosaico_peer_session_tick(&s->sessions, now);
            if (now % 50 == 0) {
                mosaico_mag_sample_t sample = now >= 1000 && now < 3500 ? bottom[i] : idle[i];
                sample.timestamp_ms = now;
                mosaico_mag_classification_t r;
                CHECK(snap_mag_process(&s->mag, &sample, &r) == ESP_OK);
                CHECK(mosaico_mag_presence_tracker_process(&s->guarded, &r) == ESP_OK);
            }
            if (now == 2500) {
                CHECK(boards[i].model.docked && boards[i].model.dock_count == 1);
                CHECK(boards[i].model.local_edge == SNAP_EDGE_BOTTOM);
                CHECK(boards[i].model.peer_edge == SNAP_EDGE_BOTTOM && boards[i].model.rotation == 180);
            }
        }
        step(now, 0);
    }
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(boards[i].attaches == 1 && boards[i].detaches == 1 && !boards[i].model.docked);
    }
}

static void replay(void)
{
    init_sensors();
    unsigned cursor = 0, at, i, value, a;
    int b, c;
    char kind;
    unsigned rows = 0;
    while (scanf("%u %u %c %x %u %d %d", &at, &i, &kind, &value, &a, &b, &c) == 7) {
        CHECK(i < 2 && at < 3600000);
        while (cursor < at) {
            sensors[0].clock = sensors[1].clock = cursor;
            mosaico_peer_session_tick(&sensors[0].sessions, cursor);
            mosaico_peer_session_tick(&sensors[1].sessions, cursor);
            step(cursor, 0);
            cursor += 10;
        }
        sensors[0].clock = sensors[1].clock = at;
        if (kind == 'A') {
            open_one(i, value, (mosaico_edge_t)a, (mosaico_edge_t)b, (uint16_t)c, at);
        } else if (kind == 'D') {
            close_one(i, value, at);
        } else {
            CHECK(kind == 'M');
            sensor_t *s = &sensors[i];
            mosaico_mag_classification_t r = {
                .valid = true, .edge_mask = (mosaico_edge_mask_t)value, .timestamp_ms = at,
            };
            if (a <= MOSAICO_EDGE_MASK_ALL) {
                CHECK(s->original.attached_mask == a);
            }
            CHECK(mosaico_mag_presence_tracker_process(&s->original, &r) == ESP_OK);
            s->mag.mean.ly = b;
            r.edge_mask = snap_mag_guard_bottom(&s->mag, r.edge_mask, c);
            CHECK(mosaico_mag_presence_tracker_process(&s->guarded, &r) == ESP_OK);
        }
        rows++;
    }
    CHECK(feof(stdin) && rows);
    run_for(cursor, 2000);
    for (i = 0; i < 2; ++i) {
        const board_t *board = &boards[i];
        CHECK(!board->model.docked && !board->dock.active);
        printf("result %u %u %u %u\n", i, board->model.dock_count, board->attaches, board->detaches);
    }
}
int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--replay") == 0) {
        replay();
        return 0;
    }
    CHECK(argc == 1);
    test_one_sided_and_short_docks();
    test_peer_required_and_no_stale_revival();
    test_bottom_requires_both_peers_stable();
    test_release_overtakes_decision();
    test_next_dock_recovers_missed_decision();
    test_sustained_bottom_pair();
    puts("snap_dock: all tests passed");
    return 0;
}
