// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"

typedef enum {
    FX_NONE, FX_PAIR, FX_READY, FX_START, FX_OPEN, FX_SOLVE, FX_STRIKE,
    FX_VENT, FX_WIN, FX_FAIL, FX_TICK
} game_fx_t;
esp_err_t sound_init(void);
void sound_level(unsigned level); /* 0..3, 3 preserves the calibrated speaker level. */
void sound_push(game_fx_t fx);
