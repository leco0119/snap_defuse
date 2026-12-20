// SPDX-License-Identifier: Apache-2.0
/*
 * Magnetic contact handling follows the BSP dual_screen_pong example
 * (pong_docking.c, CC0-1.0), with one deliberate difference: contact itself
 * is the pairing step, and the partner is kept after the session detaches so
 * gameplay traffic can continue at a distance over plain ESP-NOW.
 */
#include "app_link.h"

#include <inttypes.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>

#include "bsp/magnetometer.h"
#include "bsp/motor.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mosaico_mag_classifier.h"
#include "mosaico_peer_link.h"
#include "mosaico_peer_session.h"
#include "snap_dock.h"
#include "snap_mag.h"
#include "snap_ping.h"
#include "snap_wireless.h"

static const char *TAG = "app_link";

#define LINK_TASK_PERIOD_MS 10U
#define LINK_SAMPLE_PERIOD_MS 50U
#define LINK_PING_PERIOD_MS 250U
#define LINK_RX_DEPTH 32U
#define LINK_TASK_STACK 8192U
#define LINK_TASK_PRIORITY 5U
#define MOTOR_ATTACH_MS 80U
#define MOTOR_DETACH_MS 35U

/*
 * MAGRAW diagnostics for the side-edge instability investigation. Lines are
 * emitted when the classified edge mask changes, at most every
 * LINK_MAG_RAW_PERIOD_MS while an edge is classified or any reading exceeds
 * LINK_MAG_RAW_NEAR, and every LINK_MAG_RAW_CAL_PERIOD_MS while calibrating.
 * The BSP builds the BMM150 driver in int16 mode, where an axis overflow is
 * reported as BMM150_OVERFLOW_OUTPUT (-32768); "ovf" counts those samples.
 */
#define LINK_MAG_RAW_LOG_ENABLED 0
#define LINK_MAG_RAW_PERIOD_MS 250U
#define LINK_MAG_RAW_CAL_PERIOD_MS 1000U
#define LINK_MAG_RAW_NEAR 500
#define LINK_MAG_AXES 6U

typedef struct {
    int16_t min[LINK_MAG_AXES];   /* order: left x,y,z then right x,y,z */
    int16_t max[LINK_MAG_AXES];
    uint8_t overflow[LINK_MAG_AXES];
    uint8_t samples;
    uint32_t last_log_ms;
    mosaico_edge_mask_t last_mask;
    mosaico_edge_mask_t last_bsp_mask;
} mag_debug_t;

typedef struct {
    int8_t rssi;
    mosaico_peer_message_t message;
} link_rx_item_t;

typedef struct {
    bool started;
    bool mag_available;
    bool motor_available;
    uint64_t device_id;
    uint32_t ping_sequence;
    uint32_t last_sample_ms;
    uint32_t last_ping_ms;
    uint32_t motor_off_ms;
    bool motor_on, motor_reserved;
    mosaico_edge_mask_t detected_edges;
    bool saturated;
    snap_link_t model;
    snap_wireless_t wireless;
    bool silent,leave;
    snap_dock_t dock;
    snap_mag_t mag;
    mosaico_mag_presence_tracker_t presence;
    mosaico_peer_session_manager_t sessions;
    mag_debug_t mag_debug;
    QueueHandle_t rx_queue;
    SemaphoreHandle_t view_lock;
    snap_link_view_t published;
    bool has_published;
    atomic_bool recalibrate;
    app_link_game_t game;
} link_context_t;

static link_context_t s_link;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static bool elapsed(uint32_t now, uint32_t then, uint32_t period)
{
    return (uint32_t)(now - then) >= period;
}

static void motor_pulse(uint32_t now, uint32_t duration_ms)
{
    if (s_link.silent || !s_link.motor_available || s_link.motor_reserved) {
        return;
    }
    if (s_link.motor_on && (int32_t)(s_link.motor_off_ms-(now+duration_ms))>0) return;
    if (bsp_motor_set(true) == ESP_OK) {
        s_link.motor_on = true;
        s_link.motor_off_ms = now + duration_ms;
        ESP_LOGI(TAG, "SDMOTOR pulse=%u", (unsigned)duration_ms);
    }
}

