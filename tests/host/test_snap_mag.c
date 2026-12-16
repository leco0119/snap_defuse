// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snap_mag.h"
#include "mosaico_peer_session.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #cond); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

/* Hand-picked plateaus from board1-magraw-docks2.txt. These are representative
 * readings held at the app's 50 ms polling cadence, not a raw sample trace. */
typedef struct {
    int16_t lx, ly, lz, rx, ry, rz;
} axes_t;

static const axes_t IDLE = {-999, INT16_MIN, 309, -349, 71, 179};
static const axes_t LEFT = {INT16_MIN, INT16_MIN, 546, -154, 13, 162};
static const axes_t RIGHT = {-768, INT16_MIN, 285, INT16_MIN, 96, 74};

typedef struct board {
    snap_mag_t mag;
    mosaico_mag_presence_tracker_t presence;
    mosaico_edge_mask_t last_mask;
    unsigned contacts;
    unsigned releases;
    uint32_t now;
    struct board *peer;
    mosaico_peer_session_manager_t sessions;
    unsigned attaches;
    unsigned detaches;
} board_t;

static void event(const mosaico_mag_presence_event_t *ev, void *ctx)
{
    board_t *board = ctx;
    if (ev->type == MOSAICO_MAG_PRESENCE_CONTACT) {
        board->contacts++;
        if (board->peer) {
            CHECK(mosaico_peer_session_local_contact(&board->sessions, ev->edge, 0,
                                                     ev->timestamp_ms) == ESP_OK);
        }
    } else {
        board->releases++;
        if (board->peer) {
            CHECK(mosaico_peer_session_local_release(&board->sessions, ev->edge,
                                                     ev->timestamp_ms) == ESP_OK);
        }
    }
}

static void init_board(board_t *board)
{
    memset(board, 0, sizeof(*board));
    CHECK(snap_mag_init(&board->mag) == ESP_OK);
    CHECK(mosaico_mag_presence_tracker_init(&board->presence, NULL, event, board) == ESP_OK);
}

static void hold(board_t *board, axes_t axes, unsigned frames)
{
    for (unsigned i = 0; i < frames; ++i) {
        board->now += 50;
        if (board->peer) {
            mosaico_peer_session_tick(&board->sessions, board->now);
        }
        const mosaico_mag_sample_t sample = {
            .left = {true, axes.lx, axes.ly, axes.lz},
            .right = {true, axes.rx, axes.ry, axes.rz},
            .timestamp_ms = board->now,
        };
        mosaico_mag_classification_t result;
        CHECK(snap_mag_process(&board->mag, &sample, &result) == ESP_OK);
        board->last_mask = result.edge_mask;
        if (board->mag.bsp.baseline_ready) {
            CHECK(mosaico_mag_presence_tracker_process(&board->presence, &result) == ESP_OK);
        }
    }
}

/* In-memory transport only. Both peers run the BSP claim/ack/commit,
 * heartbeat and release logic, including its device-ID tie breaker. */
static void session_event(const mosaico_peer_session_event_t *ev, void *ctx)
{
    board_t *b = ctx;
    if (ev->type == MOSAICO_PEER_SESSION_EVENT_SEND) {
        const mosaico_peer_message_t message = {
            .type = ev->message_type,
            .source_id = b->sessions.device_id,
            .target_id = ev->target_id,
            .session_id = ev->session_id,
            .local_edge = ev->local_edge,
            .peer_edge = ev->peer_edge,
            .relative_rotation = ev->relative_rotation,
        };
        CHECK(mosaico_peer_session_receive(&b->peer->sessions, &message, b->peer->now) == ESP_OK);
    } else if (ev->type == MOSAICO_PEER_SESSION_EVENT_ATTACHED) {
        CHECK(ev->relative_rotation == 0);
        CHECK((ev->local_edge == MOSAICO_EDGE_LEFT && ev->peer_edge == MOSAICO_EDGE_RIGHT) ||
              (ev->local_edge == MOSAICO_EDGE_RIGHT && ev->peer_edge == MOSAICO_EDGE_LEFT));
        b->attaches++;
    } else {
        b->detaches++;
    }
}

