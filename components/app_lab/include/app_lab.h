// SPDX-License-Identifier: Apache-2.0
#pragma once

/*
 * Link Lab screen controller (portable: device and PC simulator).
 *
 * It never talks to the radio. The composition root supplies a read callback
 * that copies the latest snap_link_view_t and an optional recalibrate action.
 * A 100 ms GSP timer polls the view and updates only labels whose text changed.
 */

#include <stdbool.h>
#include "esp_gsp.h"
#include "snap_link.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct app_lab *app_lab_handle_t;

typedef struct {
    /** Copy the latest view; return false if none is available yet. Thread-safe. */
    bool (*read)(snap_link_view_t *out_view, void *ctx);
    /** Called on the UI task when RECALIBRATE is tapped. May be NULL. */
    void (*recalibrate)(void *ctx);
    void *ctx;
} app_lab_source_t;

/** Create the controller; ui and source->read must outlive it. */
esp_gsp_err_t app_lab_create(esp_gsp_handle_t ui, const app_lab_source_t *source,
                             app_lab_handle_t *out_handle);

/** Quiesce GSP dispatch first. Clears *handle on success. */
esp_gsp_err_t app_lab_destroy(app_lab_handle_t *handle);

/** Static hint-line text for a view (exposed for tests). */
const char *app_lab_hint(const snap_link_view_t *view);

#ifdef __cplusplus
}
#endif
