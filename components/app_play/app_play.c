// SPDX-License-Identifier: Apache-2.0
#include "app_play.h"
#include "app_link.h"
#include "game_display.h"
#include "sd_radio.h"
#include "sd_view.h"
#include "sound.h"
#include "bsp/imu.h"
#include "motion.h"
#include "score_store.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_iris.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdatomic.h>
#include <string.h>

#define TAG "snap_game"
enum { TOUCH_MS=10, DRAW_MS=40, HEALTH_LOG_MS=5000, IMU_MS=20 };
typedef struct { int x,y; bool down; uint32_t sampled_ms; } point_t;
typedef struct {
    sd_state_t state;
    sd_touch_t touch;
    sd_score_t score;
    uint32_t age, id, field_seq, expert_seq, wireless_ms;
    uint32_t revision, stamp, remote_input;
    uint8_t side,cal,edge;
    bool lost;
} frame_t;

/* One prepared frame in flight. The LCD task holds the slot through the
   final DMA completion. The renderer can draw the next snapshot meanwhile.
   Only the upstream snapshot queue may coalesce stale revisions. */
static struct {
    SemaphoreHandle_t free,ready;
    uint16_t *drawing;
    sd_maze_cache_t cache;
    frame_t frame;
    sd_draw_t update;
    uint32_t draw_us;
    TaskHandle_t renderer;
} screen;

/* Mutable game and gesture state are exclusively owned by the link task.
   Sampling and presentation exchange only values through FreeRTOS queues. */
static struct {
    QueueHandle_t points,frames,accel,saves;
    sd_profile_t initial_scores;
    uint8_t options;
    atomic_bool read_motion;
    motion_t motion;
    uint32_t tilt_log, pulse_edge, press_ms;
    uint32_t axis_sample, remote_input, state_rx;
    unsigned beat;
    bool imu_ready, sampled, last_lock, align_feedback;
    sd_radio_t radio;
    sd_touch_t touch;
    frame_t last;
    uint8_t wire[SD_AIR_BYTES];
    uint32_t last_log, last_draw, missing;
    bool started;
} game;
static const char *const phases[]={"pair","lobby","armed","play","vent","result"};

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time()/1000); }

static void receive(uint64_t src,uint32_t boot,uint32_t seq,const uint8_t *data,
                    size_t len,uint32_t now)
{
    if (!game.started) return;
    sd_radio_t *r=&game.radio;
    sd_game_t *g=&r->peer.game;
    const sd_state_t *s=&g->state;
    uint32_t a=g->seen[0],b=g->seen[1];
    bool matched=r->progress.exchange.matched;
    if (!sd_radio_receive(r,src,boot,seq,data,len,now)) return;
    if (data[3]==SD_PROGRESS_TYPE) {
        if (!matched && r->progress.exchange.matched) {
            const sd_profile_t *profile=&r->progress.book.profile;
            ESP_LOGI(TAG,"SDMERGE at=%" PRIu32 " round=%" PRIu32 " session=%08" PRIx32
                     " phase=%s cleared=%04x mission=%u best_cs=%u stars=%u",
                     now,s->round,r->progress.exchange.session,phases[s->phase],
                     (unsigned)sd_cleared(profile),s->mission,s->mission<SD_MISSIONS?profile->time_cs[s->mission]:0,s->mission<SD_MISSIONS?profile->stars[s->mission]:0);
        }
        return;
    }
    if (sd_in_maze(s)) {
        if (s->agent!=r->side) game.state_rx=now_ms();
        else if (a!=g->seen[0] || b!=g->seen[1]) game.remote_input=now_ms();
    }
    /* Match remote advances by input watermark. Each clock is local to
       its boot, not a shared or USB receive timestamp. */
    if (sd_module(sd_deck(s),s->focus)==MOD_SYNC && (a!=g->seen[0] || b!=g->seen[1]))
        ESP_LOGI(TAG,"SDACK role=%c at=%" PRIu32 " round=%" PRIu32 " fa=%" PRIu32 " ex=%" PRIu32
                 " x=%u y=%u epoch=%u first=%u delta_ms=%" PRIu32 " note=%u",
                 s->agent==r->side?'A':'E',now_ms(),s->round,g->seen[s->agent],g->seen[1-s->agent],
                 s->sl.x,s->sl.y,s->sl.epoch,s->sl.first,s->sl.delta_ms,s->note);
}

