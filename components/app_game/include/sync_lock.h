// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SL_MAX=100, SL_HAZARDS=3, SL_WINDOW_MS=650, SL_REFRESH_MS=50 };
enum { SL_FIELD=1, SL_EXPERT=2 };
typedef struct { uint8_t left,top,right,bottom; } sl_box_t; /* Inclusive, top left = (0,0). */
typedef struct {
    sl_box_t hazard[SL_HAZARDS],goal;
    uint8_t start_x,start_y;
} sl_deal_t;
typedef struct {
    uint32_t pressed_at,delta_ms; /* Field elapsed time, unsigned gap on last paired press. */
    uint16_t epoch;
    uint8_t x,y,first; /* 0, SL_FIELD or SL_EXPERT. */
} sl_state_t;
typedef enum { SL_WAIT, SL_LATE, SL_OUTSIDE, SL_MATCH } sl_result_t;

sl_deal_t sl_deal(uint32_t seed);
bool sl_contains(sl_box_t box,unsigned x,unsigned y);
void sl_cancel(sl_state_t *s);
/* Absolute one-axis motion. Returns false on a swept collision and recoils. */
bool sl_move(sl_state_t *s,const sl_deal_t *deal,bool field,uint8_t position);
/* Pair a trigger on a locked target, independent of the slider hit test. */
sl_result_t sl_pair(sl_state_t *s,bool field,uint32_t elapsed);
sl_result_t sl_press(sl_state_t *s,const sl_deal_t *deal,bool field,uint32_t elapsed);
