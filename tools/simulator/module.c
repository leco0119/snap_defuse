// SPDX-License-Identifier: Apache-2.0
#include "pair.h"
#include "raylib_lite_game_module.h"
#include "raylib_lite_raylib.h"
#include <stdio.h>
#include <time.h>

static void reset_pair(pair_t *p)
{
    pair_init(p,sd_next_seed(p->peer[p->authority].game.state.seed));
}

static int init_pair(void *ctx, const char *assets)
{
    (void)assets;
    pair_init(ctx,sd_next_seed((uint32_t)time(NULL)) ^ (uint32_t)clock());
    InitWindow(2*SD_WIDTH,SD_HEIGHT,"咔嗒拆弹");
    SetTargetFPS(SD_HZ);
    return 0;
}

static void input_pair(void *ctx,const raylib_lite_game_input_v1_t *e)
{
    pair_t *p=ctx;
    if (!e) return;
    if (e->type==RAYLIB_LITE_GAME_INPUT_POINTER)
        pair_pointer(p,e->track_id,e->x,e->y,e->pressed);
    else if (e->type==RAYLIB_LITE_GAME_INPUT_IMU)
        pair_imu(p,e->value_x,e->value_y,e->value_z);
    else if (e->type==RAYLIB_LITE_GAME_INPUT_ACTION && e->pressed) {
        if (e->code==4) reset_pair(p);
        else if (e->code==3) { pair_control(p,41); p->paused=!p->paused; }
        else pair_control(p,e->code);
    } else if (e->type==RAYLIB_LITE_GAME_INPUT_CONTROL) {
        if (e->code==RAYLIB_LITE_GAME_CONTROL_RESET) reset_pair(p);
        else { pair_control(p,41); p->paused=e->code==RAYLIB_LITE_GAME_CONTROL_PAUSE; }
    }
}

static void update_pair(void *ctx) { pair_tick(ctx); }

static int render_pair(void *ctx)
{
    const pair_t *p=ctx;
    BeginDrawing();
    int w=0,h=0;
    size_t stride=0;
    uint16_t *fb=raylib_lite_raylib_get_framebuffer(&w,&h,&stride);
    if (!fb || w!=SD_WIDTH*2 || h!=SD_HEIGHT) { EndDrawing(); return -1; }
    for (int i=0;i<2;i++) {
        sd_view_t view={.s=&p->peer[i].game.state,.touch=&p->touch[i],.now=p->now,
            .snapshot_age=(unsigned)i==p->authority?0:p->now-p->sent,
            .device=(unsigned)i,.lost=p->offline_ms>=SD_STALE_MS};
        sd_render_view(fb+SD_WIDTH*i,stride,&view);
    }
    EndDrawing();
    return 0;
}

static uint32_t digest(const void *value)
{
    const pair_t *p=value;
    uint32_t hash=p->tick;
    for (int i=0;i<2;i++) {
        sd_peer_t copy=p->peer[i];
        sd_packet_t wire;
        sd_publish(&copy,&wire);
        for (unsigned j=0;j<sizeof wire.bytes;j++) hash=hash*31u+wire.bytes[j];
        hash=hash*31u+p->touch[i].tab;
        hash=hash*31u+p->touch[i].bookmark[0];
        hash=hash*31u+p->touch[i].bookmark[1];
        hash=hash*31u+p->touch[i].pin;
        hash=hash*31u+p->touch[i].held;
        if (p->touch[i].rune_marks) hash=hash*31u+p->touch[i].rune_marks;
        if (copy.game.state.mission==SD_TACTILE && (unsigned)i==p->authority) {
            const tp_state_t *t=&copy.game.state.tp;
            hash=hash*31u+(unsigned)t->roll;
            hash=hash*31u+(unsigned)t->pitch;
            hash=hash*31u+t->pressed+2u*t->pose_locked;
            hash=hash*31u+t->hold_ms;
            hash=hash*31u+t->play_ms;
            hash=hash*31u+t->playback;
            hash=hash*31u+(unsigned)p->pitch_target;
            hash=hash*31u+(unsigned)p->roll_target;
        }
    }
    return hash;
}