void app_link_set_haptics(bool enabled)
{
    s_link.silent=!enabled;
    if (!enabled && s_link.motor_on) s_link.motor_off_ms=now_ms();
}

static void motor_service(uint32_t now)
{
    if (!s_link.motor_reserved && s_link.motor_on && (int32_t)(now - s_link.motor_off_ms) >= 0) {
        if (bsp_motor_set(false)==ESP_OK) s_link.motor_on=false;
    }
}

esp_err_t app_link_pattern_motor(bool reserve,bool on)
{
    if (!reserve && !s_link.motor_reserved) return ESP_OK;
    if (!s_link.motor_available) return ESP_ERR_INVALID_STATE;
    if (!reserve) on=false;
    s_link.motor_reserved=reserve;
    if (on==s_link.motor_on) return ESP_OK;
    esp_err_t err=bsp_motor_set(on);
    if (err==ESP_OK) s_link.motor_on=on;
    /* An unsuccessful stop must also be retried by the regular motor service. */
    if (!on) s_link.motor_off_ms=now_ms();
    return err;
}

/* ---- Radio receive: ESP-NOW callback context -> queue -> link task ---- */

static void peer_receive_callback(const uint8_t source_mac[6], int8_t rssi,
                                  const mosaico_peer_message_t *message, void *user_ctx)
{
    (void)source_mac;
    (void)user_ctx;
    const link_rx_item_t item = {.rssi = rssi, .message = *message};
    (void)xQueueSend(s_link.rx_queue, &item, 0);
}

static void send_ping_frame(uint64_t target, snap_ping_kind_t kind, uint32_t sequence,
                            uint32_t timestamp_ms)
{
    uint8_t wire[SNAP_PING_WIRE_SIZE];
    const snap_ping_t ping = {.kind = kind, .sequence = sequence,
                              .timestamp_ms = timestamp_ms};
    const size_t len = snap_ping_encode(&ping, wire, sizeof(wire));
    if (len == 0) {
        return;
    }
    const esp_err_t ret = mosaico_peer_link_send_broadcast_to(
        MOSAICO_PEER_MSG_APP_DATA, target, 0, MOSAICO_EDGE_NONE, MOSAICO_EDGE_NONE, 0,
        wire, len);
    if (ret != ESP_OK) {
        ESP_LOGD(TAG, "send ping kind=%d failed: %s", kind, esp_err_to_name(ret));
    }
}

/* ---- Contact sessions ---- */

static void session_event_callback(const mosaico_peer_session_event_t *event, void *ctx)
{
    (void)ctx;
    const uint32_t now = now_ms();
    switch (event->type) {
    case MOSAICO_PEER_SESSION_EVENT_SEND: {
        const esp_err_t ret = mosaico_peer_link_send_broadcast_to(
            event->message_type, event->target_id, event->session_id,
            event->local_edge, event->peer_edge, event->relative_rotation, NULL, 0);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "send contact frame type=%d failed: %s",
                     event->message_type, esp_err_to_name(ret));
        }
        break;
    }
    case MOSAICO_PEER_SESSION_EVENT_ATTACHED:
        snap_dock_open(&s_link.dock, &s_link.model, event, now);
        ESP_LOGI(TAG, "MAGLAB candidate peer=%012" PRIx64 " session=%08" PRIx32
                 " local=%s peer=%s rot=%u", event->peer_id, event->session_id,
                 snap_edge_name((snap_edge_t)event->local_edge),
                 snap_edge_name((snap_edge_t)event->peer_edge),
                 (unsigned)event->relative_rotation);
        break;
    case MOSAICO_PEER_SESSION_EVENT_DETACHED:
        if (snap_dock_close(&s_link.dock, &s_link.model, event->peer_id, event->session_id, now)) {
            motor_pulse(now, MOTOR_DETACH_MS);
            ESP_LOGI(TAG, "MAGLAB detached peer=%012" PRIx64 " session=%08" PRIx32
                     " reason=%d", event->peer_id, event->session_id, event->detach_reason);
        } else {
            ESP_LOGI(TAG, "MAGLAB uncounted session=%08" PRIx32 " reason=%d",
                     event->session_id, event->detach_reason);
        }
        break;
    default:
        break;
    }
}