static void sample(void *unused)
{
    (void)unused;
    point_t old={0};
    unsigned errors=0;
    uint32_t sampled=0;
    TickType_t wake=xTaskGetTickCount();
    for (;;) {
        point_t pt=old;
        esp_err_t err=game_display_touch(&pt.x,&pt.y,&pt.down);
        if (err==ESP_OK) {
            if (pt.down!=old.down || (pt.down && (pt.x!=old.x || pt.y!=old.y))) {
                pt.sampled_ms=now_ms();
                if (xQueueSend(game.points,&pt,0)==pdTRUE) old=pt;
            }
        } else if (err!=ESP_ERR_NOT_FINISHED && errors++%200==0) ESP_LOGW(TAG,"SDTOUCH read=%s",esp_err_to_name(err));
        uint32_t now=now_ms();
        if (game.imu_ready && atomic_load(&game.read_motion) && now-sampled>=IMU_MS) {
            sampled=now;
            motion_sample_t a={.ms=now};
            if (bsp_imu_get_accel(&a.x,&a.y,&a.z)==ESP_OK)
                xQueueOverwrite(game.accel,&a);
            else if (errors++%200==0) ESP_LOGW(TAG,"SDIMU read=failed");
        }
        vTaskDelayUntil(&wake,pdMS_TO_TICKS(TOUCH_MS));
    }
}

/* Only new, valid sensor data may extend a tilt lease. The screen's role
   determines the one axis to use, even after swapping devices in the lobby. */
static void maze_sample(sd_radio_t *r,uint32_t now)
{
    const sd_state_t *s=&r->peer.game.state;
    const motion_t *m=&game.motion;
    uint32_t at=m->gravity.ms;
    if (!r->online || s->maze.phase>=MZ_DOCKED || now_ms()-at>SD_MAZE_FRAME_MS ||
        at-game.axis_sample<SD_MAZE_FRAME_MS) return;
    bool field=s->agent==r->side;
    int angle=motion_maze_angle(m,field);
    if (angle>MZ_LIMIT) angle=MZ_LIMIT;
    if (angle<-MZ_LIMIT) angle=-MZ_LIMIT;
    if (!sd_radio_input(r,s->round,SD_AXIS,(uint8_t)(angle+MZ_LIMIT),now)) return;
    game.axis_sample=at;
    ESP_LOGI(TAG,"SDAX role=%c round=%" PRIu32 " epoch=%u seq=%" PRIu32
             " at=%" PRIu32 " sent=%" PRIu32 " roll=%d pitch=%d angle=%d",
             field?'A':'E',s->round,s->sl.epoch,r->input_seq,at,now_ms(),m->roll,m->pitch,angle);
}

static void sample_pose(sd_radio_t *r,uint32_t now)
{
    sd_state_t *s=&r->peer.game.state;
    motion_t *m=&game.motion;
    bool active=s->phase==SD_PLAY && s->agent==r->side && sd_module(sd_deck(s),s->focus)==MOD_GRAVITY;
    bool pairing=s->phase==SD_PAIR;
    bool maze=sd_in_maze(s) && s->maze.phase<MZ_DOCKED;
    atomic_store(&game.read_motion,active || pairing || maze);
    motion_sample_t a;
    if (xQueueReceive(game.accel,&a,0)==pdTRUE) {
        if (motion_feed(m,a) && maze) maze_sample(r,now);
        if (!game.sampled) {
            ESP_LOGI(TAG,"SDIMU raw_mg=%d,%d,%d valid=%d",
                     (int)(a.x*1000),(int)(a.y*1000),(int)(a.z*1000),m->valid);
            game.sampled=true;
        }
    }
    if (!active && !pairing) return;
    /* Sensor queue may have been updated between the start of the link tick
       and this callback. Use the read time for freshness, never a future dt. */
    bool fresh=motion_fresh(m,now_ms());
    if (active) {
        s->tp.tilt_unavailable=!fresh;
        s->tp.roll=fresh?m->roll:0;
        s->tp.pitch=fresh?m->pitch:0;
        /* This sample follows the game tick and can coincide with release. */
        tp_update_lock(&s->tp,tp_deal(s->seed).strip);
    }
    bool locked=active && s->tp.pose_locked;
    bool moving=m->roll>18 || m->roll< -18 || m->pitch>18 || m->pitch< -18;
    if (locked!=game.last_lock || (now-game.tilt_log>=(active?400u:1200u) &&
        (active || (fresh && moving)))) {
        game.last_lock=locked;
        game.tilt_log=now;
        ESP_LOGI(TAG,"SDTILT role=%c valid=%d axis=%d mg=%d,%d,%d roll=%d pitch=%d pressed=%d lock=%d",
                 pairing?'-':'A',fresh,m->right_axis,(int)(m->gravity.x*1000),
                 (int)(m->gravity.y*1000),(int)(m->gravity.z*1000),m->roll,m->pitch,s->tp.pressed,locked);
    }
}

