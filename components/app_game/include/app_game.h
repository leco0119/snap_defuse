// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "wires.h"
#include "firewall.h"
#include "runes.h"
#include "tactile.h"
#include "sync_lock.h"
#include "maze.h"
#include <stdbool.h>
#include <stdint.h>
#include "../../snap_link/include/snap_link.h"

typedef enum { SD_PAIR, SD_LOBBY, SD_ARMED, SD_PLAY, SD_VENT, SD_RESULT } sd_phase_t;
typedef enum { SD_NONE, SD_CLEAR, SD_TIMEOUT, SD_STRIKES } sd_result_t;
typedef enum { SD_TRAINING, SD_RUSH, SD_FIREWALL, SD_RUNES, SD_TACTILE, SD_TANDEM,
               SD_HYBRID, SD_RELAY, SD_CRISIS, SD_CRITICAL, SD_FINAL, SD_MISSIONS } sd_mission_t;
enum { SD_MAX_SLOTS = 4, SD_FREE = SD_MISSIONS, SD_POOL = 1u<<16, SD_LEVELS = 10 };
enum { SD_SHOW_TIME=1, SD_NO_MOTOR=2, SD_VOLUME_BITS=12, SD_OPTIONS=15 };
enum { SD_MAIN, SD_SETUP, SD_POOL_EDIT, SD_CODE_ENTRY };
enum { SD_SHUFFLE=7, SD_DURATION, SD_FAULTS, SD_INVERT, SD_ACCEPT, SD_ERASE=32 };
enum { SD_SWIPE_WINDOW=1500, SD_CODE_MASK=0xfffff, SD_POOL_MASK=127, SD_REVERSE_BIT=4096 };

typedef enum { MOD_NONE, MOD_THREE, MOD_FOUR, MOD_FIVE, MOD_RUNES, MOD_GRAVITY, MOD_PULSE,
               MOD_FIREWALL, MOD_SYNC, MOD_MAZE } sd_module_t;
typedef enum { SD_IDLE, SD_EARLY, SD_WRONG_EDGE, SD_WRONG_WIRE, SD_SOLVED, SD_PULL_FIRST,
               SD_HIT_WALL, SD_HIT_LASER, SD_NEED_A, SD_NEED_B, SD_PUSHED, SD_WRONG_RUNE,
               SD_TACTILE_MISS, SD_OVERLOAD, SD_LATE, SD_OUTSIDE, SD_BAD_MAP } sd_note_t;
typedef enum { SD_READY, SD_SWAP, SD_MISSION, SD_OPEN, SD_BACK, SD_SWIPE, SD_RETRY, SD_HOME,
               SD_MOVE, SD_GATE, SD_RUNE, SD_BUTTON, SD_LISTEN, SD_TUNE, SD_LOCK,
               SD_AXIS, SD_TRIGGER, SD_NEXT, SD_CHART, SD_MENU, SD_PREFERENCE, SD_CUSTOMIZE, SD_LETTER,
               SD_LATCH, SD_EXIT_DRILL, SD_DRILL_MAP, SD_OP_END } sd_op_t;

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
    bool manual; /* Reciprocal wireless pairing without any magnetic event. */
} sd_pose_t;

typedef struct {
    uint32_t round, seed, remaining, elapsed, split[SD_MAX_SLOTS], apart_ms, note_ms;
    uint8_t phase, agent, ready, mission, strikes, solved, focus, vents, result, note;
    uint8_t last_wire;
    uint8_t options,menu,letters; /* Audio attenuation, motor and expert timer. */
    bool unlocked,manual; /* L5 cleared, handshake mode. */
    uint32_t draft; /* Editor only. A committed free game uses seed as the entire code. */
    uint8_t latch; /* 1..4 for device 0, 5..8 for device 1. */
    uint8_t cut[SD_MAX_SLOTS];  /* Per-panel rows, bit 0 is the top wire. Reset only on a fresh deal. */
    uint8_t rune_step, rune_wrong; /* Correct prefix length and last failed key (1-based). */
    bool docked, can_snap, retry_dock;
    sd_puzzle_t puzzle;    /* Derived locally from seed, never sent as extra payload. */
    fw_state_t fw;
    tp_state_t tp;
    sl_state_t sl;
    mz_state_t maze;
} sd_state_t;

