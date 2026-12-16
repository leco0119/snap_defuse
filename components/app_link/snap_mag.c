// SPDX-License-Identifier: Apache-2.0
#include "snap_mag.h"

#include <string.h>

/* Board A, 2026-12-11: the 57 missed windows had dLz >= 180, dRx >= 143,
 * |dRy| <= 62. Use per-board deltas, leaving room for placement differences.
 * S31 V1's standalone vertical bands start at dRy < -300 or dRy > 240. */
#define LEFT_MIN_Z_RISE 120
#define LEFT_MIN_RIGHT_X_RISE 80
#define LEFT_MAX_RIGHT_Y_DRIFT 120

esp_err_t snap_mag_init(snap_mag_t *mag)
{
    memset(mag, 0, sizeof(*mag));
    return mosaico_mag_classifier_init(&mag->bsp, &MOSAICO_MAG_CALIBRATION_S31_V1);
}

void snap_mag_reset(snap_mag_t *mag)
{
    mosaico_mag_classifier_reset(&mag->bsp);
    mag->mean = (snap_mag_axes_t){0};
    mag->idle_lz = 0;
    mag->idle_rx = 0;
    mag->reference_valid = false;
    mag->bsp_mask = 0;
    mag->bottom_frames = 0;
}

mosaico_edge_mask_t snap_mag_guard_bottom(snap_mag_t *mag, mosaico_edge_mask_t mask,
                                          long delta_ry)
{
    /* A single partner cannot occupy the side and the bottom. During
     * approach, Ly alone can enter the bottom band before either X saturates.
     * Board B stayed there for 15 polls. Board A also showed a transient Ry
     * rise alone. Require both BSP cues for fast entry, or two full filter
     * windows of continuous single-axis evidence before presence debounce. */
    if (!(mask & MOSAICO_EDGE_MASK_BOTTOM) ||
            (mask & (MOSAICO_EDGE_MASK_LEFT | MOSAICO_EDGE_MASK_RIGHT))) {
        mag->bottom_frames = 0;
        return (mosaico_edge_mask_t)(mask & ~MOSAICO_EDGE_MASK_BOTTOM);
    }
    const mosaico_mag_calibration_t *cal = mag->bsp.calibration;
    const unsigned stable_frames = 2U * cal->filter_samples;
    if (mag->bottom_frames < stable_frames) {
        mag->bottom_frames++;
    }
    const bool corroborated = mag->mean.ly > cal->down_y_without_side &&
                              mag->mean.ly <= cal->left_y_high && delta_ry > cal->down_right_y_delta;
    if (corroborated || mag->bottom_frames >= stable_frames) {
        return mask;
    }
    return (mosaico_edge_mask_t)(mask & ~MOSAICO_EDGE_MASK_BOTTOM);
}

/* Match the BSP's integer averages, including for MAGRAW diagnostics. An
 * overflow on a corroborating axis makes the window unusable for recovery. */
static bool read_window(const mosaico_mag_classifier_t *c, snap_mag_axes_t *out)
{
    const uint8_t n = c->sample_count;
    bool usable = n != 0;
    *out = (snap_mag_axes_t){0};
    for (uint8_t i = 0; i < n; ++i) {
        out->lx += c->left_x[i];
        out->ly += c->left_y[i];
        out->lz += c->left_z[i];
        out->rx += c->right_x[i];
        out->ry += c->right_y[i];
        out->rz += c->right_z[i];
        if (c->left_z[i] == INT16_MIN || c->right_x[i] == INT16_MIN || c->right_y[i] == INT16_MIN) {
            usable = false;
        }
    }
    if (n != 0) {
        out->lx /= n;
        out->ly /= n;
        out->lz /= n;
        out->rx /= n;
        out->ry /= n;
        out->rz /= n;
    }
    return usable;
}

static bool left_signature(const snap_mag_t *mag)
{
    const snap_mag_axes_t *m = &mag->mean;
    const long dy = m->ry - mag->bsp.baseline_right_y;
    /* Only an entire window of int16 overflow codes can average INT16_MIN.
     * Left Y alone also overflows at rest. A shifted TOP can saturate both. */
    return m->lx == INT16_MIN && m->ly == INT16_MIN &&
           m->lz - mag->idle_lz >= LEFT_MIN_Z_RISE &&
           m->rx - mag->idle_rx >= LEFT_MIN_RIGHT_X_RISE &&
           dy >= -LEFT_MAX_RIGHT_Y_DRIFT && dy <= LEFT_MAX_RIGHT_Y_DRIFT;
}

esp_err_t snap_mag_process(snap_mag_t *mag, const mosaico_mag_sample_t *sample,
                           mosaico_mag_classification_t *result)
{
    const bool calibrating = !mag->bsp.baseline_ready;
    /* S31 V1 may accept the missed low-Z LEFT pose as the idle baseline.
     * Require a fresh, separated window including after RECALIBRATE. */
    if (calibrating && sample->left.valid &&
            sample->left.x == INT16_MIN && sample->left.y == INT16_MIN) {
        snap_mag_reset(mag);
        *result = (mosaico_mag_classification_t){
            .timestamp_ms = sample->timestamp_ms, .saturated = true,
        };
        return ESP_OK;
    }

    const esp_err_t err = mosaico_mag_classifier_process(&mag->bsp, sample, result);
    if (err != ESP_OK) {
        return err;
    }
    mag->bsp_mask = result->edge_mask;
    const bool usable = read_window(&mag->bsp, &mag->mean);
    if (calibrating && mag->bsp.baseline_ready) {
        mag->idle_lz = mag->mean.lz;
        mag->idle_rx = mag->mean.rx;
        mag->reference_valid = usable;
    }
    /* LEFT recovery only fills empty classifications. Qualify BOTTOM separately. */
    if (result->valid && result->edge_mask == 0 && mag->reference_valid && usable &&
            left_signature(mag)) {
        result->edge_mask = MOSAICO_EDGE_MASK_LEFT;
    }
    result->edge_mask = snap_mag_guard_bottom(mag, result->valid ? result->edge_mask : 0,
                                              mag->mean.ry - mag->bsp.baseline_right_y);
    return ESP_OK;
}
