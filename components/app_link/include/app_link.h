// SPDX-License-Identifier: Apache-2.0
#pragma once

/*
 * Device link service: magnetometers -> contact sessions -> partner, plus an
 * ESP-NOW ping that keeps running after the boards are pulled apart.
 *
 * Owns Wi-Fi (STA on a fixed channel, never connects to an access point),
 * ESP-NOW, both BMM150 magnetometers and the vibration motor until reboot.
 * All radio and sensor work runs on one private task; callers only read
 * copied snapshots.
 */

#include <stdbool.h>
#include "esp_err.h"
#include "snap_link.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Both boards must use the same network ID and channel. */
#define APP_LINK_NETWORK_ID 0x50414E53U /* "SNAP" */
#define APP_LINK_CHANNEL 1U

/* Called only by the link task. Never block in these callbacks or retain pointers. */
typedef struct {
    uint16_t (*tick)(const snap_link_t *link, uint32_t boot_id, uint32_t now_ms);
    void (*receive)(uint64_t source, uint32_t boot_id, uint32_t seq,
                    const uint8_t *data, size_t size, uint32_t now_ms);
} app_link_game_t;
esp_err_t app_link_start_game(const app_link_game_t *game);
/* Link task only. Wireless pairing never creates a magnetic contact. */
void app_link_wireless_touch(bool down,int x,int y,uint32_t now);
unsigned app_link_wireless_status(uint32_t now,bool waiting);
void app_link_leave_wireless(void);
void app_link_set_haptics(bool enabled);
/* Only from tick. Routes a single app frame to the current partner. */
esp_err_t app_link_send_game(const uint8_t *data, size_t length);
/* Link task only. Reserve even silent gaps, then release with (false,false).
 * Repeated levels do not write the motor again. */
esp_err_t app_link_pattern_motor(bool reserve, bool on);

/** Start the link task. Call once after nvs_flash_init(). No stop API. */
esp_err_t app_link_start(void);

/** Copy the latest view. Safe from any task. Returns false before start. */
bool app_link_read(snap_link_view_t *out_view);

/** Ask the link task to restart magnetometer calibration (boards apart!). */
void app_link_request_recalibration(void);

#ifdef __cplusplus
}
#endif
