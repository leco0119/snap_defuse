// SPDX-License-Identifier: Apache-2.0
#include "app_play.h"
#include "app_link.h"
#include "game_display.h"
#include "sd_radio.h"
#include "sd_view.h"
#include "sound.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_iris.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <string.h>

#define TAG "snap_game"
enum { TOUCH_MS=10, DRAW_MS=40, HEALTH_LOG_MS=5000 };
typedef struct { int x,y; bool down; } point_t;
typedef struct {
    sd_state_t state;
    sd_touch_t touch;
    uint32_t age, id;
    uint8_t side,cal,edge;
    bool lost;
} frame_t;

/* Mutable game and gesture state are exclusively owned by the link task.
   Sampling and presentation exchange only values through FreeRTOS queues. */
static struct {
    QueueHandle_t points,frames;
    sd_radio_t radio;
    sd_touch_t touch;
    frame_t last;
    uint8_t wire[SD_AIR_BYTES];
    uint32_t last_log, last_draw;
    bool started;
} game;
static const char *const phases[]={"pair","lobby","armed","play","vent","result"};

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time()/1000); }

static void receive(uint64_t src,uint32_t boot,uint32_t seq,const uint8_t *data,
                    size_t len,uint32_t now)
{
    if (!game.started) return;
    sd_radio_receive(&game.radio,src,boot,seq,data,len,now);
}

static void sample(void *unused)
{
    (void)unused;
    point_t old={0};
    unsigned errors=0;
    TickType_t wake=xTaskGetTickCount();
    for (;;) {
        point_t pt=old;
        esp_err_t err=game_display_touch(&pt.x,&pt.y,&pt.down);
        if (err==ESP_OK) {
            if (pt.down!=old.down || (pt.down && (pt.x!=old.x || pt.y!=old.y))) {
                if (xQueueSend(game.points,&pt,0)==pdTRUE) old=pt;
            }
        } else if (err!=ESP_ERR_NOT_FINISHED && errors++%200==0) ESP_LOGW(TAG,"SDTOUCH read=%s",esp_err_to_name(err));
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(TOUCH_MS));
    }
}

static void input(sd_radio_t *r,uint32_t now)
{
    const sd_state_t *s=&r->peer.game.state;
    point_t p;
    while (xQueueReceive(game.points,&p,0)==pdTRUE) {
        if (s->phase==SD_PAIR) {
            if (!p.down && r->links[r->side].calibration==SNAP_CAL_FAILED)
                app_link_request_recalibration();
            continue;
        }
        if (!r->online) { game.touch.down=p.down; game.touch.cancelled=true; continue; }
        uint8_t value=0;
        bool agent=r->side==s->agent;
        int op=sd_gesture(&game.touch,s,agent,p.x,p.y,p.down,&value);
        if (op>=0) {
            bool ok=sd_radio_input(r,s->round,(uint8_t)op,value,now);
            if (!ok && op==SD_GATE) game.touch.held=0;
            ESP_LOGI(TAG,"SDINPUT op=%d value=%u accepted=%d seq=%" PRIu32,op,value,ok,r->input_seq);
        }
        if (!p.down) {
            ESP_LOGI(TAG,"SDTOUCH from=%d,%d to=%d,%d op=%d tab=%u mark=%u rows=%u cancel=%u",
                     game.touch.start_x,game.touch.start_y,p.x,p.y,op,
                     game.touch.tab,game.touch.bookmark[game.touch.tab],(unsigned)game.touch.rows,
                     (unsigned)game.touch.cancelled);
        }
    }
}

static game_fx_t feedback(const sd_state_t *s,const sd_state_t *old,bool agent)
{
    if (s->phase!=old->phase) {
        if (s->phase==SD_RESULT) return s->result==SD_CLEAR?FX_WIN:FX_FAIL;
        if (s->phase==SD_VENT) return FX_VENT;
        if (s->phase==SD_PLAY) return FX_START;
        if (s->phase==SD_ARMED) return FX_READY;
        if (s->phase==SD_LOBBY && old->phase==SD_PAIR) return FX_PAIR;
    }
    if (s->round!=old->round) return FX_NONE;
    if (s->strikes>old->strikes) return !agent && sd_in_map(s)?FX_NONE:FX_STRIKE;
    if (s->fw.gate && s->fw.gate!=old->fw.gate) return FX_READY;
    if (agent && s->note==SD_PUSHED && old->note!=SD_PUSHED) return FX_OPEN;
    if (s->vents>old->vents || (s->solved!=old->solved && s->phase==SD_PLAY)) return FX_SOLVE;
    if (s->focus && s->focus!=old->focus && agent) return FX_OPEN;
    if (agent && s->remaining && s->remaining<=10000 &&
        (s->remaining+999)/1000!=(old->remaining+999)/1000) return FX_TICK;
    return FX_NONE;
}