static void presence_event_callback(const mosaico_mag_presence_event_t *event, void *ctx)
{
    (void)ctx;
    s_link.detected_edges = event->attached_mask;
    const esp_err_t ret = event->type == MOSAICO_MAG_PRESENCE_CONTACT ?
        mosaico_peer_session_local_contact(&s_link.sessions, event->edge, 0,
                                           event->timestamp_ms) :
        mosaico_peer_session_local_release(&s_link.sessions, event->edge,
                                           event->timestamp_ms);
    ESP_LOGI(TAG, "MAGLAB %s edge=%s mask=0x%x", event->type == MOSAICO_MAG_PRESENCE_CONTACT ?
             "contact" : "release", snap_edge_name((snap_edge_t)event->edge),
             (unsigned)event->attached_mask);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "session update for edge=%d failed: %s", event->edge,
                 esp_err_to_name(ret));
    }
}

static void release_all_edges(uint32_t now)
{
    static const mosaico_edge_t edges[] = {MOSAICO_EDGE_TOP, MOSAICO_EDGE_RIGHT,
                                           MOSAICO_EDGE_BOTTOM, MOSAICO_EDGE_LEFT
                                          };
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); ++i) {
        if (s_link.detected_edges & mosaico_edge_to_mask(edges[i])) {
            (void)mosaico_peer_session_local_release(&s_link.sessions, edges[i], now);
        }
    }
    s_link.detected_edges = 0;
}

static void disable_magnetics(const char *reason, uint32_t now)
{
    release_all_edges(now);
    s_link.mag_available = false;
    ESP_LOGW(TAG, "magnetic contact disabled: %s", reason);
}

static void mag_debug_reset_window(mag_debug_t *debug)
{
    for (size_t i = 0; i < LINK_MAG_AXES; ++i) {
        debug->min[i] = INT16_MAX;
        debug->max[i] = INT16_MIN;
        debug->overflow[i] = 0;
    }
    debug->samples = 0;
}

static void mag_debug_accumulate(mag_debug_t *debug, const struct bmm150_mag_data *left,
                                 const struct bmm150_mag_data *right)
{
    const int16_t values[LINK_MAG_AXES] = {left->x, left->y, left->z,
                                           right->x, right->y, right->z
                                          };
    for (size_t i = 0; i < LINK_MAG_AXES; ++i) {
        debug->min[i] = values[i] < debug->min[i] ? values[i] : debug->min[i];
        debug->max[i] = values[i] > debug->max[i] ? values[i] : debug->max[i];
        if (values[i] == BMM150_OVERFLOW_OUTPUT && debug->overflow[i] < UINT8_MAX) {
            debug->overflow[i]++;
        }
    }
    if (debug->samples < UINT8_MAX) {
        debug->samples++;
    }
}

static bool mag_debug_near(const mag_debug_t *debug)
{
    for (size_t i = 0; i < LINK_MAG_AXES; ++i) {
        if (abs(debug->min[i]) >= LINK_MAG_RAW_NEAR || abs(debug->max[i]) >= LINK_MAG_RAW_NEAR) {
            return true;
        }
    }
    return false;
}

