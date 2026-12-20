// SPDX-License-Identifier: Apache-2.0
#include "pair.h"
#include <math.h>

static void start_pair(pair_t *p,uint32_t seed,uint8_t left,uint8_t right)
{
    *p=(pair_t){.track={-1,-1},.unit={left,right}};
    for (int i=0; i<2; i++) {
        sd_init_seeded(&p->peer[i].game,seed);
        p->peer[i].game.tactile_enabled=true;
        p->peer[i].game.maze_enabled=true;
        snap_link_init(&p->links[i],p->unit[i]+1u);
        sw_init(&p->wireless[i],p->links[i].self_id,0);
    }
}

void pair_init(pair_t *p,uint32_t seed)
{
    start_pair(p,seed,0,1);
}

void pair_restart(pair_t *p,uint32_t seed)
{
    sd_profile_t saved[SIM_UNITS];
    for (unsigned i=0;i<SIM_UNITS;i++) saved[i]=p->player[i].book.profile;
    uint8_t saved_options[SIM_UNITS];
    for (unsigned i=0;i<SIM_UNITS;i++) saved_options[i]=p->settings[i];
    bool dirty=p->dirty;
    start_pair(p,seed,p->unit[0],p->unit[1]);
    for (unsigned i=0;i<SIM_UNITS;i++) p->player[i].book.profile=saved[i];
    for (unsigned i=0;i<SIM_UNITS;i++) p->settings[i]=saved_options[i];
    for (unsigned i=0;i<2;i++) p->peer[i].game.state.options=p->settings[p->unit[i]];
    p->dirty=dirty;
}

/* Encode both offers before delivering either. This exercises the same
   handshake, record validation and reply path used by the radio adapter. */
static void exchange(pair_t *p)
{
    if (p->preview || p->sandbox) return;
    for (unsigned i=0;i<2;i++) {
        const sd_state_t *s=&p->peer[i].game.state;
        unsigned id=p->unit[i];
        if (s->phase!=SD_PAIR && p->settings[id]!=s->options) {
            p->settings[id]=s->options;
            p->dirty=true;
        }
    }
    sd_progress_t *local[2]={&p->player[p->unit[0]],&p->player[p->unit[1]]};
    uint8_t frame[2][SD_PROGRESS_BYTES];
    size_t len[2];
    for (unsigned i=0;i<2;i++) {
        sd_progress_observe(local[i],&p->peer[i].game.state,p->links,i,!p->offline,
                            101u+p->unit[i],101u+p->unit[1-i]);
        len[i]=sd_progress_send(local[i],frame[i],p->now);
    }
    for (unsigned i=0;i<2;i++)
        if (len[i])
            sd_progress_receive(local[1-i],p->links[i].self_id,101u+p->unit[i],
                                ++p->profile_seq[i],frame[i],len[i]);
    for (unsigned i=0;i<2;i++) {
        if (local[i]->book.profile.stars[SD_TANDEM] && i==p->authority)
            p->peer[i].game.state.unlocked=true;
        if (local[i]->dirty) p->dirty=true;
        local[i]->dirty=false;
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
        exchange(p);
        p->sent = p->now;
    }
}

static void intent(pair_t *p, int side, uint8_t op, uint8_t value)
{
    if (p->offline || p->paused) return;
    sd_state_t *s = &p->peer[side].game.state;
    sd_input_t input = {s->round, ++p->seq[side], (uint8_t)side, op, value};
    sd_command_t wire;
    sd_pack_command(input,(op==SD_AXIS || op==SD_TRIGGER)?s->sl.epoch:s->fw.epoch,&wire);
    if (sd_handle_command(&p->peer[p->authority],(uint8_t)side,&wire)) {
        if (op==SD_OPEN && sd_in_maze(owner(p))) p->roll_target=p->pitch_target=0;
        if (op==SD_GATE && value) {
            p->hold=wire;
            p->last_hold=p->now;
        }
        if (op==SD_HOME || op==SD_RETRY || op==SD_NEXT || op==SD_SWAP) {
            p->preview=false;
            p->roll_target=p->pitch_target=0;
            for (int i=0;i<2;i++) p->touch[i]=(sd_touch_t){0};
        }
        sync_pair(p);
    }
}