static uint16_t tick(const snap_link_t *link,uint32_t boot,uint32_t now)
{
    sd_radio_t *r=&game.radio;
    if (!game.started) {
        sd_radio_init(r,boot,esp_random(),now);
        game.started=true;
    }
    sd_radio_step(r,link,now);
    const sd_state_t *s=&r->peer.game.state;
    const sd_state_t *old=&game.last.state;
    if (old->round!=s->round || old->agent!=s->agent || s->phase==SD_PAIR)
        game.touch=(sd_touch_t){0};
    if (!r->online || (game.touch.held && !r->pending)) {
        game.touch.held=0;
        game.touch.cancelled=true;
    }
    input(r,now);
    size_t len=sd_radio_transmit(r,game.wire,now);
    if (len) {
        esp_err_t err=app_link_send_game(game.wire,len);
        if (err!=ESP_OK) ESP_LOGW(TAG,"SDTX %s",esp_err_to_name(err));
    }
    bool lost=!r->online && s->phase!=SD_PAIR;
    bool changed=s->round!=old->round || s->phase!=old->phase || s->agent!=old->agent ||
        s->ready!=old->ready || s->mission!=old->mission || s->solved!=old->solved ||
        s->focus!=old->focus || s->strikes!=old->strikes || s->note!=old->note ||
        s->fw.pos!=old->fw.pos || s->fw.gate!=old->fw.gate ||
        s->vents!=old->vents || s->docked!=old->docked || s->can_snap!=old->can_snap ||
        link->calibration!=game.last.cal || lost!=game.last.lost;
    game_fx_t fx=feedback(s,old,s->agent==r->side);
    if (fx!=FX_NONE) sound_push(fx);
    static const uint16_t pulse[]={ [FX_READY]=32,[FX_START]=85,[FX_SOLVE]=60,
        [FX_STRIKE]=160,[FX_VENT]=60,[FX_WIN]=220,[FX_FAIL]=300,[FX_TICK]=0 };
    if (changed || now-game.last_log>=(s->phase==SD_PAIR?HEALTH_LOG_MS:2000)) {
        game.last_log=now;
        ESP_LOGI(TAG,"SDGAME side=%u role=%c phase=%s round=%" PRIu32 " seed=%08" PRIx32
                 " ready=%u focus=%u done=%u err=%u ms=%" PRIu32 " note=%u result=%u"
                 " dock=%d can=%d session=%08" PRIx32 " online=%d rev=%" PRIu32
                 " cal=%u tx=%" PRIu32 " rx=%" PRIu32 " fx=%u vents=%u",
                 r->side,s->agent==r->side?'A':'E',phases[s->phase],s->round,s->seed,
                 s->ready,s->focus,s->solved,s->strikes,s->remaining,s->note,s->result,
                 s->docked,s->can_snap,link->docked_session,r->online,r->peer.revision,
                 (unsigned)link->calibration,r->sent,r->received,(unsigned)fx,s->vents);
        if (s->mission==SD_FIREWALL && (s->focus==2 || old->focus==2))
            ESP_LOGI(TAG,"SDFW side=%u role=%c round=%" PRIu32 " epoch=%u t=%" PRIu32
                     " pos=%u safe=%u goal=%u laser=%u gate=%u left=%u note=%u",
                     r->side,s->agent==r->side?'A':'E',s->round,s->fw.epoch,s->elapsed,
                     s->fw.pos,s->fw.safe,s->fw.goal,fw_laser_cell(s->elapsed),
                     s->fw.gate,s->fw.left_ms,s->note);
        if (s->phase==SD_RESULT && old->phase!=SD_RESULT)
            ESP_LOGI(TAG,"SDSPLIT elapsed=%" PRIu32 " three=%" PRIu32 " four=%" PRIu32 " last=%u",
                     s->elapsed,s->split[0],s->split[1],s->last_wire);
    }
    bool redraw=changed || now-game.last_draw>=DRAW_MS ||
        memcmp(&game.touch,&game.last.touch,sizeof game.touch)!=0;
    game.last.state=*s;
    game.last.touch=game.touch;
    game.last.side=r->side;
    game.last.edge=(uint8_t)link->local_edge;
    game.last.id=(uint32_t)(link->self_id&0xffffff);
    game.last.lost=lost;
    game.last.cal=(uint8_t)link->calibration;
    game.last.age=s->agent==r->side?0:now-r->last_state;
    if (redraw) {
        game.last_draw=now;
        xQueueOverwrite(game.frames,&game.last);
    }
    return pulse[fx];
}