static void mag_debug_maybe_log(mag_debug_t *debug, const mosaico_mag_classification_t *result,
                                uint32_t now)
{
    if (!LINK_MAG_RAW_LOG_ENABLED) {
        return;
    }
    if (debug->samples == 0) {
        return;
    }
    bool should_log;
    if (!result->valid) {
        /* Calibrating: a rejected baseline means an edge already looks present. */
        should_log = elapsed(now, debug->last_log_ms, LINK_MAG_RAW_CAL_PERIOD_MS);
    } else {
        const bool changed = result->edge_mask != debug->last_mask ||
                             s_link.mag.bsp_mask != debug->last_bsp_mask;
        const bool active = result->edge_mask != 0 || mag_debug_near(debug);
        should_log = changed ||
                     (active && elapsed(now, debug->last_log_ms, LINK_MAG_RAW_PERIOD_MS));
    }
    if (!should_log) {
        return;
    }
    const snap_mag_t *mag = &s_link.mag;
    const snap_mag_axes_t *avg = &mag->mean;
    const int16_t *lo = debug->min;
    const int16_t *hi = debug->max;
    const uint8_t *ovf = debug->overflow;
    ESP_LOGI(TAG, "MAGRAW %s mask=0x%x att=0x%x n=%u "
             "L x[%d,%d] y[%d,%d] z[%d,%d] R x[%d,%d] y[%d,%d] z[%d,%d] "
             "ovf L%u/%u/%u R%u/%u/%u avg L(%ld,%ld,%ld) R(%ld,%ld,%ld) dRy=%ld "
             "bsp=0x%x dLz=%ld dRx=%ld",
             result->valid ? "run" : "cal",
             (unsigned)result->edge_mask, (unsigned)s_link.presence.attached_mask,
             (unsigned)debug->samples,
             lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], lo[3], hi[3], lo[4], hi[4], lo[5], hi[5],
             ovf[0], ovf[1], ovf[2], ovf[3], ovf[4], ovf[5],
             avg->lx, avg->ly, avg->lz, avg->rx, avg->ry, avg->rz,
             avg->ry - mag->bsp.baseline_right_y, (unsigned)mag->bsp_mask,
             avg->lz - mag->idle_lz, avg->rx - mag->idle_rx);
    debug->last_mask = result->valid ? result->edge_mask : 0;
    debug->last_bsp_mask = mag->bsp_mask;
    debug->last_log_ms = now;
    mag_debug_reset_window(debug);
}

static void sample_magnetometers(uint32_t now)
{
    struct bmm150_mag_data right = {0};
    struct bmm150_mag_data left = {0};
    if (bsp_magnetometer_read(BSP_MAGNETOMETER_0, &right) != ESP_OK ||
            bsp_magnetometer_read(BSP_MAGNETOMETER_1, &left) != ESP_OK) {
        disable_magnetics("sensor read failed", now);
        return;
    }
    mag_debug_accumulate(&s_link.mag_debug, &left, &right);
    const mosaico_mag_sample_t sample = {
        .right = {.valid = true, .x = right.x, .y = right.y, .z = right.z},
        .left = {.valid = true, .x = left.x, .y = left.y, .z = left.z},
        .timestamp_ms = now,
    };
    mosaico_mag_classification_t classification = {0};
    const bool calibrating = !s_link.mag.bsp.baseline_ready;
    if (snap_mag_process(&s_link.mag, &sample, &classification) != ESP_OK) {
        disable_magnetics("classifier error", now);
        return;
    }
    if (calibrating && s_link.mag.bsp.baseline_ready) {
        ESP_LOGI(TAG, "MAGLAB baseline Lz=%ld Rx=%ld Ry=%ld reference=%d",
                 s_link.mag.idle_lz, s_link.mag.idle_rx, (long)s_link.mag.bsp.baseline_right_y,
                 s_link.mag.reference_valid);
    }
    s_link.saturated = classification.saturated;
    mag_debug_maybe_log(&s_link.mag_debug, &classification, now);
    /* Unlike Pong, keep sampling after CAL FAILED: the classifier keeps looking
     * for a clean window and the UI shows the state. */
    if (s_link.mag.bsp.calibration_state == MOSAICO_MAG_CALIBRATION_READY &&
            mosaico_mag_presence_tracker_process(&s_link.presence, &classification) !=
            ESP_OK) {
        disable_magnetics("presence tracker error", now);
    }
}