static void pattern_motor(const sd_state_t *s,bool agent,uint32_t now)
{
    bool reserved=agent && !(s->options&SD_NO_MOTOR) && s->phase==SD_PLAY && sd_module(sd_deck(s),s->focus)==MOD_PULSE && s->tp.play_ms;
    unsigned pattern=tp_deal(s->seed).pattern;
    unsigned beat=reserved?tp_active_beat(pattern,TP_PLAY_MS-s->tp.play_ms):0;
    esp_err_t err=app_link_pattern_motor(reserved,beat!=0);
    if (err!=ESP_OK) {
        if (beat!=game.beat) ESP_LOGW(TAG,"SDPULSE motor=%s",esp_err_to_name(err));
        return;
    }
    if (game.beat==beat) return;
    uint32_t edge=now_ms();
    if (game.beat)
        ESP_LOGI(TAG,"SDPULSE off=%u at=%" PRIu32 " width=%" PRIu32 " interrupted=%u",
                 game.beat,edge,edge-game.pulse_edge,!reserved);
    if (beat)
        ESP_LOGI(TAG,"SDPULSE on=%u at=%" PRIu32 " play=%" PRIu32 " target=%u tick=%" PRIu32,
                 beat,edge,s->tp.playback,tp_beat_ms(pattern,beat-1),now);
    game.beat=beat;
    game.pulse_edge=edge;
}

