// SPDX-License-Identifier: Apache-2.0
/*
 * PC simulator adapter. There is no radio or magnetometer on the PC, so a
 * scripted 18-second timeline feeds the REAL snap_link model the same events
 * the device produces: calibrate, snap, pull apart, pings, signal loss,
 * reconnect, re-dock at 180 degrees. RECALIBRATE restarts the script.
 */
#include <stdio.h>
#include <time.h>

#include "app_lab.h"
#include "gsp_sim_bridge.h"
#include "snap_link.h"

#define SIM_SELF 0x00A1B2C3D4E5F6ULL
#define SIM_PEER 0x00112233445566ULL
#define SIM_LOOP_MS 18000U
#define SIM_PING_MS 250U

static struct {
    app_lab_handle_t controller;
    snap_link_t model;
    uint32_t start_ms;
    uint32_t last_step_ms; /* script time already applied */
    uint32_t loop;
} sim;

static uint32_t wall_ms(void)
{
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000U + (uint64_t)ts.tv_nsec / 1000000U);
}

static void restart_script(void)
{
    snap_link_init(&sim.model, SIM_SELF);
    sim.start_ms = wall_ms();
    sim.last_step_ms = 0;
}

static bool in_window(uint32_t from, uint32_t to, uint32_t at)
{
    return at >= from && at < to;
}

/* Apply every script event in (last_step_ms, t]; events are on a 10 ms grid. */
static void advance_to(uint32_t t, uint32_t now)
{
    for (uint32_t s = sim.last_step_ms + 10; s <= t; s += 10) {
        const uint32_t at = now - (t - s);
        if (s == 1500) {
            snap_link_set_sensor(&sim.model, SNAP_CAL_READY, 0, false);
        } else if (s == 2800) {
            snap_link_set_sensor(&sim.model, SNAP_CAL_READY, SNAP_EDGE_MASK_RIGHT, false);
        } else if (s == 3000) {
            snap_link_on_attached(&sim.model, SIM_PEER, 1 + sim.loop * 2, SNAP_EDGE_RIGHT,
                                  SNAP_EDGE_LEFT, 0, at);
        } else if (s == 6000) {
            snap_link_set_sensor(&sim.model, SNAP_CAL_READY, 0, false);
            snap_link_on_detached(&sim.model, SIM_PEER, 1 + sim.loop * 2, at);
        } else if (s == 14800) {
            snap_link_set_sensor(&sim.model, SNAP_CAL_READY, SNAP_EDGE_MASK_RIGHT, false);
        } else if (s == 15000) {
            snap_link_on_attached(&sim.model, SIM_PEER, 2 + sim.loop * 2, SNAP_EDGE_RIGHT,
                                  SNAP_EDGE_RIGHT, 180, at);
        }
        /* Pings while partnered, except a 3 s dropout to show SIGNAL LOST. */
        const bool pinging = s >= 3000 && !in_window(10000, 13000, s);
        if (pinging && s % SIM_PING_MS == 0) {
            snap_link_on_rx(&sim.model, SIM_PEER, (int8_t)(-48 - (int)(s / 1000 % 7)), at);
            snap_link_on_rtt(&sim.model, SIM_PEER, 6 + s / 1000 % 5);
        }
    }
    sim.last_step_ms = t - t % 10;
}

static bool sim_read(snap_link_view_t *out, void *ctx)
{
    (void)ctx;
    const uint32_t now = wall_ms();
    uint32_t t = now - sim.start_ms;
    if (t >= SIM_LOOP_MS) {
        sim.loop++;
        restart_script();
        t = 0;
    }
    advance_to(t, now);
    snap_link_view(&sim.model, now, out);
    return true;
}

static void sim_recalibrate(void *ctx)
{
    (void)ctx;
    restart_script();
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    restart_script();
    const app_lab_source_t source = {.read = sim_read, .recalibrate = sim_recalibrate};
    return app_lab_create(ui, &source, &sim.controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    const esp_gsp_err_t err = app_lab_destroy(&sim.controller);
    if (err != ESP_GSP_OK) {
        fprintf(stderr, "lab_backend: cleanup failed (%d)\n", err);
    }
}
