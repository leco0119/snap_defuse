// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>

enum { RUNE_COUNT=18, RUNE_COLS=5, RUNE_ROWS=6, RUNE_KEYS=4 };

typedef struct {
    uint8_t column;
    uint8_t key[RUNE_KEYS];   /* Glyph IDs, keypad in reading order. */
    uint8_t order[RUNE_KEYS]; /* Key indices, in manual order. */
} rune_deal_t;

/* Zero-based, RUNE_COUNT if outside the manual. */
unsigned rune_at(unsigned column, unsigned row);
rune_deal_t rune_deal(uint32_t seed);
unsigned rune_count(uint32_t marks);
/* Returns RUNE_COLS unless four distinct glyphs identify exactly one column. */
unsigned rune_match(uint32_t marks);
uint32_t rune_toggle(uint32_t marks, unsigned glyph);
