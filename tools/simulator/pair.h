// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../components/app_game_sync/include/progress.h"
#include "../../components/snap_link/include/snap_wireless.h"
#include "../../components/app_game_runtime/include/sd_view.h"

/* Attachment actions describe device 0. The four SAME actions rotate the partner. */
enum { SD_HZ = 30, SD_ATTACH_RIGHT=20, SD_ATTACH_LEFT, SD_DETACH, SD_OFFLINE, SD_SAME,
       SD_ATTACH_TOP, SD_ATTACH_BOTTOM, SD_SAME_LEFT, SD_SAME_TOP, SD_SAME_BOTTOM };
enum { SIM_UNITS=3, SIM_REPLACE_LEFT=62, SIM_REPLACE_RIGHT=63, SIM_FW_SAMPLE=64, SIM_OPTIONS, SIM_FREE, SIM_WIRELESS };
enum { SIM_CAMPAIGN_LOBBY=68, SIM_MAZE_MAP=73 };
typedef struct {
    sd_peer_t peer[2];
    sd_progress_t player[SIM_UNITS]; /* A, B and C stay independent across pairings. */
    uint8_t unit[2],settings[SIM_UNITS];
    bool sandbox,blocked;
    uint32_t profile_seq[2];
    bool preview,dirty,fixed_draw;
    snap_link_t links[2];
    snap_wireless_t wireless[2];
    sd_touch_t touch[2];
    unsigned authority, session, tick, now, sent, seq[2], offline_ms, last_hold;
    sd_command_t hold;
    int track[2];
    int roll_target, pitch_target; /* Simulated board tilt in degrees. */
    bool offline, paused;
} pair_t;

void pair_init(pair_t *p, uint32_t seed);
void pair_restart(pair_t *p,uint32_t seed);
void pair_tick(pair_t *p);
void pair_control(pair_t *p, int code);
void pair_imu(pair_t *p, float x, float y, float z);
void pair_pointer(pair_t *p, int track, int x, int y, bool pressed);