static void input(sd_radio_t *r,uint32_t now)
{
    const sd_state_t *s=&r->peer.game.state;
    point_t p;
    while (xQueueReceive(game.points,&p,0)==pdTRUE) {
        if (s->phase==SD_PAIR) {
            app_link_wireless_touch(p.down,p.x,p.y,p.sampled_ms);
            if (!p.down && p.y<381 && r->links[r->side].calibration==SNAP_CAL_FAILED)
                app_link_request_recalibration();
            else if (!p.down && p.x>=147 && p.x<=333 && p.y>=156 && p.y<=334 &&
                     motion_align_right(&game.motion,now_ms())) {
                game.align_feedback=true;
                ESP_LOGI(TAG,"SDIMU align=right axis=%d roll=%d pitch=%d",
                         game.motion.right_axis,game.motion.roll,game.motion.pitch);
            }
            continue;
        }
        if (!r->online) { game.touch.down=p.down; game.touch.cancelled=true; continue; }
        uint8_t value=0;
        bool agent=r->side==s->agent;
        int op=sd_gesture(&game.touch,s,agent,p.x,p.y,p.down,&value);
        if (op==SD_LOCAL_UNPAIR) { app_link_leave_wireless(); continue; }
        if (op>=0) {
            /* The input handler clears the local lock when the finger lifts. */
            bool locked=s->tp.pose_locked;
            bool ok=sd_radio_input(r,s->round,(uint8_t)op,value,now);
            if (!ok && op==SD_GATE) game.touch.held=0;
            if (ok && op==SD_BUTTON) {
                if (value==TP_DOWN) game.press_ms=now;
                else {
                    unsigned strip=tp_deal(s->seed).strip;
                    bool margin=locked && !tp_locked(strip,s->tp.roll,s->tp.pitch);
                    ESP_LOGI(TAG,"SDBUTTON event=%u held=%" PRIu32 " roll=%d pitch=%d valid=%d"
                             " ms=%" PRIu32 " error=%u solved=%u strip=%u lock=%u margin=%u",
                             value,now-game.press_ms,s->tp.roll,s->tp.pitch,!s->tp.tilt_unavailable,
                             s->remaining,s->tp.error,s->solved,strip,locked,margin);
                }
            }
            if (ok && op==SD_LOCK) {
                unsigned pattern=tp_deal(s->seed).pattern;
                ESP_LOGI(TAG,"SDBAND play=%" PRIu32 " band=%u error=%u solved=%u"
                         " base=%u frk=%u vowel=%u target=%u",
                         s->tp.playback,s->tp.band,s->tp.error,s->solved,pattern+1,
                         s->puzzle.frk,tp_vowel(&s->puzzle),tp_band(pattern,&s->puzzle));
            }
            if (op==SD_AXIS || op==SD_TRIGGER) {
                bool queued=ok && op==SD_TRIGGER && r->trigger_after_axis;
                ESP_LOGI(TAG,"SDINPUT op=%d value=%u accepted=%d seq=%" PRIu32 " role=%c round=%" PRIu32
                         " at=%" PRIu32 " handled=%" PRIu32 " down=%d epoch=%u queued=%d",
                         op,value,ok,r->input_seq+(uint32_t)queued,agent?'A':'E',s->round,
                         p.sampled_ms,now_ms(),p.down,game.touch.sync_epoch,queued);
            } else ESP_LOGI(TAG,"SDINPUT op=%d value=%u accepted=%d seq=%" PRIu32,op,value,ok,r->input_seq);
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
    if (sd_in_maze(s)) {
        if (s->maze.phase==MZ_HIT && !old->maze.hit) return FX_STRIKE;
        if (s->maze.phase==MZ_DONE && old->maze.phase!=MZ_DONE) return FX_SOLVE;
        if ((s->maze.relay && !old->maze.relay) ||
            (s->maze.phase==MZ_DOCKED && old->maze.phase!=MZ_DOCKED)) return FX_READY;
    }
    if (s->strikes>old->strikes) return !agent && sd_in_map(s)?FX_NONE:FX_STRIKE;
    if (s->fw.gate && s->fw.gate!=old->fw.gate) return FX_READY;
    if (agent && s->note==SD_PUSHED && old->note!=SD_PUSHED) return FX_OPEN;
    if (s->vents>old->vents || (s->solved!=old->solved && s->phase==SD_PLAY)) return FX_SOLVE;
    if (agent && s->rune_step>old->rune_step) return FX_OPEN;
    if (s->focus && s->focus!=old->focus && agent) return FX_OPEN;
    if (agent && s->remaining && s->remaining<=10000 &&
        (s->remaining+999)/1000!=(old->remaining+999)/1000) return FX_TICK;
    return FX_NONE;
}

static uint32_t draw_sample(void *context)
{
    (void)context;
    const sd_state_t *s=&game.radio.peer.game.state;
    uint32_t sample=esp_random();
    ESP_LOGI(TAG,"SDDRAW round=%" PRIu32 " level=%u phase=%s ready=%u apart=%" PRIu32,
             s->round,sd_level(s->mission),phases[s->phase],s->ready,(uint32_t)s->apart_ms);
    return sample;
}

/* Log the local resolution on each peer, including the empty pre-start slots.
   Capture checkpoint transitions here even if the display skips a frame. */
static void trace_campaign(const sd_radio_t *r,const sd_state_t *s,const sd_state_t *old)
{
    if (s->phase==SD_PAIR) return;
    char role=s->agent==r->side?'A':'E';
    const mz_state_t *m=&s->maze;
    if (m->practice) {
        if (!old->maze.practice || m->map!=old->maze.map || s->round!=old->round ||
            s->agent!=old->agent || s->phase!=old->phase || s->ready!=old->ready ||
            m->phase!=old->maze.phase || m->relay!=old->maze.relay || m->hit!=old->maze.hit)
            ESP_LOGI(TAG,"SDCOURSE role=%c round=%" PRIu32 " rev=%" PRIu32 " map=%u phase=%s ready=%u"
                     " t=%" PRIu32 " p=%u relay=%u hit=%u c=%u x=%u y=%u dt=%" PRIu32,
                     role,s->round,r->peer.revision,m->map+1u,phases[s->phase],s->ready,
                     s->elapsed,m->phase,m->relay,m->hit,m->clock,m->x,m->y,s->sl.delta_ms);
        return;
    }
    if (!sd_random_mission(s->mission)) return;
    unsigned level=sd_level(s->mission);
    if (s->phase!=old->phase || s->mission!=old->mission || s->round!=old->round ||
        s->ready!=old->ready || s->agent!=old->agent || s->seed!=old->seed || old->maze.practice ||
        (s->phase==SD_ARMED && !!s->apart_ms!=!!old->apart_ms)) {
        unsigned deck=sd_deck(s);
        ESP_LOGI(TAG,"SDDEAL role=%c round=%" PRIu32 " rev=%" PRIu32 " level=%u phase=%s"
                 " ready=%u apart=%" PRIu32 " seed=%08" PRIx32 " cards=%u,%u,%u,%u",
                 role,s->round,r->peer.revision,level,phases[s->phase],s->ready,(uint32_t)s->apart_ms,
                 s->phase>=SD_PLAY?s->seed:UINT32_C(0),sd_module(deck,1),sd_module(deck,2),
                 sd_module(deck,3),sd_module(deck,4));
    }
    if ((sd_in_maze(s) || sd_in_maze(old)) &&
        (m->phase!=old->maze.phase || m->relay!=old->maze.relay || m->hit!=old->maze.hit ||
         s->focus!=old->focus || s->phase!=old->phase || s->strikes!=old->strikes))
        ESP_LOGI(TAG,"SDRESET role=%c round=%" PRIu32 " rev=%" PRIu32 " level=%u phase=%s"
                 " t=%" PRIu32 " p=%u hit=%u relay=%u x=%u y=%u err=%u result=%u",
                 role,s->round,r->peer.revision,level,phases[s->phase],s->elapsed,
                 m->phase,m->hit,m->relay,m->x,m->y,s->strikes,s->result);
}

static uint16_t tick(const snap_link_t *link,uint32_t boot,uint32_t now)
{
    sd_radio_t *r=&game.radio;
    if (!game.started) {
        sd_radio_init(r,boot,esp_random(),now);
        r->progress.book.profile=game.initial_scores;
        r->peer.game.state.options=game.options;
        game.started=true;
    }
    r->peer.game.draw_sample=draw_sample;
    sd_radio_step(r,link,now);
    const sd_state_t *s=&r->peer.game.state;
    const sd_state_t *old=&game.last.state;
    if (old->round!=s->round || old->agent!=s->agent || s->phase==SD_PAIR)
        game.touch=(sd_touch_t){0};
    if (!r->online || (game.touch.held && !r->pending)) {
        game.touch.held=0;
        game.touch.cancelled=true;
    }
    sample_pose(r,now);
    input(r,now);
    if (link->manual_session && !r->online) {
        if (!game.missing) game.missing=now;
        else if (now-game.missing>12000) app_link_leave_wireless();
    } else game.missing=0;
    bool settings_changed=game.options!=s->options && s->phase!=SD_PAIR;
    if (settings_changed) game.options=s->options;
    if (settings_changed || !game.last.stamp) sound_level(sd_volume(game.options));
    app_link_set_haptics(!(game.options&SD_NO_MOTOR));
    pattern_motor(s,s->agent==r->side,now);
    size_t len=sd_radio_transmit(r,game.wire,now);
    uint32_t stamp=s->agent==r->side?now_ms():game.state_rx;
    if (len) {
        esp_err_t err=app_link_send_game(game.wire,len);
        if (err!=ESP_OK) ESP_LOGW(TAG,"SDTX %s",esp_err_to_name(err));
    }
    bool lost=!r->online && s->phase!=SD_PAIR;
    trace_campaign(r,s,old);
    bool changed=s->round!=old->round || s->phase!=old->phase || s->agent!=old->agent ||
        s->ready!=old->ready || s->mission!=old->mission || s->solved!=old->solved ||
        s->focus!=old->focus || s->strikes!=old->strikes || s->note!=old->note ||
        s->maze.phase!=old->maze.phase || s->maze.relay!=old->maze.relay ||
        s->maze.practice!=old->maze.practice || s->maze.map!=old->maze.map ||
        s->rune_step!=old->rune_step || s->tp.band!=old->tp.band || s->tp.error!=old->tp.error ||
        s->sl.first!=old->sl.first || s->sl.epoch!=old->sl.epoch ||
        s->fw.pos!=old->fw.pos || s->fw.gate!=old->fw.gate ||
        s->vents!=old->vents || s->docked!=old->docked || s->can_snap!=old->can_snap ||
        link->calibration!=game.last.cal || lost!=game.last.lost;
    game_fx_t fx=feedback(s,old,s->agent==r->side);
    if (fx!=FX_NONE && !s->tp.play_ms) sound_push(fx);
    static const uint16_t pulse[]={ [FX_READY]=32,[FX_START]=85,[FX_SOLVE]=60,
        [FX_STRIKE]=160,[FX_VENT]=60,[FX_WIN]=220,[FX_FAIL]=300,[FX_TICK]=0 };
    if (changed || now-game.last_log>=(s->phase==SD_PAIR?HEALTH_LOG_MS:2000)) {
        game.last_log=now;
        ESP_LOGI(TAG,"SDGAME side=%u role=%c phase=%s round=%" PRIu32 " seed=%08" PRIx32
                 " ready=%u focus=%u done=%u err=%u ms=%" PRIu32 " note=%u result=%u"
                 " dock=%d can=%d session=%08" PRIx32 " online=%d rev=%" PRIu32
                 " cal=%u tx=%" PRIu32 " rx=%" PRIu32 " fx=%u vents=%u mission=%u rune=%u band=%u cause=%u",
                 r->side,s->agent==r->side?'A':'E',phases[s->phase],s->round,s->seed,
                 s->ready,s->focus,s->solved,s->strikes,s->remaining,s->note,s->result,
                 s->docked,s->can_snap,link->docked_session,r->online,r->peer.revision,
                 (unsigned)link->calibration,r->sent,r->received,(unsigned)fx,s->vents,s->mission,s->rune_step,
                 s->tp.band,s->tp.error);
        unsigned rune_slot=sd_rune_slot(sd_deck(s));
        if (rune_slot && (s->focus==rune_slot || old->focus==rune_slot))
            ESP_LOGI(TAG,"SDRUNE side=%u role=%c round=%" PRIu32 " step=%u wrong=%u marks=%" PRIx32,
                     r->side,s->agent==r->side?'A':'E',s->round,s->rune_step,s->rune_wrong,game.touch.rune_marks);
        unsigned sync_slot=sd_slot(sd_deck(s),MOD_SYNC),map_slot=sd_slot(sd_deck(s),MOD_FIREWALL);
        if (sync_slot && (s->focus==sync_slot || old->focus==sync_slot))
            ESP_LOGI(TAG,"SDSYNC side=%u role=%c round=%" PRIu32 " epoch=%u t=%" PRIu32
                     " x=%u y=%u first=%u delta_ms=%" PRIu32 " note=%u",
                     r->side,s->agent==r->side?'A':'E',s->round,s->sl.epoch,s->elapsed,
                     s->sl.x,s->sl.y,s->sl.first,s->sl.delta_ms,s->note);
        if (map_slot && (s->focus==map_slot || old->focus==map_slot))
            ESP_LOGI(TAG,"SDFW side=%u role=%c round=%" PRIu32 " epoch=%u t=%" PRIu32
                     " pos=%u safe=%u goal=%u laser=%u gate=%u left=%u note=%u",
                     r->side,s->agent==r->side?'A':'E',s->round,s->fw.epoch,s->elapsed,
                     s->fw.pos,s->fw.safe,s->fw.goal,fw_laser_cell(s->fw.layout,s->elapsed),
                     s->fw.gate,s->fw.left_ms,s->note);
        if (s->phase==SD_RESULT && old->phase!=SD_RESULT) {
            static const char *const names[]={"","three","four","five","runes","gravity","pulse","firewall","sync","maze"};
            const char *first=names[sd_module(sd_deck(s),1)],*second=names[sd_module(sd_deck(s),2)];
            if (sd_slots(sd_deck(s))==4)
                ESP_LOGI(TAG,"SDSPLIT elapsed=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " last=%u",
                         s->elapsed,first,s->split[0],second,s->split[1],names[sd_module(sd_deck(s),3)],s->split[2],
                         names[sd_module(sd_deck(s),4)],s->split[3],s->last_wire);
            else if (sd_slots(sd_deck(s))==3)
                ESP_LOGI(TAG,"SDSPLIT elapsed=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " last=%u",
                         s->elapsed,first,s->split[0],second,s->split[1],names[sd_module(sd_deck(s),3)],s->split[2],s->last_wire);
            else
                ESP_LOGI(TAG,"SDSPLIT elapsed=%" PRIu32 " %s=%" PRIu32 " %s=%" PRIu32 " last=%u",
                         s->elapsed,first,s->split[0],second,s->split[1],s->last_wire);
        }
    }
    /* Draw the exact published revision on both devices. Never let a
       locally extrapolated ball make an unconfirmed crossing look safe. */
    bool redraw=changed || r->progress.dirty || (sd_in_maze(s)?game.last.revision!=r->peer.revision:
        now-game.last_draw>=DRAW_MS || memcmp(&game.touch,&game.last.touch,sizeof game.touch)!=0);
    if (r->progress.dirty || settings_changed)
        score_store_submit(game.saves,&r->progress.book.profile,game.options);
    if (r->progress.dirty) {
        r->progress.dirty=false;
        if (s->mission<SD_MISSIONS) ESP_LOGI(TAG,"SDRECORD mission=%u best_cs=%u stars=%u",s->mission,
                 r->progress.book.profile.time_cs[s->mission],r->progress.book.profile.stars[s->mission]);
    }
    game.last.score=sd_score(&r->progress.book,s);
    game.last.state=*s;
    game.last.touch=game.touch;
    game.last.side=r->side;
    game.last.edge=(uint8_t)link->local_edge;
    game.last.id=(uint32_t)(link->self_id&0xffffff);
    game.last.lost=lost;
    game.last.cal=(uint8_t)link->calibration;
    game.last.wireless_ms=app_link_wireless_status(now,s->phase==SD_PAIR);
    game.last.age=s->agent==r->side?0:now-r->last_state;
    if (redraw) {
        game.last.revision=r->peer.revision;
        game.last.stamp=stamp;
        game.last.remote_input=game.remote_input;
        game.last.field_seq=r->peer.game.seen[s->agent];
        game.last.expert_seq=r->peer.game.seen[1-s->agent];
        game.last_draw=now;
        xQueueOverwrite(game.frames,&game.last);
    }
    if (game.align_feedback) { game.align_feedback=false; return 45; }
    return pulse[fx];
}

static sd_view_t board_view(const frame_t *f)
{
    return (sd_view_t){.s=&f->state,.touch=&f->touch,.device=f->side,.score=f->score,
        .now=now_ms(),.snapshot_age=f->age,.lost=f->lost,.hardware=true,
        .calibration=f->cal,.edge=f->edge,.device_suffix=f->id,.wireless_ms=f->wireless_ms};
}

static void trace_maze(const frame_t *f,uint32_t displayed)
{
    const sd_state_t *s=&f->state;
    const mz_state_t *m=&s->maze;
    bool field=s->agent==f->side;
    /* stamp = before send on the field, after receive on the expert.
       Times are local milliseconds. Match by round and revision, not USB. */
    ESP_LOGI(TAG,"SDMZ role=%c round=%" PRIu32 " rev=%" PRIu32 " map=%u epoch=%u at=%" PRIu32
             " stamp=%" PRIu32 " in=%" PRIu32 " fa=%" PRIu32 " ex=%" PRIu32
             " c=%u x=%u y=%u v=%d h=%d p=%u relay=%u hit=%u drill=%u first=%u dt=%" PRIu32,
             field?'A':'E',s->round,f->revision,m->map+1u,s->sl.epoch,displayed,f->stamp,
             field?f->remote_input:0,f->field_seq,f->expert_seq,m->clock,m->x,m->y,m->vertical,
             m->horizontal,m->phase,m->relay,m->hit,m->practice,s->sl.first,s->sl.delta_ms);
}

static void render(void *unused)
{
    (void)unused;
    static frame_t frame, previous;
    uint32_t yielded=now_ms();
    bool first=true;
    for (;;) {
        if (xQueueReceive(game.frames,&frame,portMAX_DELAY)!=pdTRUE) continue;
        sd_view_t view=board_view(&frame),old=board_view(&previous);
        view.maze_cache=&screen.cache;
        int64_t begin=esp_timer_get_time();
        sd_draw_t update=sd_render_update(screen.drawing,SD_WIDTH,&view,first?NULL:&old);
        uint32_t us=(uint32_t)(esp_timer_get_time()-begin);
        xSemaphoreTake(screen.free,portMAX_DELAY);
        if (update!=SD_DRAW_NONE) {
            screen.drawing=game_display_exchange(screen.drawing);
            previous=frame;
            first=false;
        }
        screen.frame=frame;
        screen.draw_us=us;
        screen.update=update;
        xSemaphoreGive(screen.ready);
        /* The snapshot queue normally blocks at 25 Hz. Still give idle a
           turn under sustained overload, without a 10 ms tax every frame. */
        if (!sd_in_maze(&frame.state) || now_ms()-yielded>=500) {
            vTaskDelay(1);
            yielded=now_ms();
        }
    }
}

static void present(void *unused)
{
    (void)unused;
    static frame_t previous;
    uint32_t start=now_ms(),frames=0,clocks=0,skipped=0,draw_us=0,lcd_us=0;
    bool first=true;
    for (;;) {
        xSemaphoreTake(screen.ready,portMAX_DELAY);
        const frame_t *frame=&screen.frame;
        sd_draw_t update=screen.update;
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
            draw_us+=screen.draw_us;
            lcd_us+=(uint32_t)(esp_timer_get_time()-rendered);
            if (first) {
                first=false;
                err=esp_iris_mark_healthy();
                ESP_LOGI(TAG,"SDM3 first frame 480x480 healthy=%s",esp_err_to_name(err));
            }
            const sd_state_t *s=&frame->state,*prev=&previous.state;
            if (sd_module(sd_deck(s),s->focus)==MOD_MAZE &&
                (prev->round!=s->round || previous.revision!=frame->revision))
                trace_maze(frame,now_ms());
            if (sd_module(sd_deck(s),s->focus)==MOD_SYNC && (s->agent==frame->side || frame->touch.tab+1==s->focus) &&
                (prev->focus!=s->focus || prev->sl.x!=s->sl.x || prev->sl.y!=s->sl.y ||
                 prev->sl.first!=s->sl.first || prev->sl.epoch!=s->sl.epoch ||
                 prev->note!=s->note || previous.touch.tab!=frame->touch.tab))
                ESP_LOGI(TAG,"SDVIEW role=%c at=%" PRIu32 " round=%" PRIu32 " fa=%" PRIu32 " ex=%" PRIu32
                         " x=%u y=%u epoch=%u first=%u delta_ms=%" PRIu32 " note=%u",
                         s->agent==frame->side?'A':'E',now_ms(),s->round,frame->field_seq,frame->expert_seq,
                         s->sl.x,s->sl.y,s->sl.epoch,s->sl.first,s->sl.delta_ms,s->note);
            previous=*frame;
            ++frames;
            if (update==SD_DRAW_CLOCK) ++clocks;
        } else ++skipped;
        uint32_t elapsed=now_ms()-start;
        if (elapsed>=10000) {
            ESP_LOGI(TAG,"SDPERF fps_x10=%" PRIu32 " internal=%u stack=%u clock=%" PRIu32
                     " skip=%" PRIu32 " draw_us=%" PRIu32 " lcd_us=%" PRIu32,
                     frames*10000/elapsed,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned)uxTaskGetStackHighWaterMark(screen.renderer),clocks,skipped,
                     frames?draw_us/frames:0,frames?lcd_us/frames:0);
            ESP_LOGI(TAG,"SDLCD stack=%u core=%d",(unsigned)uxTaskGetStackHighWaterMark(NULL),xPortGetCoreID());
            start=now_ms(); frames=clocks=skipped=draw_us=lcd_us=0;
        }
        xSemaphoreGive(screen.free);
    }
}