static snap_cal_t current_calibration(void)
{
    if (!s_link.mag_available) {
        return SNAP_CAL_UNAVAILABLE;
    }
    switch (s_link.mag.bsp.calibration_state) {
    case MOSAICO_MAG_CALIBRATION_READY:
        return SNAP_CAL_READY;
    case MOSAICO_MAG_CALIBRATION_FAILED:
        return SNAP_CAL_FAILED;
    default:
        return SNAP_CAL_CALIBRATING;
    }
}

static const snap_link_t *game_link(void)
{
    return s_link.wireless.link.manual_session?&s_link.wireless.link:&s_link.model;
}

void app_link_wireless_touch(bool down,int x,int y,uint32_t now)
{
    sw_touch(&s_link.wireless,down,x,y,now);
}

unsigned app_link_wireless_status(uint32_t now,bool waiting)
{
    snap_wireless_t *w=&s_link.wireless;
    if (!waiting && !w->link.manual_session && (w->token || w->down))
        sw_init(w,s_link.device_id,now);
    return waiting?sw_progress(w,now):0;
}

void app_link_leave_wireless(void) { s_link.leave=true; }

static void wireless_service(uint32_t now)
{
    snap_wireless_t *w=&s_link.wireless;
    if (s_link.leave) {
        if (w->link.manual_session) {
            const uint8_t end[]={'K','L',1};
            for (unsigned i=0;i<3;i++)
                (void)mosaico_peer_link_send_broadcast_to(MOSAICO_PEER_MSG_APP_DATA,
                    w->link.partner_id,w->link.manual_session,MOSAICO_EDGE_NONE,MOSAICO_EDGE_NONE,0,end,sizeof end);
        }
        sw_init(w,s_link.device_id,now);
        s_link.leave=false;
    }
    uint64_t target=0;
    uint8_t out[SW_BYTES];
    if (!sw_send(w,now,mosaico_peer_link_get_boot_id(),&target,out)) return;
    esp_err_t err=mosaico_peer_link_send_broadcast_to(MOSAICO_PEER_MSG_APP_DATA,target,0,
        MOSAICO_EDGE_NONE,MOSAICO_EDGE_NONE,0,out,sizeof out);
    if (err!=ESP_OK) ESP_LOGW(TAG,"wireless offer failed %s",esp_err_to_name(err));
}

/* ---- Frame dispatch ---- */

