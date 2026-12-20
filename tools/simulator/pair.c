// SPDX-License-Identifier: Apache-2.0
#include "pair.h"
#include <math.h>

void pair_init(pair_t *p, uint32_t seed)
{
    *p = (pair_t){.track={-1,-1}};
    for (int i=0; i<2; i++) {
        sd_init_seeded(&p->peer[i].game,seed);
        p->peer[i].game.tactile_enabled=true;
        snap_link_init(&p->links[i], i+1);
    }
}

static sd_state_t *owner(pair_t *p)
{
    return &p->peer[p->authority].game.state;
}

/* The wire format, source selection and revision checks also run on desktop. */
static void sync_pair(pair_t *p)
{
    if (p->offline) return;
    sd_packet_t packet;
    unsigned from = p->authority;
    sd_publish(&p->peer[from], &packet);
    if (sd_receive(&p->peer[1-from], from, &packet)) {
        p->authority = owner(p)->agent;
        p->sent = p->now;
    }
}

static void intent(pair_t *p, int side, uint8_t op, uint8_t value)
{
    if (p->offline || p->paused) return;
    sd_state_t *s = &p->peer[side].game.state;
    sd_input_t input = {s->round, ++p->seq[side], (uint8_t)side, op, value};
    sd_command_t wire;
    sd_pack_command(input,s->mission==SD_TANDEM?s->sl.epoch:s->fw.epoch,&wire);
    if (sd_handle_command(&p->peer[p->authority],(uint8_t)side,&wire)) {
        if (op==SD_GATE && value) {
            p->hold=wire;
            p->last_hold=p->now;
        }
        if (op==SD_HOME || op==SD_RETRY || op==SD_SWAP) {
            p->roll_target=p->pitch_target=0;
            for (int i=0;i<2;i++) p->touch[i]=(sd_touch_t){0};
        }
        sync_pair(p);
    }
}

static void update_pair(pair_t *p, uint32_t dt)
{
    sd_state_t *s = owner(p);
    unsigned phase=s->phase, note=s->note, gate=s->fw.gate;
    bool can_snap=s->can_snap;
    bool cool_a=s->fw.cool_ms[0]!=0, cool_b=s->fw.cool_ms[1]!=0;
    unsigned expert=1-p->authority;
    sd_touch_t *touch=&p->touch[expert];
    if (!p->offline && touch->held && p->now-p->last_hold>=FW_REFRESH_MS) {
        sd_handle_command(&p->peer[p->authority],(uint8_t)expert,&p->hold);
        p->last_hold=p->now;
    }
    sd_step(&p->peer[p->authority].game,sd_observe(p->links,!p->offline),dt);
    if (touch->held && touch->held!=s->fw.gate) {
        touch->held=0;
        touch->cancelled=true;
    }
    unsigned interval=sd_in_sync(s)?SL_REFRESH_MS:s->fw.gate?FW_REFRESH_MS:SD_STATE_MS;
    if (phase!=s->phase || note!=s->note || can_snap!=s->can_snap ||
        gate!=s->fw.gate || !dt || p->now-p->sent>=interval ||
        (cool_a && !s->fw.cool_ms[0]) || (cool_b && !s->fw.cool_ms[1]))
        sync_pair(p);
}

/* Gravity in screen coordinates: right, forward, face up. Ignore free fall. */
void pair_imu(pair_t *p, float x, float y, float z)
{
    const sd_state_t *s=owner(p);
    if (p->offline || p->paused || s->mission!=SD_TACTILE || s->phase!=SD_PLAY ||
        s->focus!=1 || !isfinite(x) || !isfinite(y) || !isfinite(z) ||
        z<0 || x*x+y*y+z*z<0.01f) return;
    const double degrees=57.295779513;
    p->roll_target=(int)lround(atan2(x,z)*degrees);
    p->pitch_target=(int)lround(atan2(y,hypot(x,z))*degrees);
}

static int8_t tilt_towards(int current,int target)
{
    const int step=5; /* 150 degrees/s at 30 Hz. */
    return (int8_t)(current<target-step?current+step:current>target+step?current-step:target);
}