typedef struct {
    sd_state_t state;
    uint32_t seen[2], last_session;
    /* Called once by the authority at confirmed separation, never while browsing.
       A null source preserves the first seeded draw for recorded walkthroughs. */
    uint32_t (*draw_sample)(void *context);
    void *draw_context;
    uint16_t lease_ms,tilt_lease[2];
    bool maze_enabled; /* Requires a pair of independent tilt streams. */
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
/* Disk/radio mission IDs stay stable. Main campaign levels are 1..10, extras return 0. */
unsigned sd_level(unsigned mission);
/* Returns SD_MISSIONS if the round cannot advance. */
unsigned sd_next_mission(const sd_state_t *s);
typedef enum { SD_EASY, SD_MEDIUM, SD_HARD } sd_difficulty_t;
sd_difficulty_t sd_difficulty(sd_module_t kind);
bool sd_random_mission(unsigned mission);
/* One-based campaign position. Never consults a seed or draws a module. */
sd_difficulty_t sd_tier(unsigned mission,unsigned slot);
uint32_t sd_redeal_seed(unsigned mission,uint32_t previous,uint32_t nonce);
/* Resolve a per-seed deck before looking up modules. Campaign IDs stay stable on disk. */
unsigned sd_deck(const sd_state_t *s);
unsigned sd_layout(unsigned mission,uint32_t seed);
unsigned sd_maze_map(unsigned mission,uint32_t seed);
/* A preference command only writes the tapped control. Another player
   can change a different control before this command reaches the owner. */
static inline uint8_t sd_preference(unsigned mask,unsigned bits)
{
    return (uint8_t)((mask<<4)|(bits&mask));
}
unsigned sd_volume(uint8_t options);
unsigned sd_duration(uint32_t code);
unsigned sd_faults(uint32_t code);
bool sd_advanced(const sd_state_t *s);
bool sd_code_valid(uint32_t code);
char sd_character(unsigned digit);
void sd_format_code(char text[5],uint32_t code,unsigned length);
bool sd_menu_input(sd_state_t *s,bool field,unsigned op,unsigned value);
/* Pass sd_deck(s). Slots are one-based and zero means the overview. */
unsigned sd_slots(unsigned deck);
sd_module_t sd_module(unsigned deck, unsigned slot);
unsigned sd_slot(unsigned deck, sd_module_t module);
unsigned sd_full_mask(unsigned deck);
bool sd_complete(const sd_state_t *s);
bool sd_done(const sd_state_t *s, sd_module_t module);
bool sd_in_map(const sd_state_t *s);
bool sd_in_sync(const sd_state_t *s);
bool sd_in_maze(const sd_state_t *s);
unsigned sd_rune_slot(unsigned deck);
unsigned sd_wire_panel(const sd_state_t *s, unsigned slot);
uint32_t sd_limit_ms(const sd_state_t *s);
uint8_t sd_max_strikes(const sd_state_t *s);
/* Zero-based contact number. The puzzle does not change on a strike. */
sd_vent_t sd_vent_deal(uint32_t seed, unsigned stage);
/* The expert rotates in the plane of the screen on odd-battery master missions. */
bool sd_reverse(const sd_state_t *s);
snap_edge_t sd_contact_edge(sd_vent_t puzzle, bool field, unsigned partner, unsigned strikes, bool reverse);
/* Original upright table for the first seven missions. */
snap_edge_t sd_vent_edge(sd_vent_t puzzle, bool field, unsigned partner, unsigned strikes);