static void test_swapping_sides(void)
{
    board_t a, b;
    init_board(&a);
    init_board(&b);
    a.peer = &b;
    b.peer = &a;
    CHECK(mosaico_peer_session_init(&a.sessions, 1, NULL, session_event, &a) == ESP_OK);
    CHECK(mosaico_peer_session_init(&b.sessions, 2, NULL, session_event, &b) == ESP_OK);
    hold(&a, IDLE, 16);
    hold(&b, IDLE, 16);
    for (unsigned round = 1; round <= 10; ++round) {
        for (unsigned i = 0; i < 200; ++i) {
            hold(&a, round % 2 ? LEFT : RIGHT, 1);
            hold(&b, round % 2 ? RIGHT : LEFT, 1);
        }
        CHECK(a.attaches == round && b.attaches == round);
        CHECK(a.detaches == round - 1 && b.detaches == round - 1);
        for (unsigned i = 0; i < 20; ++i) {
            hold(&a, IDLE, 1);
            hold(&b, IDLE, 1);
        }
        CHECK(a.detaches == round && b.detaches == round);
        CHECK(a.releases == round && b.releases == round);
    }
}

static void test_left_survives_settling(void)
{
    board_t b;
    init_board(&b);
    hold(&b, IDLE, 16);
    CHECK(b.mag.bsp.baseline_ready && b.contacts == 0);
    /* A short non-overflow Y interval on approach opens the BSP's LEFT gate. */
    hold(&b, (axes_t){INT16_MIN, 1075, 494, -260, 23, 166}, 4);
    hold(&b, LEFT, 7);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_LEFT && b.contacts == 1);
    hold(&b, LEFT, 100);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_LEFT);
    CHECK(b.contacts == 1 && b.releases == 0);
    hold(&b, IDLE, 3);
    CHECK(b.presence.attached_mask == 0 && b.releases == 1);
}

static void test_direct_contact(void)
{
    board_t b;
    init_board(&b);
    hold(&b, IDLE, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 489, -180, 9, 163}, 100);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_LEFT);
    hold(&b, IDLE, 16);
    hold(&b, RIGHT, 100);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_RIGHT);
    CHECK(b.contacts == 2 && b.releases == 1);
    hold(&b, IDLE, 3);
    CHECK(b.presence.attached_mask == 0 && b.releases == 2);
}

static void test_side_approach_never_opens_bottom(void)
{
    /* Board B: Ly entered the bottom band before X saturated.
     * End the same approach with each possible side, including RIGHT+BOTTOM. */
    const axes_t approach = {-656, 1036, -50, -447, 263, -259};
    const axes_t idle = {-612, INT16_MIN, -73, -481, 213, -247};
    const axes_t right = {-694, 628, 537, INT16_MIN, 353, 0};
    for (int side = 0; side < 2; ++side) {
        board_t b;
        init_board(&b);
        hold(&b, idle, 16);
        hold(&b, approach, 15);
        CHECK(b.mag.bsp_mask == MOSAICO_EDGE_MASK_BOTTOM);
        CHECK(b.contacts == 0);
        hold(&b, side ? right : (axes_t){INT16_MIN, INT16_MIN, 394, -218, 216, -261}, 24);
        CHECK(b.presence.attached_mask == (side ? MOSAICO_EDGE_MASK_RIGHT : MOSAICO_EDGE_MASK_LEFT));
        CHECK(b.contacts == 1 && b.releases == 0);
    }
}

static void test_persistent_bottom_and_recalibration(void)
{
    board_t b;
    init_board(&b);
    /* Use the recorded baseline too. A different Rz would add TOP. */
    const axes_t idle = {-1198, INT16_MIN, 484, -731, -74, 245};
    const axes_t weak = {-1178, 1025, 523, -596, 28, 264};
    hold(&b, idle, 16);
    hold(&b, weak, 15);
    CHECK(b.mag.bsp_mask == MOSAICO_EDGE_MASK_BOTTOM);
    CHECK(b.contacts == 0);
    snap_mag_reset(&b.mag);
    mosaico_mag_presence_tracker_reset(&b.presence);
    hold(&b, idle, 16);
    hold(&b, weak, 15);
    CHECK(b.contacts == 0);
    hold(&b, weak, 20);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_BOTTOM && b.contacts == 1);
    hold(&b, idle, 16);
    CHECK(b.releases == 1);
}

static void test_transient_right_y_alone_cannot_open_bottom(void)
{
    board_t b;
    init_board(&b);
    hold(&b, IDLE, 16);
    /* Board A: Ry was strong but Ly was far outside the bottom band. */
    hold(&b, (axes_t){-305, INT16_MIN, 402, 182, 432, 46}, 12);
    CHECK(b.mag.bsp_mask == MOSAICO_EDGE_MASK_BOTTOM);
    CHECK(b.contacts == 0);
    hold(&b, IDLE, 16);
    CHECK(b.contacts == 0 && b.releases == 0);
    /* A corroborated bottom should still use the normal three-frame debounce. */
    hold(&b, (axes_t){-885, 663, 586, -548, 333, 179}, 10);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_BOTTOM && b.contacts == 1);
}