void pair_tick(pair_t *p)
{
    if (p->paused) return;
    ++p->tick;
    unsigned dt = (p->tick*1000ull / SD_HZ) - p->now;
    p->now+=dt;
    p->offline_ms = p->offline ? p->offline_ms+dt : 0;
    for (int i=0;i<2;i++) {
        if (p->now>=SD_CAL_MS) p->links[i].calibration=SNAP_CAL_READY;
        if (!p->offline && p->tick%7==0) snap_link_on_rx(&p->links[i],2-i,-46,p->now);
    }
    sd_state_t *s=owner(p);
    if (s->phase==SD_PLAY && s->mission==SD_TACTILE && s->focus==1) {
        s->tp.roll=tilt_towards(s->tp.roll,p->roll_target);
        s->tp.pitch=tilt_towards(s->tp.pitch,p->pitch_target);
    }
    update_pair(p,dt);
}

void pair_pointer(pair_t *p, int track, int x, int y, bool pressed)
{
    if (track<0 || track>1 || p->paused || p->offline) return;
    if (p->track[track]==-1 && pressed && x>=0 && x<2*SD_WIDTH) {
        /* At most one finger per board until release, including rejected touches. */
        p->track[track]=p->track[1-track]==x/SD_WIDTH ? -2 : x/SD_WIDTH;
    }
    int side = p->track[track];
    if (!pressed) p->track[track]=-1;
    if (side<0) return;
    const sd_state_t *s=&p->peer[side].game.state;
    uint8_t value=0;
    int op=sd_gesture(&p->touch[side],s,s->agent==side,x-side*SD_WIDTH,y,pressed,&value);
    if (op>=0) intent(p,side,(uint8_t)op,value);
}

static void physical(pair_t *p, int code)
{
    if (p->paused || p->offline || p->now<SD_CAL_MS) return;
    bool detach=code==SD_DETACH;
    if (p->links[0].docked!=detach) return;
    if (!detach) ++p->session;
    snap_edge_t edge[2]={SNAP_EDGE_RIGHT,SNAP_EDGE_LEFT};
    switch(code) {
    case SD_ATTACH_LEFT: edge[0]=SNAP_EDGE_LEFT; edge[1]=SNAP_EDGE_RIGHT; break;
    case SD_ATTACH_TOP: edge[0]=SNAP_EDGE_TOP; edge[1]=SNAP_EDGE_BOTTOM; break;
    case SD_ATTACH_BOTTOM: edge[0]=SNAP_EDGE_BOTTOM; edge[1]=SNAP_EDGE_TOP; break;
    case SD_SAME: edge[1]=SNAP_EDGE_RIGHT; break;
    }
    for (int i=0;i<2;i++) {
        snap_link_t *l=&p->links[i];
        if (detach) snap_link_on_detached(l,2-i,p->session,p->now);
        else snap_link_on_attached(l,2-i,p->session,edge[i],edge[1-i],
                                   code==SD_SAME?180:0,p->now);
        snap_link_set_sensor(l,SNAP_CAL_READY,detach?0:1u<<(edge[i]-1),false);
    }
    update_pair(p,0);
}

/* Stage shortcuts drive the same rules and contact path as normal play. */
static void advance(pair_t *p, unsigned count)
{
    for (unsigned i=0;i<count;i++) pair_tick(p);
}

static void separate(pair_t *p)
{
    physical(p,SD_DETACH);
    /* Stop on the first playable frame so shortcuts grant the full timer. */
    advance(p,(SD_HZ*SD_SEPARATE_MS+999)/1000);
}

static uint8_t answer(pair_t *p, unsigned module)
{
    return sd_choice(&owner(p)->puzzle,module).number;
}