static void handle_rx(const link_rx_item_t *item, uint32_t now)
{
    const mosaico_peer_message_t *msg = &item->message;
    if (msg->source_id == 0 || msg->source_id == s_link.device_id ||
            (msg->target_id != 0 && msg->target_id != s_link.device_id)) {
        return;
    }
    if (msg->type >= MOSAICO_PEER_MSG_CONTACT_CLAIM &&
            msg->type <= MOSAICO_PEER_MSG_CONTACT_RELEASE) {
        /* Contact frames come from any nearby board: touching one is pairing. */
        const esp_err_t ret = mosaico_peer_session_receive(&s_link.sessions, msg, now);
        if (ret != ESP_OK) {
            ESP_LOGD(TAG, "contact frame from %012" PRIx64 " rejected: %s",
                     msg->source_id, esp_err_to_name(ret));
        }
        return;
    }
    if (msg->type == MOSAICO_PEER_MSG_GAME_EVENT) {
        snap_link_t *link = &s_link.model;
        if (snap_dock_receive(&s_link.dock, link, msg, now_ms())) {
            if (link->docked) {
                motor_pulse(now_ms(), MOTOR_ATTACH_MS);
                ESP_LOGI(TAG, "MAGLAB attached peer=%012" PRIx64 " session=%08" PRIx32
                         " local=%s peer=%s rot=%u", link->partner_id, link->docked_session,
                         snap_edge_name(link->local_edge), snap_edge_name(link->peer_edge),
                         (unsigned)link->rotation);
            }
            ESP_LOGI(TAG, "MAGLAB counted session=%08" PRIx32 " total=%" PRIu32 " active=%d",
                     link->docked_session, link->dock_count, link->docked);
        }
        return;
    }
    if (msg->type != MOSAICO_PEER_MSG_APP_DATA) {
        return;
    }
    if (s_link.game.receive && msg->payload_len==SW_BYTES && msg->payload[0]=='K' && msg->payload[1]=='J') {
        if (sw_receive(&s_link.wireless,now,msg->source_id,msg->target_id,item->rssi,msg->payload,msg->payload_len))
            ESP_LOGI(TAG,"SDWIRELESS paired peak=%d",s_link.wireless.peak);
        return;
    }
    if (msg->payload_len==3 && msg->payload[0]=='K' && msg->payload[1]=='L' && msg->payload[2]==1 &&
        msg->target_id==s_link.device_id && s_link.wireless.link.manual_session &&
        msg->session_id==s_link.wireless.link.manual_session && msg->source_id==s_link.wireless.link.partner_id) {
        sw_init(&s_link.wireless,s_link.device_id,now);
        return;
    }
    if (s_link.game.receive && msg->target_id == s_link.device_id &&
            msg->source_id == game_link()->partner_id && msg->payload_len>=3 &&
            msg->payload[0]=='K' && msg->payload[1]=='G') {
        s_link.game.receive(msg->source_id, msg->source_boot_id, msg->sequence,
                            msg->payload, msg->payload_len, now);
        return;
    }
    snap_ping_t ping;
    if (!snap_ping_decode(msg->payload, msg->payload_len, &ping)) {
        return;
    }
    if (!snap_link_on_rx(&s_link.model, msg->source_id, item->rssi, now)) {
        return; /* not our partner */
    }
    if (ping.kind == SNAP_PING_KIND_PING) {
        send_ping_frame(msg->source_id, SNAP_PING_KIND_PONG, ping.sequence,
                        ping.timestamp_ms);
    } else {
        snap_link_on_rtt(&s_link.model, msg->source_id, now - ping.timestamp_ms);
    }
}

static void publish(uint32_t now)
{
    snap_link_set_sensor(&s_link.model, current_calibration(), s_link.detected_edges,
                         s_link.saturated);
    snap_link_view_t view;
    snap_link_view(&s_link.model, now, &view);
    xSemaphoreTake(s_link.view_lock, portMAX_DELAY);
    s_link.published = view;
    s_link.has_published = true;
    xSemaphoreGive(s_link.view_lock);
}

static void link_task(void *arg)
{
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        const uint32_t now = now_ms();
        if (atomic_exchange(&s_link.recalibrate, false) && s_link.mag_available) {
            release_all_edges(now);
            snap_mag_reset(&s_link.mag);
            mosaico_mag_presence_tracker_reset(&s_link.presence);
            mag_debug_reset_window(&s_link.mag_debug);
            ESP_LOGI(TAG, "MAGLAB recalibration requested");
        }
        link_rx_item_t item;
        while (xQueueReceive(s_link.rx_queue, &item, 0) == pdTRUE) {
            handle_rx(&item, now);
        }
        mosaico_peer_session_tick(&s_link.sessions, now);
        if (s_link.mag_available && elapsed(now, s_link.last_sample_ms, LINK_SAMPLE_PERIOD_MS)) {
            s_link.last_sample_ms = now;
            sample_magnetometers(now);
        }
        const esp_err_t ret = snap_dock_tick(&s_link.dock, &s_link.model, now_ms());
        if (ret != ESP_OK) {
            ESP_LOGD(TAG, "dock confirmation send failed: %s", esp_err_to_name(ret));
        }
        if (snap_link_has_partner(&s_link.model) &&
                elapsed(now, s_link.last_ping_ms, LINK_PING_PERIOD_MS)) {
            s_link.last_ping_ms = now;
            send_ping_frame(s_link.model.partner_id, SNAP_PING_KIND_PING,
                            ++s_link.ping_sequence, now);
        }
        motor_service(now);
        publish(now_ms());
        if (s_link.game.tick) {
            wireless_service(now);
            uint16_t pulse=s_link.game.tick(game_link(), mosaico_peer_link_get_boot_id(), now);
            if (pulse) motor_pulse(now_ms(),pulse);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(LINK_TASK_PERIOD_MS));
    }
}