esp_err_t app_play_start(void)
{
    ESP_RETURN_ON_ERROR(game_display_start(),TAG,"game screen");
    esp_err_t audio=sound_init();
    if (audio!=ESP_OK) ESP_LOGE(TAG,"SDAUDIO unavailable %s",esp_err_to_name(audio));
    game.points=xQueueCreate(24,sizeof(point_t));
    game.frames=xQueueCreate(1,sizeof(frame_t));
    game.accel=xQueueCreate(1,sizeof(motion_sample_t));
    screen.free=xSemaphoreCreateBinary();
    screen.ready=xSemaphoreCreateBinary();
    screen.drawing=heap_caps_malloc(SD_WIDTH*SD_HEIGHT*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!game.points || !game.frames || !game.accel || !screen.free || !screen.ready ||
        !screen.drawing) return ESP_ERR_NO_MEM;
    screen.cache.pixels=heap_caps_malloc(SD_WIDTH*SD_HEIGHT*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    xSemaphoreGive(screen.free);
    atomic_init(&game.read_motion,true);
    esp_err_t imu=bsp_imu_init();
    if (imu==ESP_OK) {
        imu=bsp_imu_start(NULL);
        if (imu!=ESP_OK) bsp_imu_deinit();
    }
    game.imu_ready=imu==ESP_OK;
    ESP_LOGI(TAG,"SDIMU start=%s sample_ms=%u",esp_err_to_name(imu),IMU_MS);
    game.saves=score_store_start(&game.initial_scores,&game.options);
    const app_link_game_t handler={.tick=tick,.receive=receive};
    ESP_RETURN_ON_ERROR(app_link_start_game(&handler),TAG,"game link");
    /* The S31 BSP delivers small (8-line) DMA completions. Resume the
       presenter ahead of drawing on CPU1 for the next strip. Drawing
       runs in the DMA gaps. Leave CPU0 available for USB and radio. */
    if (xTaskCreate(sample,"game_touch",4096,NULL,5,NULL)!=pdPASS ||
        xTaskCreatePinnedToCore(present,"game_lcd",6144,NULL,4,NULL,1)!=pdPASS ||
        xTaskCreatePinnedToCore(render,"game_render",8192,NULL,3,&screen.renderer,1)!=pdPASS)
        return ESP_ERR_NO_MEM;
    return ESP_OK;
}
