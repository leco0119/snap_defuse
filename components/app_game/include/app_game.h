// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "wires.h"
#include "firewall.h"
#include "runes.h"
#include "tactile.h"
#include "sync_lock.h"
#include <stdbool.h>
#include <stdint.h>
#include "../../snap_link/include/snap_link.h"

typedef enum { SD_PAIR, SD_LOBBY, SD_ARMED, SD_PLAY, SD_VENT, SD_RESULT } sd_phase_t;
typedef enum { SD_NONE, SD_CLEAR, SD_TIMEOUT, SD_STRIKES } sd_result_t;
typedef enum { SD_TRAINING, SD_RUSH, SD_FIREWALL, SD_RUNES, SD_TACTILE, SD_TANDEM, SD_MISSIONS } sd_mission_t;
typedef enum { SD_IDLE, SD_EARLY, SD_WRONG_EDGE, SD_WRONG_WIRE, SD_SOLVED, SD_PULL_FIRST,
               SD_HIT_WALL, SD_HIT_LASER, SD_NEED_A, SD_NEED_B, SD_PUSHED, SD_WRONG_RUNE,
               SD_TACTILE_MISS, SD_OVERLOAD, SD_LATE, SD_OUTSIDE } sd_note_t;
typedef enum { SD_READY, SD_SWAP, SD_MISSION, SD_OPEN, SD_BACK, SD_SWIPE, SD_RETRY, SD_HOME,
               SD_MOVE, SD_GATE, SD_RUNE, SD_BUTTON, SD_LISTEN, SD_TUNE, SD_LOCK,
               SD_AXIS, SD_TRIGGER } sd_op_t;

enum { SD_FLASH_MS = 900, SD_MISTAKE_MS = 1100, SD_SEPARATE_MS = 600, SD_BUFFER_MS = 15000, SD_STATE_MS = 200, SD_STALE_MS = 800 };
enum { SD_CORES = 3, SD_VENTS = 2 };
typedef struct {
    uint8_t field, expert; /* Different cores, by role regardless of device order. */
    snap_edge_t field_edge;
} sd_vent_t;
typedef struct {
    uint32_t round, sequence;
    uint8_t source, op, value;
} sd_input_t;

/* Both local views must be current, reciprocal and belong to this pair. */
typedef struct {
    bool online, apart, confirmed;
    snap_edge_t edge[2];
    uint16_t rotation;
    uint32_t session;
} sd_pose_t;

typedef struct {
    uint32_t round, seed, remaining, elapsed, split[2], apart_ms, note_ms;
    uint8_t phase, agent, ready, mission, strikes, solved, focus, vents, result, note;
    uint8_t last_wire;
    uint8_t cut[2];  /* Per-panel rows, bit 0 is the top wire. Reset only on a fresh deal. */
    uint8_t rune_step, rune_wrong; /* Correct prefix length and last failed key (1-based). */
    bool docked, can_snap, retry_dock;
    sd_puzzle_t puzzle;    /* Derived locally from seed, never sent as extra payload. */
    fw_state_t fw;
    tp_state_t tp;
    sl_state_t sl;
} sd_state_t;

typedef struct {
    sd_state_t state;
    uint32_t seen[2], last_session;
    uint16_t lease_ms;
    bool link_lost;
    bool tactile_enabled; /* Opt in only on adapters with tilt input and pulse output. */
} sd_game_t;

enum { SD_EXAMPLE_SEED = 1499 };
/* sd_init and sd_answer refer to the fixed tutorial. Live matches use the seeded API. */
void sd_init(sd_game_t *game);
uint8_t sd_answer(uint8_t module);
void sd_init_seeded(sd_game_t *game, uint32_t seed);
sd_puzzle_t sd_mission_puzzle(uint32_t seed, unsigned mission);
void sd_step(sd_game_t *game, sd_pose_t pose, uint32_t dt_ms);
bool sd_apply(sd_game_t *game, sd_input_t input);
bool sd_in_map(const sd_state_t *s);
bool sd_in_sync(const sd_state_t *s);
unsigned sd_rune_slot(unsigned mission);
unsigned sd_wire_panel(const sd_state_t *s, unsigned slot);
uint32_t sd_limit_ms(const sd_state_t *s);
uint8_t sd_max_strikes(const sd_state_t *s);
/* Zero-based contact number. The puzzle does not change on a strike. */
sd_vent_t sd_vent_deal(uint32_t seed, unsigned stage);
/* Read one local cell by partner color and cumulative team strikes. */
snap_edge_t sd_vent_edge(sd_vent_t puzzle, bool field, unsigned partner, unsigned strikes);
