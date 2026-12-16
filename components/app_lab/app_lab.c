// SPDX-License-Identifier: Apache-2.0
#include "app_lab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bundle_gsp.h"

#define LAB_REFRESH_MS 100
#define LAB_TEXT_MAX 40

enum {
    TXT_SELF,
    TXT_PHASE,
    TXT_HINT,
    TXT_SENSORS,
    TXT_PARTNER,
    TXT_POSE,
    TXT_DOCKS,
    TXT_APART_PINGS,
    TXT_RX,
    TXT_COUNT,
};

typedef esp_gsp_err_t (*text_setter_t)(esp_gsp_handle_t, const char *);

static const text_setter_t TEXT_SETTERS[TXT_COUNT] = {
    [TXT_SELF] = gsp_lab_self_id_set_text,
    [TXT_PHASE] = gsp_lab_phase_set_text,
    [TXT_HINT] = gsp_lab_hint_set_text,
    [TXT_SENSORS] = gsp_lab_sensors_set_text,
    [TXT_PARTNER] = gsp_lab_partner_set_text,
    [TXT_POSE] = gsp_lab_pose_set_text,
    [TXT_DOCKS] = gsp_lab_docks_set_text,
    [TXT_APART_PINGS] = gsp_lab_apart_pings_set_text,
    [TXT_RX] = gsp_lab_rx_set_text,
};

struct app_lab {
    esp_gsp_handle_t ui;
    app_lab_source_t source;
    void *timer;
    char shown[TXT_COUNT][LAB_TEXT_MAX];
    int shown_phase; /* -1 = none yet */
    esp_gsp_err_t last_error;
};

static void remember(struct app_lab *lab, esp_gsp_err_t err)
{
    if (err != ESP_GSP_OK) {
        lab->last_error = err;
    }
}

static void set_text(struct app_lab *lab, int slot, const char *text)
{
    if (strncmp(lab->shown[slot], text, LAB_TEXT_MAX - 1) == 0) {
        return;
    }
    const esp_gsp_err_t err = TEXT_SETTERS[slot](lab->ui, text);
    remember(lab, err);
    if (err == ESP_GSP_OK) {
        snprintf(lab->shown[slot], LAB_TEXT_MAX, "%s", text);
    }
}

static void show_phase(struct app_lab *lab, snap_phase_t phase)
{
    if (lab->shown_phase == (int)phase) {
        return;
    }
    remember(lab, gsp_lab_phase_search_set_visible(lab->ui, phase == SNAP_PHASE_SEARCHING));
    remember(lab, gsp_lab_phase_docked_set_visible(lab->ui, phase == SNAP_PHASE_DOCKED));
    remember(lab, gsp_lab_phase_apart_set_visible(lab->ui, phase == SNAP_PHASE_APART));
    remember(lab, gsp_lab_phase_lost_set_visible(lab->ui, phase == SNAP_PHASE_LOST));
    lab->shown_phase = (int)phase;
}

const char *app_lab_hint(const snap_link_view_t *v)
{
    if (v->calibration == SNAP_CAL_UNAVAILABLE) {
        return "Magnetometers unavailable";
    }
    /* Saturation is normal while docked; it only blocks a baseline that is not ready. */
    if (v->saturated && v->calibration != SNAP_CAL_READY) {
        return "Too close: separate + RECALIBRATE";
    }
    if (v->calibration == SNAP_CAL_FAILED) {
        return "Keep boards apart and still";
    }
    if (v->calibration == SNAP_CAL_CALIBRATING) {
        return "Calibrating - keep boards apart";
    }
    switch (v->phase) {
    case SNAP_PHASE_SEARCHING:
        return v->detected_edges ? "Edge felt - waiting for partner" :
               "Snap two edges together";
    case SNAP_PHASE_DOCKED:
        return "Paired! Now pull the boards apart";
    case SNAP_PHASE_APART:
        return v->pings_since_apart > 0 ? "Link survives separation" :
               "Apart - waiting for first ping";
    case SNAP_PHASE_LOST:
        return "No signal - move closer";
    default:
        return "";
    }
}

