// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "wires.h"

enum { TP_HOLD_MS=350, TP_SHORT_MS=140, TP_LONG_MS=420, TP_GAP_MS=180,
       TP_BEATS=3, TP_BANDS=8, TP_PLAY_MS=1800, TP_SIDE_DEG=28, TP_FORWARD_DEG=40, TP_FLAT_DEG=15,
       TP_RELEASE_MARGIN_DEG=3 };
typedef enum { TP_DETONATE, TP_HOLD, TP_ABORT, TP_VENT } tp_label_t;
typedef enum { TP_BLUE, TP_YELLOW, TP_GREEN, TP_WHITE } tp_strip_t;
typedef enum { TP_OK, TP_WANT_TAP, TP_WANT_HOLD, TP_POSE, TP_CLOCK, TP_BAND } tp_error_t;
typedef enum { TP_RELEASE, TP_DOWN, TP_CANCEL } tp_contact_t;
typedef struct {
    uint8_t color, label, strip, pattern; /* SD_RED..SD_WHITE, TP_*, 3 bits MSB first. */
    char letter; /* Vowel or consonant for the field serial. */
} tp_deal_t;
typedef struct {
    uint8_t band, error; /* 0 = unset. Persist for the failure review. */
    /* Local to the field unit. Raw sensor data never goes over the link. */
    int8_t roll, pitch; /* Degrees, positive = right / forward. */
    bool pressed, tilt_unavailable, pose_locked; /* Only for the current uninterrupted hold. */
    uint16_t hold_ms, play_ms; /* Elapsed hold, remaining playback envelope. */
    uint32_t playback; /* Rising event counter for the motor/audio adapter. */
} tp_state_t;

tp_deal_t tp_deal(uint32_t seed);
bool tp_tap(tp_deal_t q, unsigned batteries);
bool tp_locked(unsigned strip, int roll, int pitch);
/* Refresh after hold time or tilt changes. Only a previously acquired lock gets the margin. */
void tp_update_lock(tp_state_t *t, unsigned strip);
unsigned tp_digit(unsigned strip);
bool tp_digit_visible(uint32_t remaining_ms, unsigned digit);
tp_error_t tp_release(tp_deal_t q, const tp_state_t *t, unsigned batteries, uint32_t remaining_ms);
bool tp_vowel(const sd_puzzle_t *p);
unsigned tp_band(unsigned pattern, const sd_puzzle_t *p);
unsigned tp_beat_ms(unsigned pattern, unsigned index);
/* One-based beat, or zero during a gap or after the third pulse. */
unsigned tp_active_beat(unsigned pattern, unsigned elapsed_ms);
void tp_tick(tp_state_t *t, uint32_t dt_ms);
void tp_cancel(tp_state_t *t);