static uint32_t draw_sample(void *context)
{
    /* Replaying the same trace reproduces the exact release time. */
    return ((const pair_t *)context)->now+1;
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
    sd_game_t *game=&p->peer[p->authority].game;
    game->draw_sample=p->fixed_draw?NULL:draw_sample;
    game->draw_context=p;
    sd_step(game,sd_observe(p->links,!p->offline),dt);
    if(phase==SD_ARMED && s->phase==SD_PLAY) p->fixed_draw=false;
    if (touch->held && touch->held!=s->fw.gate) {
        touch->held=0;
        touch->cancelled=true;
    }
    unsigned interval=sd_in_sync(s)?SL_REFRESH_MS:s->fw.gate?FW_REFRESH_MS:SD_STATE_MS;
    if (sd_in_maze(s) || phase!=s->phase || note!=s->note || can_snap!=s->can_snap ||
        gate!=s->fw.gate || !dt || p->now-p->sent>=interval ||
        (cool_a && !s->fw.cool_ms[0]) || (cool_b && !s->fw.cool_ms[1]))
        sync_pair(p);
    exchange(p);
}

/* Gravity in screen coordinates: right, forward, face up. Ignore free fall. */
void pair_imu(pair_t *p, float x, float y, float z)
{
    const sd_state_t *s=owner(p);
    if (p->offline || p->paused || s->phase!=SD_PLAY ||
        (!sd_in_maze(s) && sd_module(sd_deck(s),s->focus)!=MOD_GRAVITY) || !isfinite(x) || !isfinite(y) || !isfinite(z) ||
        z<0 || x*x+y*y+z*z<0.01f) return;
    const double degrees=57.295779513;
    p->roll_target=(int)lround(atan2(x,z)*degrees);
    p->pitch_target=(int)lround(atan2(y,hypot(x,z))*degrees);
}

/* An IMU event represents the two simulated inclinations. Each player
   contributes one independent, sequenced command tied to this maze attempt. */
static void maze_axis(pair_t *p,unsigned side,int tilt)
{
    const sd_state_t *s=&p->peer[side].game.state;
    if (tilt>MZ_LIMIT) tilt=MZ_LIMIT;
    if (tilt<-MZ_LIMIT) tilt=-MZ_LIMIT;
    sd_input_t in={s->round,++p->seq[side],(uint8_t)side,SD_AXIS,(uint8_t)(tilt+MZ_LIMIT)};
    sd_command_t wire;
    sd_pack_command(in,s->sl.epoch,&wire);
    sd_handle_command(&p->peer[p->authority],(uint8_t)side,&wire);
}

static int8_t tilt_towards(int current,int target)
{
    const int step=5; /* 150 degrees/s at 30 Hz. */
    return (int8_t)(current<target-step?current+step:current>target+step?current-step:target);
}

static void wireless_tick(pair_t *p)
{
    for(int i=0;i<2;i++) {
        uint64_t target;
        uint8_t data[SW_BYTES];
        if(sw_send(&p->wireless[i],p->now,101u+p->unit[i],&target,data) && !p->offline)
            sw_receive(&p->wireless[1-i],p->now,p->links[i].self_id,target,-42,data,sizeof data);
    }
    if(p->wireless[0].link.manual_session && p->wireless[1].link.manual_session)
        for(int i=0;i<2;i++) p->links[i]=p->wireless[i].link;
}