static void test_pre_attached_boot(void)
{
    board_t b;
    init_board(&b);
    hold(&b, LEFT, 32);
    CHECK(!b.mag.bsp.baseline_ready && b.contacts == 0);
    hold(&b, IDLE, 16);
    CHECK(b.mag.bsp.baseline_ready && b.contacts == 0);
    hold(&b, LEFT, 16);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_LEFT);
}

static void test_new_reference_after_reset(void)
{
    board_t b;
    init_board(&b);
    hold(&b, IDLE, 16);
    snap_mag_reset(&b.mag);
    mosaico_mag_presence_tracker_reset(&b.presence);
    /* Synthetic offset of the two devices' idle fields. The same change
     * relative to the new reference must still work, even below Z = 0. */
    hold(&b, (axes_t){-999, INT16_MIN, -400, -600, 209, -250}, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, -180, -400, 153, -270}, 16);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_LEFT);
    CHECK(b.contacts == 1 && b.releases == 0);
}

static void test_vertical_and_idle_guards(void)
{
    /* ACM4 shifted TOP from the BSP regression suite, with its -41 baseline. */
    board_t b;
    init_board(&b);
    hold(&b, (axes_t){-1179, 1229, 575, -613, -41, 0}, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 560, -560, -404, 0}, 20);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_TOP);
    CHECK(b.contacts == 1);

    init_board(&b);
    hold(&b, IDLE, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 309, -154, 13, 162}, 16);
    hold(&b, IDLE, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 540, -349, 13, 162}, 16);
    hold(&b, IDLE, 16);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 540, -154, -160, 162}, 16);
    CHECK(b.contacts == 0);
    hold(&b, (axes_t){INT16_MIN, INT16_MIN, 540, -154, -308, 162}, 16);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_TOP);
    hold(&b, IDLE, 16);
    hold(&b, (axes_t){-885, 663, 586, -548, 333, 179}, 16);
    CHECK(b.presence.attached_mask == MOSAICO_EDGE_MASK_BOTTOM);
    CHECK(b.contacts == 2);
}

/* Replay the filtered means in a saved MAGRAW log. Fill one full window
 * with each mean so it is classified once without a second smoothing pass.
 * This measures classification only, not contact timing or session duration. */
static int replay_windows(void)
{
    char line[1024];
    board_t board;
    unsigned total = 0, mismatch = 0, recovered = 0, left = 0, right = 0;
    bool need_reference = true;
    init_board(&board);
    while (fgets(line, sizeof(line), stdin)) {
        if (strstr(line, "baseline captured:")) {
            need_reference = true;
        }
        const char *start = strstr(line, "MAGRAW run mask=");
        if (!start) {
            continue;
        }
        const char *avg = strstr(start, "avg L(");
        const char *raw = strstr(start, "bsp=0x");
        unsigned recorded;
        axes_t a;
        CHECK(sscanf(raw ? raw : start, raw ? "bsp=%x" : "MAGRAW run mask=%x", &recorded) == 1);
        CHECK(avg && sscanf(avg, "avg L(%hd,%hd,%hd) R(%hd,%hd,%hd)",
                            &a.lx, &a.ly, &a.lz, &a.rx, &a.ry, &a.rz) == 6);
        if (need_reference) {
            /* The legacy logs did not record the exact idle Lz and Rx. */
            init_board(&board);
            hold(&board, a, MOSAICO_MAG_CALIBRATION_S31_V1.filter_samples);
            CHECK(board.mag.bsp.baseline_ready);
            need_reference = false;
        }
        hold(&board, a, MOSAICO_MAG_CALIBRATION_S31_V1.filter_samples);
        total++;
        mismatch += board.mag.bsp_mask != recorded;
        recovered += board.mag.bsp_mask == 0 && board.last_mask == MOSAICO_EDGE_MASK_LEFT;
        left += board.last_mask == MOSAICO_EDGE_MASK_LEFT;
        right += board.last_mask == MOSAICO_EDGE_MASK_RIGHT;
    }
    printf("MAGRAW windows=%u bsp_mismatch=%u recovered_left=%u left=%u right=%u\n",
           total, mismatch, recovered, left, right);
    return total && !mismatch && !ferror(stdin) ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "--replay") == 0) {
        return replay_windows();
    }
    CHECK(argc == 1);
    test_left_survives_settling();
    test_direct_contact();
    test_side_approach_never_opens_bottom();
    test_persistent_bottom_and_recalibration();
    test_transient_right_y_alone_cannot_open_bottom();
    test_pre_attached_boot();
    test_new_reference_after_reset();
    test_vertical_and_idle_guards();
    test_swapping_sides();
    puts("snap_mag: all tests passed");
    return 0;
}
