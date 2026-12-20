// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../app_game/include/app_game.h"
#include <stddef.h>

enum { SD_WIDTH=480, SD_HEIGHT=480, SD_CAL_MS=1000 };
typedef struct {
    int x, y, start_x, start_y;
    unsigned tab, bookmark[2];
    uint32_t rune_marks; /* Local scratchpad. One bit per distinct glyph. */
    uint16_t sync_epoch; /* Invalidate a held slider on bounce or panel change. */
    uint8_t down_phase, down_focus;
    uint8_t rows; /* Candidate rows only shrink during a drag. */
    uint8_t held, pin, start_pos, start_strikes; /* pin is local, one-based; 0 means unset. */
    bool down, cancelled, armed;
} sd_touch_t;

typedef struct {
    const sd_state_t *s;
    const sd_touch_t *touch;
    uint32_t now, snapshot_age;
    unsigned device;
    bool lost, hardware;
    uint8_t calibration, edge;
    uint32_t device_suffix;
} sd_view_t;

/* Write one 480-square view. Stride is expressed in RGB565 pixels. */
void sd_render_view(uint16_t *frame, size_t stride, const sd_view_t *view);
/* On an unchanged play screen only the HUD clock needs repainting.
   Pass NULL as previous on first frame. Commit exactly the returned region. */
typedef enum { SD_DRAW_FULL, SD_DRAW_CLOCK, SD_DRAW_NONE } sd_draw_t;
enum { SD_CLOCK_X=40, SD_CLOCK_Y=68, SD_CLOCK_W=168, SD_CLOCK_H=56 };
sd_draw_t sd_render_update(uint16_t *frame,size_t stride,const sd_view_t *v,const sd_view_t *previous);
/* Map taps and wire swipes resolve on release. Gates emit press and release intents. */
int sd_gesture(sd_touch_t *t, const sd_state_t *s, bool agent, int x, int y, bool down, uint8_t *value);
