// SPDX-License-Identifier: Apache-2.0
/* The Bench: design tokens for every screen.

   Views pick a colour by what it means (danger, timer, a wire's insulation),
   never by its hue, so one meaning can change without touching another.
   Version 1.8.0 is the approved dual-screen visual baseline.

   Colours are 0xRRGGBB and are reduced to RGB565 only when drawn. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Pigments: the raw palette. Views should prefer the semantic names below. */
enum {
    IVORY=0xfff6dc, WHITE=0xf4f7ff, COAL=0x090e17, INK=0x060c13, STEEL=0xa9b7c8,
    AMBER=0xffa43e, LEMON=0xffd269, FLAME=0xe15927, RED=0xff5a5f,
    MINT=0x46efcf, TEAL=0x127f86, CYAN=0x59d9ff, GREEN=0x9bf08a, GRAY=0x758096,
    BLACK_WIRE=0x0b0b12
};

/* Signals: one meaning each. */
enum {
    SD_TEXT=IVORY,          /* primary text on any ground */
    SD_DANGER=RED,          /* errors, hazards, lost link, failure titles */
    SD_TIER_EASY=MINT, SD_TIER_MEDIUM=LEMON, SD_TIER_HARD=0xff916c,
    SD_DONE=GREEN,          /* solved, success, team progress */
    SD_CAUTION=LEMON,       /* waiting, playing, a step in progress */
    SD_FOCUS=CYAN,          /* the cursor or selection the player steers */
    SD_TIMER_CALM=0xffe2a8, /* the bomb clock, warm white */
    SD_TIMER_LATE=RED,      /* the bomb clock in its last SD_TIMER_LATE_MS */
    SD_STRIKE=RED,          /* a spent mistake pip and its count */
    SD_STRIKE_CORE=0xc23a44,/* inner face of a spent pip */
    SD_STRIKE_HOLE=0x0b111b /* inner face of an unspent pip */
};

/* The clock only turns red when red means hurry. */
#define SD_TIMER_LATE_MS 30000u

/* Objects in the world: wires, buttons and caps say their colour aloud. */
enum {
    SD_OBJ_RED=0xe8484e, SD_OBJ_BLUE=0x4fa8ff, SD_OBJ_YELLOW=0xffce36,
    SD_OBJ_WHITE=0xeef1f6, SD_OBJ_BLACK=BLACK_WIRE
};

/* Vent cores. */
enum { SD_CORE_RED=0xf2545b, SD_CORE_WHITE=0xedeff5, SD_CORE_VIOLET=0xa77bff };

/* The maze must look identical for both roles. */
enum {
    SD_MAZE_BASE=0x091422, SD_MAZE_GRID=0x162638, SD_MAZE_RELAY=0xffb24c,
    SD_MAZE_RED=0xff1528, SD_MAZE_STRIPE=0x792139, SD_MAZE_RAIL=0xb6354a,
    SD_MAZE_STEEL=0x50617b, SD_MAZE_MARK=0x283e54
};

/* Surfaces shared by both roles. */
enum {
    SD_WELL=0x05080d,           /* recess behind the clock and readouts */
    SD_KEY_REST=0x05080d,       /* underside of a secondary key */
    SD_FILL_SELECTED=0x10494b,  /* a selected rule or list row */
    SD_FILL_DONE=0x16352a,      /* a solved module card */
    SD_FILL_FAILED=0x401d2b     /* the failed row on the result screen */
};

/* Each role owns a palette. The field side carries the bomb (amber); the
   expert side holds the manual (mint, on blueprint blue). */
typedef struct {
    uint32_t accent;    /* role colour: titles, primary keys */
    uint32_t shade;     /* underside of the primary key */
    uint32_t panel;     /* card face */
    uint32_t raised;    /* chips and secondary keys above a card */
    uint32_t soft;      /* secondary text */
    uint32_t line;      /* hairlines and idle outlines */
    uint32_t dark;      /* deepest inset */
    uint32_t ground;    /* backdrop top */
    uint32_t fall;      /* backdrop bottom */
    uint32_t dot;       /* backdrop grid points */
    uint32_t grid;      /* backdrop grid lines, 0 for none */
} sd_role_t;

extern const sd_role_t sd_role_field, sd_role_expert;
static inline const sd_role_t *sd_role(bool field) { return field?&sd_role_field:&sd_role_expert; }

/* Type scale in pixels. Applied in Phase 1, which snaps today's in-between
   sizes (16, 17, 19, 20, 21...) onto it. */
enum { SD_TYPE_DISPLAY=40, SD_TYPE_TITLE=28, SD_TYPE_HEADING=22, SD_TYPE_BODY=18, SD_TYPE_CAPTION=15 };

/* Spacing on an 8 px grid; corner radii for chips, keys and cards. */
enum { SD_GRID=8, SD_MARGIN=24, SD_RADIUS_S=6, SD_RADIUS_M=12, SD_RADIUS_L=20 };

/* Phase 1 (1.8): values follow the style board. The amber core became white
   so no core shares the field role colour. */
