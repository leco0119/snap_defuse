// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    float x, y, z;  /* BSP acceleration, g. */
    uint32_t ms;
} motion_sample_t;

typedef struct {
    motion_sample_t gravity;
    int8_t roll, pitch;        /* Positive: right edge down, top edge down. */
    int8_t right_axis;         /* Signed 1 = X or 2 = Y. */
    bool valid;
} motion_t;

/* The link task owns the filter. A flat board has positive Z per the BSP. */
bool motion_feed(motion_t *m, motion_sample_t sample);
bool motion_fresh(const motion_t *m, uint32_t now);
bool motion_align_right(motion_t *m, uint32_t now);