static void demo(pair_t *p, int stage, uint32_t seed)
{
    pair_init(p,seed);
    advance(p,36);
    if (!stage) return;
    physical(p,SD_ATTACH_RIGHT);
    if (stage==1) return;
    intent(p,0,SD_READY,1);
    intent(p,1,SD_READY,1);
    if (stage==6) return;
    separate(p);
    if (stage==7) return;
    intent(p,0,SD_OPEN,1);
    if (stage==2) return;
    if (stage==5) {
        for (int i=0;i<3;i++) {
            if (i==2) {
                intent(p,0,SD_BACK,0);
                intent(p,0,SD_OPEN,2);
            }
            int m=i==2?2:1;
            intent(p,0,SD_SWIPE,(answer(p,m)+(i==1))%(m+2)+1);
            advance(p,60);
        }
        return;
    }
    advance(p,SD_HZ*13);
    intent(p,0,SD_SWIPE,answer(p,1));
    advance(p,SD_HZ*22);
    intent(p,0,SD_OPEN,2);
    intent(p,0,SD_SWIPE,answer(p,2));
    if (stage==3) { advance(p,SD_HZ); return; }
    advance(p,SD_HZ*5);
    /* The result preview still exercises both contacts and release detection. */
    for(unsigned i=0;i<SD_VENTS;i++) {
        sd_vent_t q=sd_vent_deal(seed,i);
        switch(sd_vent_edge(q,true,q.expert,0)) {
        case SNAP_EDGE_LEFT: physical(p,SD_ATTACH_LEFT); break;
        case SNAP_EDGE_RIGHT: physical(p,SD_ATTACH_RIGHT); break;
        case SNAP_EDGE_TOP: physical(p,SD_ATTACH_TOP); break;
        case SNAP_EDGE_BOTTOM: physical(p,SD_ATTACH_BOTTOM); break;
        default: return;
        }
        if(i+1<SD_VENTS) separate(p);
    }
}

/* Simulator-only fresh deal. Preserve the players, difficulty and open panel. */
static void redeal(pair_t *p)
{
    const sd_state_t *s=owner(p);
    unsigned agent=s->agent, mission=s->mission, focus=s->focus;
    unsigned tab=p->touch[1-agent].tab;
    if (s->phase!=SD_PLAY) return;
    demo(p,1,sd_next_seed(s->seed));
    if (agent) intent(p,0,SD_SWAP,0);
    for(unsigned i=0;i<mission;i++) intent(p,agent,SD_MISSION,0);
    intent(p,0,SD_READY,1);
    intent(p,1,SD_READY,1);
    separate(p);
    if (focus) intent(p,agent,SD_OPEN,(uint8_t)focus);
    p->touch[1-agent].tab=tab;
}

void pair_control(pair_t *p, int code)
{
    if (code>=30 && code<=37) demo(p,code-30,sd_next_seed(owner(p)->seed));
    else if (code==38) pair_init(p,SD_EXAMPLE_SEED); /* Stable replay from calibration. */
    else if (code==39) demo(p,2,SD_EXAMPLE_SEED);
    else if (code==40) redeal(p);
    else if (code==42 || (code>=44 && code<=49)) {
        /* 46 and 47 open the two halves of the same seeded training round. */
        demo(p,1,code==46 || code==47 || code==49?40:sd_next_seed(owner(p)->seed));
        unsigned mission=code>=48?SD_TANDEM:code>=45?SD_TACTILE:code==44?SD_RUNES:SD_FIREWALL;
        for (unsigned i=0;i<mission;i++) intent(p,0,SD_MISSION,0);
        intent(p,0,SD_READY,1);
        intent(p,1,SD_READY,1);
        separate(p);
        unsigned tab=mission==SD_TACTILE && code!=47?0:1;
        intent(p,0,SD_OPEN,(uint8_t)(tab+1));
        p->touch[1].tab=tab;
    }
    else if (code==43) demo(p,1,40); /* Reproducible lobby for module walkthroughs. */
    else if (code==41 || code==SD_OFFLINE) {
        tp_cancel(&owner(p)->tp);
        if (code==41 && sd_in_sync(owner(p))) {
            sl_cancel(&owner(p)->sl);
            sync_pair(p);
        }
        for(int i=0;i<2;i++) {
            if(p->touch[i].held && code==41) intent(p,i,SD_GATE,FW_SHUT);
            p->touch[i].held=0;
            p->touch[i].down=false;
            p->track[i]=-1;
        }
        if (code==41) return;
        p->offline=!p->offline;
        p->offline_ms=0;
        update_pair(p,0);
    } else if (code>=SD_ATTACH_RIGHT && code<=SD_ATTACH_BOTTOM) physical(p,code);
}
