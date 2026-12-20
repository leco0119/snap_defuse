// SPDX-License-Identifier: Apache-2.0
#include "pair.h"
#include "score_file.h"
#include "raylib_lite_game_module.h"
#include "raylib_lite_raylib.h"
#include <stdio.h>
#include <time.h>

static void reset_pair(pair_t *p)
{
    uint32_t seed=sd_next_seed(p->peer[p->authority].game.state.seed);
    if (score_file_demo()) {
        pair_init(p,seed);
        score_file_restore(p);
    } else pair_restart(p,seed);
}

static int init_pair(void *ctx, const char *assets)
{
    (void)assets;
    pair_init(ctx,sd_next_seed((uint32_t)time(NULL)) ^ (uint32_t)clock());
    score_file_restore(ctx);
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

static void update_pair(void *ctx)
{
    pair_t *p=ctx;
    pair_tick(p);
    if (p->dirty) {
        score_file_save(p);
        p->dirty=false;
    }
}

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
            .score=sd_score(&p->player[p->unit[i]].book,&p->peer[i].game.state),
            .device=(unsigned)i,.lost=p->offline_ms>=SD_STALE_MS,
            .wireless_ms=sw_progress(&p->wireless[i],p->now),
            .calibration=p->links[i].calibration,.edge=(uint8_t)p->links[i].local_edge};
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
        for (unsigned slot=0;slot<sd_slots(sd_deck(&copy.game.state));slot++)
            hash=hash*31u+p->touch[i].bookmark[slot];
        hash=hash*31u+p->touch[i].pin;
        hash=hash*31u+p->touch[i].held;
        if (p->touch[i].rune_marks) hash=hash*31u+p->touch[i].rune_marks;
        if ((sd_slot(sd_deck(&copy.game.state),MOD_GRAVITY) || sd_slot(sd_deck(&copy.game.state),MOD_PULSE)) &&
            (unsigned)i==p->authority) {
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
    const fw_map_t *map=fw_map(s->fw.layout);
    const tp_state_t *t=&s->tp;
    const mz_state_t *m=&s->maze;
    const sd_progress_t *l=&p->player[p->unit[0]],*r=&p->player[p->unit[1]];
    sd_score_t a=sd_score(&p->player[p->unit[p->authority]].book,s);
    sd_score_t b=sd_score(&p->player[p->unit[1-p->authority]].book,s);
    unsigned pattern=tp_deal(s->seed).pattern;
    char extra[20]="",code[5]="";
    if(s->menu>=SD_POOL_EDIT || s->mission==SD_FREE)
        sd_format_code(code,s->menu>=SD_POOL_EDIT?s->draft:s->seed,s->menu==SD_CODE_ENTRY?s->letters:4);
    unsigned level=s->maze.practice?0u:sd_level(s->mission);
    unsigned slots=sd_slots(sd_deck(s));
    bool hidden=level && s->phase<SD_PLAY;
    unsigned visible=hidden?SD_MISSIONS:sd_deck(s);
    unsigned course=0;
    if(m->practice || sd_in_maze(s)) course=m->map+1u;
    else if(sd_slot(visible,MOD_MAZE)) course=sd_maze_map(s->mission,s->seed)+1u;
    unsigned tiers[4]={0};
    if(level) for(unsigned i=0;i<slots;i++) tiers[i]=1u+sd_tier(s->mission,i+1);
    if (slots==4) snprintf(extra,sizeof extra,",%u",(unsigned)s->split[3]);
    int n=snprintf(out,len,
        "{\"phase\":\"%s\",\"tick\":%u,\"round\":%u,\"agent\":%u,\"ready\":%u,"
        "\"online\":%d,\"calibrated\":%d,\"docked\":%d,\"can_snap\":%d,"
        "\"mission\":%u,\"level\":%u,\"cards\":[%u,%u,%u,%u],"
        "\"tiers\":[%u,%u,%u,%u],"
        "\"ms\":%u,\"errors\":%u,\"focus\":%u,\"solved\":%u,"
        "\"map_slot\":%u,\"sync_slot\":%u,\"gravity_slot\":%u,\"pulse_slot\":%u,"
        "\"rune_slot\":%u,\"rotation\":%u,\"slots\":%u,\"split\":[%u,%u,%u%s],\"fw_epoch\":%u,"
        "\"vents\":%u,\"cores\":[%d,%d],\"result\":%u,\"note\":%u,\"poses\":[%u,%u],"
        "\"seed\":%u,\"tab\":%u,\"marks\":[%u,%u],\"wire\":%u,"
        "\"cut\":[%u,%u],\"retry_dock\":%u,"
        "\"rune_step\":%u,\"rune_wrong\":%u,\"rune_marks\":%u,\"rune_column\":%u,"
        "\"pos\":%u,\"goal\":%u,\"laser\":%u,\"gate\":%u,\"left_ms\":%u,"
        "\"layout\":%u,\"beacons\":[%u,%u],\"chart\":%u,\"matched\":%u,\"patrol_next\":%u,"
        "\"cool\":[%u,%u],\"pin\":%u,\"held\":%u,\"elapsed\":%u,"
        "\"aim\":[%u,%u],\"first\":%u,\"delta_ms\":%u,\"sync_epoch\":%u,"
        "\"tilt\":[%d,%d],\"hold_ms\":%u,\"press\":%u,\"pose_locked\":%u,\"band\":%u,\"tp_error\":%u,"
        "\"playback\":%u,\"play_ms\":%u,\"beats\":[%u,%u,%u],\"gap\":%u,"
        "\"maze_slot\":%u,\"maze\":%u,\"practice\":%u,\"maze_map\":%u,\"ball\":[%u,%u],\"clock\":%u,"
        "\"relay\":%u,\"hit\":%u,\"neutral_ms\":%u,\"axes\":[%d,%d],"
        "\"units\":[%u,%u],\"cleared\":[%u,%u],\"merged\":%u,\"profile_tx\":[%u,%u],"
        "\"can_next\":%u,\"stars\":%u,\"best_cs\":[%u,%u],\"best_stars\":[%u,%u],\"record\":%u,\"previous_cs\":%u,"
        "\"menu\":%u,\"options\":%u,\"volume\":%u,\"unlocked\":%u,\"manual\":%u,\"latch\":%u,"
        "\"pool\":%u,\"challenge\":\"%s\",\"advanced\":%u,\"sandbox\":%u,\"blocked\":%u,"
        "\"replica\":[%u,%u],\"session\":%u,\"state_hash\":\"%08x\"}",
        names[s->phase],p->tick,s->round,s->agent,s->ready,!p->offline,!p->blocked && p->now>=SD_CAL_MS,
        p->links[0].docked,s->can_snap,s->mission,level,
        sd_module(visible,1),sd_module(visible,2),sd_module(visible,3),sd_module(visible,4),
        tiers[0],tiers[1],tiers[2],tiers[3],
        s->remaining,s->strikes,s->focus,s->solved,
        sd_slot(visible,MOD_FIREWALL),sd_slot(visible,MOD_SYNC),
        sd_slot(visible,MOD_GRAVITY),sd_slot(visible,MOD_PULSE),
        sd_rune_slot(visible),p->links[0].docked?p->links[0].rotation:0,
        slots,s->split[0],s->split[1],s->split[2],extra,s->fw.epoch,
        s->vents,show?q.field:-1,show?q.expert:-1,s->result,s->note,p->links[0].local_edge,p->links[1].local_edge,
        hidden && sd_random_mission(s->mission)?0:s->seed,expert->tab,expert->bookmark[0],expert->bookmark[1],s->last_wire,
        s->cut[0],s->cut[1],(unsigned)s->retry_dock,
        s->rune_step,s->rune_wrong,expert->rune_marks,rune_match(expert->rune_marks),
        s->fw.pos,s->fw.goal,fw_laser_cell(s->fw.layout,s->elapsed),s->fw.gate,s->fw.left_ms,
        s->fw.layout,map->beacon[0],map->beacon[1],s->fw.chart,fw_matched(&s->fw),fw_laser_next(s->fw.layout,s->elapsed),
        s->fw.cool_ms[0],s->fw.cool_ms[1],expert->pin,expert->held,s->elapsed,
        s->sl.x,s->sl.y,s->sl.first,s->sl.delta_ms,s->sl.epoch,
        t->roll,t->pitch,t->hold_ms,t->pressed,t->pose_locked,t->band,t->error,t->playback,t->play_ms,
        t->play_ms?tp_beat_ms(pattern,0):0,t->play_ms?tp_beat_ms(pattern,1):0,
        t->play_ms?tp_beat_ms(pattern,2):0,TP_GAP_MS,
        sd_slot(visible,MOD_MAZE),m->phase,m->practice,
        course,
        m->x,m->y,m->clock,
        m->relay,m->hit,m->hold,m->horizontal,m->vertical,
        p->unit[0],p->unit[1],sd_cleared(&l->book.profile),sd_cleared(&r->book.profile),
        (unsigned)(l->exchange.matched && r->exchange.matched),p->profile_seq[0],p->profile_seq[1],
        (unsigned)(sd_next_mission(s)<SD_MISSIONS),sd_stars(s),a.best_cs,b.best_cs,a.best_stars,b.best_stars,a.new_time,a.previous_cs,
        s->menu,s->options,sd_volume(s->options),s->unlocked,s->manual,s->latch,
        s->draft&SD_POOL_MASK,code,sd_advanced(s),p->sandbox,p->blocked,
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