void pair_tick(pair_t *p)
{
    if (p->paused) return;
    ++p->tick;
    unsigned dt = (p->tick*1000ull / SD_HZ) - p->now;
    p->now+=dt;
    p->offline_ms = p->offline ? p->offline_ms+dt : 0;
    for (int i=0;i<2;i++) {
        if (p->now>=SD_CAL_MS) p->links[i].calibration=p->blocked?SNAP_CAL_FAILED:SNAP_CAL_READY;
        if (!p->offline && p->tick%7==0) snap_link_on_rx(&p->links[i],p->links[1-i].self_id,-46,p->now);
    }
    sd_state_t *s=owner(p);
    if (s->phase==SD_PAIR) wireless_tick(p);
    if (sd_in_maze(s) && s->maze.phase<MZ_DOCKED && !p->offline) {
        maze_axis(p,s->agent,p->pitch_target);
        maze_axis(p,1-s->agent,p->roll_target);
    } else if (s->phase==SD_PLAY && sd_module(sd_deck(s),s->focus)==MOD_GRAVITY) {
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
    if(s->phase==SD_PAIR) {
        if(!pressed && p->blocked && x-side*SD_WIDTH>=147 && x-side*SD_WIDTH<=333 && y>=156 && y<=334) {
            pair_restart(p,sd_next_seed(s->seed));
            return;
        }
        sw_touch(&p->wireless[side],pressed,x-side*SD_WIDTH,y,p->now);
        return;
    }
    uint8_t value=0;
    int op=sd_gesture(&p->touch[side],s,s->agent==side,x-side*SD_WIDTH,y,pressed,&value);
    if (op==SD_LOCAL_UNPAIR) {
        bool blocked=p->blocked;
        pair_restart(p,sd_next_seed(s->seed));
        p->blocked=blocked;
        return;
    }
    if (op>=0) intent(p,side,(uint8_t)op,value);
}

static void physical(pair_t *p, int code)
{
    if (p->paused || p->offline || p->blocked || owner(p)->manual || p->now<SD_CAL_MS) return;
    bool detach=code==SD_DETACH;
    if (p->links[0].docked!=detach) return;
    if (!detach) ++p->session;
    snap_edge_t edge[2]={SNAP_EDGE_RIGHT,SNAP_EDGE_LEFT};
    switch(code) {
    case SD_ATTACH_LEFT: edge[0]=SNAP_EDGE_LEFT; edge[1]=SNAP_EDGE_RIGHT; break;
    case SD_ATTACH_TOP: edge[0]=SNAP_EDGE_TOP; edge[1]=SNAP_EDGE_BOTTOM; break;
    case SD_ATTACH_BOTTOM: edge[0]=SNAP_EDGE_BOTTOM; edge[1]=SNAP_EDGE_TOP; break;
    case SD_SAME: edge[1]=SNAP_EDGE_RIGHT; break;
    case SD_SAME_LEFT: edge[0]=edge[1]=SNAP_EDGE_LEFT; break;
    case SD_SAME_TOP: edge[0]=edge[1]=SNAP_EDGE_TOP; break;
    case SD_SAME_BOTTOM: edge[0]=edge[1]=SNAP_EDGE_BOTTOM; break;
    }
    for (int i=0;i<2;i++) {
        snap_link_t *l=&p->links[i];
        if (detach) snap_link_on_detached(l,p->links[1-i].self_id,p->session,p->now);
        else snap_link_on_attached(l,p->links[1-i].self_id,p->session,edge[i],edge[1-i],
                                   edge[0]==edge[1]?180:0,p->now);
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
    pair_restart(p,seed);
    /* Result and discharge previews have already solved puzzles for us. */
    p->preview=stage>=3 && stage<=5;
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

static void choose_mission(pair_t *p,unsigned agent,unsigned mission)
{
    unsigned steps=mission==SD_MISSIONS?SD_LEVELS+1:mission==SD_RUSH?SD_LEVELS:sd_level(mission)-1;
    for(unsigned i=0;i<steps;i++) intent(p,agent,SD_MISSION,0);
}

/* Simulator-only fresh deal. Preserve the players and selected mission. */
static void redeal(pair_t *p)
{
    const sd_state_t *s=owner(p);
    unsigned agent=s->agent, mission=s->mission, focus=s->focus;
    unsigned tab=p->touch[1-agent].tab;
    if (s->phase!=SD_PLAY || s->mission==SD_FREE || s->manual) return;
    uint32_t seed=sd_random_mission(mission)?s->seed:sd_next_seed(s->seed);
    /* A manual reshuffle on the map preview should show another board. */
    if(sd_in_map(s) && mission==SD_FIREWALL) {
        for(unsigned i=0;i<16 && fw_deal(seed).layout==s->fw.layout;i++)
            seed=sd_next_seed(seed);
    }
    demo(p,1,seed);
    if (agent) intent(p,0,SD_SWAP,0);
    choose_mission(p,agent,mission);
    intent(p,0,SD_READY,1);
    intent(p,1,SD_READY,1);
    separate(p);
    if (focus && sd_module(sd_deck(owner(p)),focus)!=MOD_MAZE) intent(p,agent,SD_OPEN,(uint8_t)focus);
    p->touch[1-agent].tab=tab;
}

void pair_control(pair_t *p, int code)
{
    if (code>=SIM_MAZE_MAP && code<SIM_MAZE_MAP+MZ_MAPS) {
        unsigned agent=owner(p)->maze.practice?owner(p)->agent:0;
        demo(p,1,40);
        choose_mission(p,0,SD_MISSIONS);
        if (code>SIM_MAZE_MAP) intent(p,0,SD_DRILL_MAP,(uint8_t)(code-SIM_MAZE_MAP));
        if (agent) intent(p,0,SD_SWAP,0);
        intent(p,0,SD_READY,1);
        intent(p,1,SD_READY,1);
        separate(p);
        return;
    }
    if (code>=SIM_CAMPAIGN_LOBBY && code<=SIM_CAMPAIGN_LOBBY+SD_FINAL-SD_HYBRID) {
        demo(p,1,owner(p)->seed);
        choose_mission(p,0,SD_HYBRID+code-SIM_CAMPAIGN_LOBBY);
        return;
    }
    if (code==SIM_WIRELESS) {
        pair_restart(p,40);
        p->blocked=true;
        advance(p,96);
    }
    else if (code==SIM_OPTIONS || code==SIM_FREE) {
        pair_restart(p,40);
        p->sandbox=true;
        advance(p,36);
        physical(p,SD_ATTACH_RIGHT);
        owner(p)->unlocked=true;
        sync_pair(p);
        intent(p,0,SD_MENU,code==SIM_OPTIONS?SD_SETUP:SD_POOL_EDIT);
    }
    else if (code==SIM_REPLACE_LEFT || code==SIM_REPLACE_RIGHT) {
        if (p->paused || p->offline || owner(p)->phase!=SD_PAIR ||
            p->links[0].docked || p->links[1].docked) return;
        unsigned session=p->session;
        uint32_t seed=sd_next_seed(owner(p)->seed);
        p->unit[code-SIM_REPLACE_LEFT]=(uint8_t)(3-p->unit[0]-p->unit[1]);
        pair_restart(p,seed);
        p->session=session;
        advance(p,36);
    }
    else if (code>=30 && code<=37) demo(p,code-30,sd_next_seed(owner(p)->seed));
    else if (code==38) pair_restart(p,SD_EXAMPLE_SEED); /* Stable replay from calibration. */
    else if (code==39) demo(p,2,SD_EXAMPLE_SEED);
    else if (code==40) redeal(p);
    else if (code==42 || code==SIM_FW_SAMPLE || (code>=44 && code<=61)) {
        /* 46 and 47 open the two halves of the same seeded training round. */
        bool practice=code==60 || code==61;
        bool fixed=code==SIM_FW_SAMPLE || practice || code==46 || (code>=47 && (code&1));
        uint32_t seed=code==55?1942:fixed?40:sd_next_seed(owner(p)->seed);
        demo(p,1,seed);
        p->fixed_draw=fixed;
        unsigned mission=code==SIM_FW_SAMPLE?SD_FIREWALL:practice?SD_MISSIONS:code>=48?SD_TANDEM+(unsigned)(code-48)/2:
                         code>=45?SD_TACTILE:code==44?SD_RUNES:SD_FIREWALL;
        choose_mission(p,0,mission);
        if (code==61) intent(p,0,SD_SWAP,0);
        intent(p,0,SD_READY,1);
        intent(p,1,SD_READY,1);
        separate(p);
        if (practice) return;
        if (sd_slots(sd_deck(owner(p)))>=3) return; /* Full missions start at the overview. */
        unsigned tab=mission==SD_TACTILE && code!=47?0:1;
        intent(p,0,SD_OPEN,(uint8_t)(tab+1));
        p->touch[1].tab=tab;
    }
    else if (code==43) { demo(p,1,40); p->fixed_draw=true; } /* One reproducible walkthrough. */
    else if (code==41 || code==SD_OFFLINE) {
        tp_cancel(&owner(p)->tp);
        if (sd_in_maze(owner(p))) {
            p->roll_target=p->pitch_target=0;
            mz_recenter(&owner(p)->maze);
        }
        if (code==41 && (sd_in_sync(owner(p)) || sd_in_maze(owner(p)))) {
            sl_cancel(&owner(p)->sl);
            sync_pair(p);
        }
        for(int i=0;i<2;i++) {
            if(p->touch[i].held && code==41) intent(p,i,SD_GATE,FW_SHUT);
            sw_touch(&p->wireless[i],false,0,0,p->now);
            p->touch[i].held=0;
            p->touch[i].down=false;
            p->track[i]=-1;
        }
        if (code==41) return;
        p->offline=!p->offline;
        p->offline_ms=0;
        update_pair(p,0);
    } else if (code>=SD_ATTACH_RIGHT && code<=SD_SAME_BOTTOM) physical(p,code);
}