static int serialize(const void *value,char *out,size_t len)
{
    const pair_t *p=value;
    const sd_state_t *s=&p->peer[p->authority].game.state;
    static const char *const names[]={"pair","lobby","armed","play","vent","result"};
    const sd_touch_t *expert=&p->touch[1-s->agent];
    sd_vent_t q=sd_vent_deal(s->seed,s->vents);
    bool show=s->phase==SD_VENT && s->can_snap;
    const tp_state_t *t=&s->tp;
    unsigned pattern=tp_deal(s->seed).pattern;
    int n=snprintf(out,len,
        "{\"phase\":\"%s\",\"tick\":%u,\"round\":%u,\"agent\":%u,\"ready\":%u,"
        "\"online\":%d,\"calibrated\":%d,\"docked\":%d,\"can_snap\":%d,"
        "\"mission\":%u,\"ms\":%u,\"errors\":%u,\"focus\":%u,\"solved\":%u,"
        "\"vents\":%u,\"cores\":[%d,%d],\"result\":%u,\"note\":%u,\"poses\":[%u,%u],"
        "\"seed\":%u,\"tab\":%u,\"marks\":[%u,%u],\"wire\":%u,"
        "\"cut\":[%u,%u],\"retry_dock\":%u,"
        "\"rune_step\":%u,\"rune_wrong\":%u,\"rune_marks\":%u,\"rune_column\":%u,"
        "\"pos\":%u,\"goal\":%u,\"laser\":%u,\"gate\":%u,\"left_ms\":%u,"
        "\"cool\":[%u,%u],\"pin\":%u,\"held\":%u,\"elapsed\":%u,"
        "\"aim\":[%u,%u],\"first\":%u,\"delta_ms\":%u,\"sync_epoch\":%u,"
        "\"tilt\":[%d,%d],\"hold_ms\":%u,\"press\":%u,\"pose_locked\":%u,\"band\":%u,\"tp_error\":%u,"
        "\"playback\":%u,\"play_ms\":%u,\"beats\":[%u,%u,%u],\"gap\":%u,"
        "\"replica\":[%u,%u],\"session\":%u,\"state_hash\":\"%08x\"}",
        names[s->phase],p->tick,s->round,s->agent,s->ready,!p->offline,p->now>=SD_CAL_MS,
        p->links[0].docked,s->can_snap,s->mission,s->remaining,s->strikes,s->focus,s->solved,
        s->vents,show?q.field:-1,show?q.expert:-1,s->result,s->note,p->links[0].local_edge,p->links[1].local_edge,
        s->seed,expert->tab,expert->bookmark[0],expert->bookmark[1],s->last_wire,
        s->cut[0],s->cut[1],(unsigned)s->retry_dock,
        s->rune_step,s->rune_wrong,expert->rune_marks,rune_match(expert->rune_marks),
        s->fw.pos,s->fw.goal,fw_laser_cell(s->elapsed),s->fw.gate,s->fw.left_ms,
        s->fw.cool_ms[0],s->fw.cool_ms[1],expert->pin,expert->held,s->elapsed,
        s->sl.x,s->sl.y,s->sl.first,s->sl.delta_ms,s->sl.epoch,
        t->roll,t->pitch,t->hold_ms,t->pressed,t->pose_locked,t->band,t->error,t->playback,t->play_ms,
        t->play_ms?tp_beat_ms(pattern,0):0,t->play_ms?tp_beat_ms(pattern,1):0,
        t->play_ms?tp_beat_ms(pattern,2):0,TP_GAP_MS,
        p->peer[0].revision,p->peer[1].revision,p->session,digest(value));
    return n<0 || (size_t)n>=len?-1:n;
}

const raylib_lite_game_module_v1_t *raylib_lite_game_module_v1(void)
{
    static const raylib_lite_game_module_v1_t module={
        .descriptor={RAYLIB_LITE_GAME_MODULE_ABI_V1,"snap_defuse","咔嗒拆弹",SD_WIDTH*2,SD_HEIGHT,SD_HZ,2},
        .state_size=sizeof(pair_t),.initialize=init_pair,.input=input_pair,.update=update_pair,
        .render=render_pair,.state_hash=digest,.state_json=serialize,
    };
    return &module;
}
