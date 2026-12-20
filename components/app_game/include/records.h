// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game.h"

/* One local profile. Best time and highest rating can come from different
   runs. Centiseconds match the result screen. Zero means never cleared. */
typedef struct {
    uint16_t time_cs[SD_MISSIONS];
    uint8_t stars[SD_MISSIONS];
} sd_profile_t;

typedef struct {
    sd_profile_t profile;
    uint32_t round,seed;
    uint16_t previous_cs;
    uint8_t mission;
    bool settled;
} sd_book_t;

typedef struct {
    uint16_t best_cs,previous_cs;
    uint8_t best_stars;
    bool new_time;
} sd_score_t;

/* Versioned little-endian save, independent of compiler struct padding. */
typedef struct { uint8_t bytes[4+3*SD_MISSIONS+2]; } sd_save_t;
uint8_t sd_stars(const sd_state_t *s);
/* Observe a local snapshot. True only when persistent data changed. */
bool sd_record(sd_book_t *book,const sd_state_t *s);
sd_score_t sd_score(const sd_book_t *book,const sd_state_t *s);
/* v1 has no separate lock state. Every rated slot is a clear bit. */
uint16_t sd_cleared(const sd_profile_t *profile);
bool sd_merge(sd_profile_t *dest,const sd_profile_t *source);
void sd_encode(const sd_profile_t *profile,sd_save_t *out);
/* A bad save leaves the current profile intact. */
bool sd_decode(sd_profile_t *profile,const sd_save_t *in);
