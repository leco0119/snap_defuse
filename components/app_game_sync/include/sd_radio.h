// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game_sync.h"
#include "progress.h"
#include <stddef.h>

enum { SD_AIR_HEADER=18, SD_AIR_BYTES=SD_AIR_HEADER+sizeof(sd_packet_t), SD_BEACON_MS=80,
       SD_MAZE_FRAME_MS=40 };

typedef struct {
    sd_peer_t peer;
    sd_progress_t progress;
    snap_link_t links[2];
    sd_packet_t handoff;
    sd_command_t command;
    uint32_t boot, partner_boot, prior_boot, rx_seq, input_seq, pending_since;
    uint32_t last_rx, last_state, last_step, last_tx, last_publish, sent, received;
    uint8_t side;
    bool mutual, online, pending, handing, urgent;
    bool trigger_after_axis; /* Keep a tap ordered behind the final horizontal drag. */
} sd_radio_t;

/* Run serially on the owner of the local link. All timestamps are monotonic ms. */
void sd_radio_init(sd_radio_t *r, uint32_t boot, uint32_t seed, uint32_t now);
void sd_radio_step(sd_radio_t *r, const snap_link_t *local, uint32_t now);
bool sd_radio_input(sd_radio_t *r, uint32_t round, uint8_t op, uint8_t value, uint32_t now);
bool sd_radio_receive(sd_radio_t *r, uint64_t src, uint32_t boot, uint32_t sequence,
                      const uint8_t *data, size_t length, uint32_t now);
size_t sd_radio_transmit(sd_radio_t *r, uint8_t data[SD_AIR_BYTES], uint32_t now);