esp_err_t app_link_send_game(const uint8_t *data, size_t length)
{
    if (!data || !length || length>MOSAICO_PEER_PAYLOAD_SIZE) return ESP_ERR_INVALID_ARG;
    if (!game_link()->partner_id) return ESP_ERR_INVALID_STATE;
    return mosaico_peer_link_send_broadcast_to(MOSAICO_PEER_MSG_APP_DATA,
        game_link()->partner_id,0,MOSAICO_EDGE_NONE,MOSAICO_EDGE_NONE,0,data,length);
}

esp_err_t app_link_start(void)
{
    return app_link_start_game(NULL);
}

esp_err_t app_link_start_game(const app_link_game_t *game)
{
    ESP_RETURN_ON_FALSE(!s_link.started, ESP_ERR_INVALID_STATE, TAG, "already started");
    if (game) s_link.game=*game;
    s_link.rx_queue = xQueueCreate(LINK_RX_DEPTH, sizeof(link_rx_item_t));
    s_link.view_lock = xSemaphoreCreateMutex();
    ESP_RETURN_ON_FALSE(s_link.rx_queue && s_link.view_lock, ESP_ERR_NO_MEM, TAG,
                        "allocate queues");
    atomic_init(&s_link.recalibrate, false);

    mosaico_peer_link_config_t config = MOSAICO_PEER_LINK_CONFIG_DEFAULT();
    config.network_id = APP_LINK_NETWORK_ID;
    config.channel = APP_LINK_CHANNEL;
    config.receive_queue_depth = LINK_RX_DEPTH;
    ESP_RETURN_ON_ERROR(mosaico_peer_link_init(&config, peer_receive_callback, NULL),
                        TAG, "start ESP-NOW peer link");
    s_link.device_id = mosaico_peer_link_get_device_id();
    snap_link_init(&s_link.model, s_link.device_id);
    sw_init(&s_link.wireless,s_link.device_id,now_ms());
    ESP_RETURN_ON_ERROR(mosaico_peer_session_init(&s_link.sessions, s_link.device_id, NULL,
                        session_event_callback, NULL), TAG, "init contact sessions");

    /* Magnetics and motor are optional: without them the lab still shows radio state. */
    mag_debug_reset_window(&s_link.mag_debug);
    s_link.mag_available =
        snap_mag_init(&s_link.mag) == ESP_OK &&
        mosaico_mag_presence_tracker_init(&s_link.presence, NULL, presence_event_callback,
                                          NULL) == ESP_OK &&
        bsp_magnetometer_init_all() == ESP_OK;
    if (!s_link.mag_available) {
        ESP_LOGW(TAG, "magnetometers unavailable; contact pairing disabled");
    }
    s_link.motor_available = bsp_motor_init() == ESP_OK;
    ESP_LOGI(TAG, "SDHW sensors=%d motor=%d",s_link.mag_available,s_link.motor_available);

    s_link.started = true;
    publish(now_ms());
    ESP_RETURN_ON_FALSE(xTaskCreate(link_task, "snap_link", LINK_TASK_STACK, NULL,
                                    LINK_TASK_PRIORITY, NULL) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "create link task");
    ESP_LOGI(TAG, "MAGLAB started device=%012" PRIx64 " network=%08" PRIx32 " channel=%u",
             s_link.device_id, (uint32_t)APP_LINK_NETWORK_ID, (unsigned)APP_LINK_CHANNEL);
    return ESP_OK;
}

bool app_link_read(snap_link_view_t *out_view)
{
    if (!s_link.started || !out_view) {
        return false;
    }
    xSemaphoreTake(s_link.view_lock, portMAX_DELAY);
    const bool ok = s_link.has_published;
    if (ok) {
        *out_view = s_link.published;
    }
    xSemaphoreGive(s_link.view_lock);
    return ok;
}

void app_link_request_recalibration(void)
{
    if (s_link.started) {
        atomic_store(&s_link.recalibrate, true);
    }
}
