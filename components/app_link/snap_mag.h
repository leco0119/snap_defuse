// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "mosaico_mag_classifier.h"

/* Private to the link task. Means use the BSP's current filter window. */
typedef struct {
    long lx, ly, lz, rx, ry, rz;
} snap_mag_axes_t;

typedef struct {
    mosaico_mag_classifier_t bsp;
    snap_mag_axes_t mean;
    long idle_lz;
    long idle_rx;
    bool reference_valid;
    mosaico_edge_mask_t bsp_mask;
    uint8_t bottom_frames;
} snap_mag_t;

/* Advance once per classifier frame, including empty frames. */
mosaico_edge_mask_t snap_mag_guard_bottom(snap_mag_t *mag, mosaico_edge_mask_t mask,
                                          long delta_ry);

esp_err_t snap_mag_init(snap_mag_t *mag);
void snap_mag_reset(snap_mag_t *mag);
esp_err_t snap_mag_process(snap_mag_t *mag, const mosaico_mag_sample_t *sample,
                           mosaico_mag_classification_t *result);