static void render(struct app_lab *lab, const snap_link_view_t *v)
{
    char buf[LAB_TEXT_MAX];
    char part[16];

    snprintf(buf, sizeof(buf), "ME %s", snap_short_id(v->self_id, part, sizeof(part)));
    set_text(lab, TXT_SELF, buf);
    show_phase(lab, v->phase);
    set_text(lab, TXT_PHASE, snap_phase_name(v->phase));
    set_text(lab, TXT_HINT, app_lab_hint(v));

    char edges[16];
    snprintf(buf, sizeof(buf), "%s  %s", snap_cal_name(v->calibration),
             snap_edges_text(v->detected_edges, edges, sizeof(edges)));
    set_text(lab, TXT_SENSORS, buf);
    set_text(lab, TXT_PARTNER, snap_short_id(v->partner_id, part, sizeof(part)));
    set_text(lab, TXT_POSE, snap_pose_text(v->local_edge, v->peer_edge, v->rotation,
                                           buf, sizeof(buf)));
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)v->dock_count);
    set_text(lab, TXT_DOCKS, buf);
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)v->pings_since_apart);
    set_text(lab, TXT_APART_PINGS, buf);

    if (v->ms_since_rx == SNAP_LINK_NEVER) {
        snprintf(buf, sizeof(buf), "never");
    } else if (v->ms_since_rx >= 10000) {
        snprintf(buf, sizeof(buf), "%lus ago", (unsigned long)(v->ms_since_rx / 1000));
    } else if (v->rssi == INT8_MIN) {
        snprintf(buf, sizeof(buf), "%lums", (unsigned long)v->ms_since_rx);
    } else {
        /* Round age to 50 ms so the label does not redraw every tick. */
        snprintf(buf, sizeof(buf), "%lums %ddBm %ums",
                 (unsigned long)(v->ms_since_rx / 50 * 50), v->rssi, (unsigned)v->rtt_ms);
    }
    set_text(lab, TXT_RX, buf);
}

static void refresh_tick(esp_gsp_handle_t ui, void *ctx)
{
    (void)ui;
    struct app_lab *lab = ctx;
    snap_link_view_t view;
    if (lab->source.read(&view, lab->source.ctx)) {
        render(lab, &view);
    }
}

static void on_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    (void)ui;
    struct app_lab *lab = ctx;
    if (gsp_lab_event_is_recalibrate(event) && lab->source.recalibrate) {
        lab->source.recalibrate(lab->source.ctx);
    }
}

esp_gsp_err_t app_lab_create(esp_gsp_handle_t ui, const app_lab_source_t *source,
                             app_lab_handle_t *out_handle)
{
    if (!out_handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;
    if (!ui || !source || !source->read) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_lab *lab = calloc(1, sizeof(*lab));
    if (!lab) {
        return ESP_GSP_ERR_NO_MEM;
    }
    lab->ui = ui;
    lab->source = *source;
    lab->shown_phase = -1;
    lab->timer = esp_gsp_timer_create(ui, LAB_REFRESH_MS, refresh_tick, lab);
    if (!lab->timer) {
        free(lab);
        return ESP_GSP_ERR_NO_MEM;
    }
    esp_gsp_err_t err = esp_gsp_on_event(ui, on_event, lab);
    if (err != ESP_GSP_OK) {
        (void)esp_gsp_timer_delete(ui, lab->timer);
        free(lab);
        return err;
    }
    *out_handle = lab;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_lab_destroy(app_lab_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_lab *lab = *handle;
    if (!lab) {
        return ESP_GSP_OK;
    }
    esp_gsp_err_t err = esp_gsp_on_event(lab->ui, NULL, NULL);
    if (err == ESP_GSP_OK && lab->timer) {
        err = esp_gsp_timer_delete(lab->ui, lab->timer);
    }
    if (err != ESP_GSP_OK) {
        return err;
    }
    free(lab);
    *handle = NULL;
    return ESP_GSP_OK;
}
