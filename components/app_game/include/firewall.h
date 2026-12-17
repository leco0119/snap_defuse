// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum {
    FW_SIDE = 5, FW_CELLS = FW_SIDE * FW_SIDE, FW_NO_CELL = FW_CELLS,
    FW_A_CELL = 17, FW_B_CELL = 6, FW_LASER_FIRST = 12, FW_LASER_LAST = 14,
    FW_LASER_MS = 1500, FW_OPEN_MS = 3000, FW_COOL_MS = 2000,
    FW_REFRESH_MS = 50, FW_LEASE_MS = 250
};
typedef enum { FW_SHUT, FW_A, FW_B } fw_gate_t;
typedef enum { FW_UP, FW_RIGHT, FW_DOWN, FW_LEFT } fw_dir_t;
typedef enum {
    FW_NONE, FW_MOVED, FW_WALL, FW_LASER, FW_LOCKED_A, FW_LOCKED_B, FW_BOUNCE, FW_GOAL
} fw_event_t;

/* Cells are zero-based in reading order. Safe is the most recent resting tile,
   never a gate or patrol tile. An open gate needs a fresh hold AND time left. */
typedef struct {
    uint16_t left_ms, cool_ms[2], epoch;
    uint8_t pos, goal, safe, gate, last_hit;
} fw_state_t;

fw_state_t fw_deal(uint32_t seed);
bool fw_wall(unsigned a, unsigned b);
bool fw_safe(unsigned cell);
unsigned fw_laser_cell(uint32_t elapsed);
bool fw_laser_right(uint32_t elapsed);
fw_event_t fw_move(fw_state_t *f, unsigned direction, uint32_t elapsed);
fw_event_t fw_close(fw_state_t *f);
void fw_leave(fw_state_t *f);
/* Check every patrol step crossed, even when the owner's update runs late. */
fw_event_t fw_tick(fw_state_t *f, uint32_t elapsed, uint32_t dt, bool active);