static sd_view_t board_view(const frame_t *f)
{
    return (sd_view_t){.s=&f->state,.touch=&f->touch,.device=f->side,
        .now=now_ms(),.snapshot_age=f->age,.lost=f->lost,.hardware=true,
        .calibration=f->cal,.edge=f->edge,.device_suffix=f->id};
}

static void render(void *unused)
{
    (void)unused;
    static frame_t frame, previous;
    uint32_t start=now_ms(),frames=0,clocks=0,skipped=0,draw_us=0,lcd_us=0;
    bool first=true;
    for (;;) {
        if (xQueueReceive(game.frames,&frame,portMAX_DELAY)!=pdTRUE) continue;
        sd_view_t view=board_view(&frame),old=board_view(&previous);
        int64_t begin=esp_timer_get_time();
        sd_draw_t update=sd_render_update(game_display_buffer(),SD_WIDTH,&view,first?NULL:&old);
        if (update!=SD_DRAW_NONE) {
            int64_t rendered=esp_timer_get_time();
            esp_err_t err=update==SD_DRAW_CLOCK?
                game_display_present_area(SD_CLOCK_X,SD_CLOCK_Y,SD_CLOCK_W,SD_CLOCK_H):
                game_display_present();
            if (err!=ESP_OK) {
                ESP_LOGE(TAG,"LCD stopped: %s",esp_err_to_name(err));
                vTaskDelete(NULL);
                return;
            }
            draw_us+=(uint32_t)(rendered-begin);
            lcd_us+=(uint32_t)(esp_timer_get_time()-rendered);
            if (first) {
                first=false;
                err=esp_iris_mark_healthy();
                ESP_LOGI(TAG,"SDM3 first frame 480x480 healthy=%s",esp_err_to_name(err));
            }
            previous=frame;
            ++frames;
            if (update==SD_DRAW_CLOCK) ++clocks;
        } else ++skipped;
        uint32_t elapsed=now_ms()-start;
        if (elapsed>=10000) {
            ESP_LOGI(TAG,"SDPERF fps_x10=%" PRIu32 " internal=%u stack=%u clock=%" PRIu32
                     " skip=%" PRIu32 " draw_us=%" PRIu32 " lcd_us=%" PRIu32,
                     frames*10000/elapsed,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)uxTaskGetStackHighWaterMark(NULL),clocks,skipped,
                     frames?draw_us/frames:0,frames?lcd_us/frames:0);
            start=now_ms(); frames=clocks=skipped=draw_us=lcd_us=0;
        }
        vTaskDelay(1);
    }
}

esp_err_t app_play_start(void)
{
    ESP_RETURN_ON_ERROR(game_display_start(),TAG,"game screen");
    esp_err_t audio=sound_init();
    if (audio!=ESP_OK) ESP_LOGE(TAG,"SDAUDIO unavailable %s",esp_err_to_name(audio));
    game.points=xQueueCreate(24,sizeof(point_t));
    game.frames=xQueueCreate(1,sizeof(frame_t));
    if (!game.points || !game.frames) return ESP_ERR_NO_MEM;
    const app_link_game_t handler={.tick=tick,.receive=receive};
    ESP_RETURN_ON_ERROR(app_link_start_game(&handler),TAG,"game link");
    if (xTaskCreate(sample,"game_touch",4096,NULL,5,NULL)!=pdPASS ||
        xTaskCreatePinnedToCore(render,"game_render",8192,NULL,3,NULL,1)!=pdPASS)
        return ESP_ERR_NO_MEM;
    return ESP_OK;
}
