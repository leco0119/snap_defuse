// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

esp_err_t game_display_start(void);
esp_err_t game_display_touch(int *x, int *y, bool *down);
/* Exchange the producer's finished buffer for an unused one while the
   LCD task is idle. The producer owns the returned storage exclusively. */
uint16_t *game_display_exchange(uint16_t *frame);
esp_err_t game_display_present(void);
/* Upload a complete in-bounds rectangle. X and width must be multiples of 4.
   First present must cover the full frame. The caller owns the draw buffer. */
esp_err_t game_display_present_area(int x,int y,int w,int h);
