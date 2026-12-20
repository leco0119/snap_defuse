// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../components/app_game_sync/include/app_game_sync.h"
#include "../../components/app_game_runtime/include/sd_view.h"

/* Attachment actions describe device 0. Device 1 supplies the opposite edge. */
enum { SD_HZ = 30, SD_ATTACH_RIGHT=20, SD_ATTACH_LEFT, SD_DETACH, SD_OFFLINE, SD_SAME,
       SD_ATTACH_TOP, SD_ATTACH_BOTTOM };
typedef struct {
    sd_peer_t peer[2];
    snap_link_t links[2];
    sd_touch_t touch[2];
    unsigned authority, session, tick, now, sent, seq[2], offline_ms, last_hold;
    sd_command_t hold;
    int track[2];
    int roll_target, pitch_target; /* Simulated board tilt in degrees. */
    bool offline, paused;
} pair_t;

void pair_init(pair_t *p, uint32_t seed);
void pair_tick(pair_t *p);
void pair_control(pair_t *p, int code);
void pair_imu(pair_t *p, float x, float y, float z);
void pair_pointer(pair_t *p, int track, int x, int y, bool pressed);
