// SPDX-License-Identifier: Apache-2.0
#include "sd_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"radio failed at %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static sd_radio_t r[2];
static snap_link_t link[2];
static uint32_t now, seq[2], boot[2]={301,402};
static unsigned drop[2], lost;
static sd_state_t *state(unsigned i) { return &r[i].peer.game.state; }

static void run(unsigned ms)
{
    uint8_t b[SD_AIR_BYTES];
    for (unsigned t=0; t<ms; t+=10) {
        now+=10;
        for (unsigned i=0;i<2;i++) sd_radio_step(r+i,link+i,now);
        for (unsigned i=0;i<2;i++) {
            size_t n=sd_radio_transmit(r+i,b,now);
            if (!n) continue;
            CHECK(n<=100);
            ++seq[i];
            if (drop[i]) { --drop[i]; ++lost; continue; }
            sd_radio_receive(r+1-i,link[i].self_id,boot[i],seq[i],b,n,now);
            CHECK(!sd_radio_receive(r+1-i,link[i].self_id,boot[i],seq[i],b,n,now));
        }
    }
}

static void dock(uint32_t session, snap_edge_t left)
{
    snap_edge_t right=left==SNAP_EDGE_LEFT?SNAP_EDGE_RIGHT:left==SNAP_EDGE_RIGHT?SNAP_EDGE_LEFT:
                      left==SNAP_EDGE_TOP?SNAP_EDGE_BOTTOM:SNAP_EDGE_TOP;
    for (unsigned i=0; i<2; ++i) {
        snap_link_on_attached(link+i,link[1-i].self_id,session,i?right:left,i?left:right,0,now);
        link[i].detected_edges=(uint8_t)(1u<<(link[i].local_edge-1));
    }
}

static void pull(void)
{
    for (unsigned i=0; i<2; ++i) {
        snap_link_on_detached(link+i,link[1-i].self_id,link[i].docked_session,now);
        link[i].detected_edges=0;
    }
}

static void input(unsigned i, uint8_t op, uint8_t val)
{
    CHECK(sd_radio_input(r+i,state(i)->round,op,val,now));
}

static void check(unsigned phase,unsigned agent)
{
    for (unsigned i=0;i<2;i++) {
        CHECK(state(i)->phase==phase && state(i)->agent==agent);
        CHECK(!r[i].handing && !r[i].pending && r[i].online);
    }
    CHECK(state(0)->seed==state(1)->seed && state(0)->strikes==state(1)->strikes);
    CHECK(state(0)->vents==state(1)->vents && state(0)->can_snap==state(1)->can_snap);
    CHECK(!memcmp(state(0)->puzzle.wires,state(1)->puzzle.wires,sizeof state(0)->puzzle.wires));
}

static void tandem(void)
{
    /* Enter L5 from a completed L3 round, keeping device 1 as field. */
    run(136000);
    dock(109,SNAP_EDGE_RIGHT);
    run(500);
    input(0,SD_HOME,0);
    run(400);
    check(SD_LOBBY,1);
    input(1,SD_MISSION,0); /* L4 */
    input(1,SD_MISSION,0);
    run(300);
    CHECK(state(0)->mission==SD_TANDEM);
    input(1,SD_READY,1);
    input(0,SD_READY,1);
    run(500);
    check(SD_ARMED,1);
    pull();
    run(1000);
    input(1,SD_OPEN,2);
    run(300);
    check(SD_PLAY,1);
    sl_state_t *f=&state(1)->sl,*e=&state(0)->sl;
    CHECK(sd_in_sync(state(0)) && f->epoch==e->epoch);
    sl_deal_t q=sl_deal(state(1)->seed);
    bool vertical=q.start_x==50;
    bool reverse=(vertical?q.start_y:q.start_x)>50;
    input(1,SD_TRIGGER,0);
    drop[0]=drop[1]=30;
    run(1100);
    CHECK(!f->first && !r[1].online);
    drop[0]=drop[1]=0;
    run(1000);
    check(SD_PLAY,1);
    CHECK(!e->first && e->epoch==f->epoch);

    /* Lose five inputs and echo packets. Only the latest absolute setpoint counts. */
    for (unsigned i=0;i<SL_HAZARDS;i++) {
        sl_box_t b=q.hazard[i];
        unsigned open=vertical?(b.left?15:85):(b.top?15:85);
        unsigned lane=i==0?37:i==1?63:92;
        drop[0]=drop[1]=5;
        input(!vertical,SD_AXIS,(uint8_t)open);
        run(650);
        CHECK(e->x==f->x && e->y==f->y && (vertical?f->x:f->y)==(int)open);
        input(vertical,SD_AXIS,(uint8_t)(reverse?100-lane:lane));
        run(350);
        CHECK(!state(1)->strikes && e->x==f->x && e->y==f->y);
    }
    input(1,SD_AXIS,(uint8_t)((q.goal.top+q.goal.bottom)/2));
    run(200);
    drop[0]=2;
    input(0,SD_AXIS,q.goal.left);
    input(0,SD_AXIS,(uint8_t)((q.goal.left+q.goal.right)/2));
    /* Trigger immediately after letting go, before the last X is acknowledged. */
    input(0,SD_TRIGGER,0);
    run(400);
    CHECK(e->x==f->x && e->y==f->y && sl_contains(q.goal,f->x,f->y));
    CHECK(e->x==(q.goal.left+q.goal.right)/2);
    CHECK(e->first==SL_EXPERT && f->first==SL_EXPERT);
    run(800);
    input(1,SD_TRIGGER,0);
    run(250);
    CHECK(state(0)->note==SD_LATE && !state(0)->strikes && e->delta_ms==f->delta_ms);
    drop[0]=3;
    input(1,SD_TRIGGER,0);
    input(0,SD_TRIGGER,0);
    run(450);
    check(SD_PLAY,1);
    CHECK(state(0)->solved==2 && state(1)->solved==2 && !state(1)->strikes);
    CHECK(!f->first && !e->first && f->delta_ms==e->delta_ms && f->delta_ms<=SL_WINDOW_MS);
}

/* Real KG envelopes with dropped deliveries and duplicate packets. Exercise
   two unrelated epochs in the same mission after a role handoff. */
static void combo_radio(void)
{
    for (unsigned i=0;i<2;i++) {
        snap_link_init(link+i,11+i);
        link[i].calibration=SNAP_CAL_READY;
        sd_radio_init(r+i,boot[i],758,now);
    }
    run(50);
    dock(130,SNAP_EDGE_RIGHT);
    run(550);
    check(SD_LOBBY,0);
    for(unsigned i=SD_MISSIONS+1;i>sd_level(SD_CRITICAL)-1;--i) input(0,SD_MISSION,1);
    run(350);
    CHECK(state(1)->mission==SD_CRITICAL);
    drop[0]=2;
    input(0,SD_SWAP,0);
    run(800);
    check(SD_LOBBY,1);
    input(1,SD_READY,1);
    input(0,SD_READY,1);
    run(400);
    pull();
    run(1050);
    check(SD_PLAY,1);
    sd_state_t *f=state(1),*e=state(0);
    input(1,SD_OPEN,2);
    drop[1]=2;
    input(1,SD_SWIPE,5);
    run(1300);
    CHECK(f->strikes==1 && e->cut[1]==16);
    input(1,SD_BACK,0);
    input(1,SD_OPEN,3);
    run(250);
    input(0,SD_CHART,(uint8_t)(e->fw.layout+1));
    run(250);
    CHECK(fw_matched(&f->fw) && fw_matched(&e->fw));
    input(1,SD_MOVE,FW_RIGHT);
    run(300);
    input(0,SD_GATE,FW_A);
    run(140);
    CHECK(f->fw.gate==FW_A && e->fw.gate==FW_A);
    input(1,SD_MOVE,FW_RIGHT);
    drop[0]=drop[1]=40;
    run(1100);
    CHECK(!f->fw.gate && f->fw.pos==16 && !r[0].online && !r[1].online);
    drop[0]=drop[1]=0;
    run(1000);
    check(SD_PLAY,1);
    CHECK(e->fw.pos==16 && !e->fw.gate && f->fw.epoch==e->fw.epoch);
    input(1,SD_BACK,0);
    input(1,SD_OPEN,4);
    run(320);
    CHECK(sd_in_sync(e) && e->sl.epoch!=e->fw.epoch);
    drop[0]=drop[1]=4;
    input(0,SD_AXIS,15);
    run(600);
    CHECK(e->sl.x==15 && f->sl.x==15 && e->fw.pos==16 && e->cut[1]==16);
    input(0,SD_TRIGGER,0);
    run(200);
    CHECK(e->sl.first==SL_EXPERT && f->sl.first==SL_EXPERT);
    input(1,SD_BACK,0);
    run(280);
    CHECK(!e->sl.first && !f->sl.first);
    input(1,SD_OPEN,2);
    input(1,SD_SWIPE,1);
    run(1400);
    CHECK(f->solved==2 && e->solved==2 && f->strikes==1 && e->cut[1]==17);
    CHECK(f->split[1] && f->split[2] && f->split[3] && !memcmp(f->split,e->split,sizeof f->split));
}

/* Simulate the board's 10 ms task with independent, replaceable IMU
   samples. Every delivered envelope is also replayed once by run(). */
static void lean(unsigned field,int x,int y,unsigned ms)
{
    while(ms) {
        unsigned step=ms>SD_MAZE_FRAME_MS?SD_MAZE_FRAME_MS:ms;
        if(state(field)->maze.phase<MZ_DOCKED)
            input(field,SD_AXIS,(uint8_t)(MZ_LIMIT+y));
        if(state(1-field)->maze.phase<MZ_DOCKED)
            input(1-field,SD_AXIS,(uint8_t)(MZ_LIMIT+x));
        run(step);
        ms-=step;
    }
}

static void maze_radio(unsigned field)
{
    unsigned expert=1-field;
    for (unsigned i=0;i<2;i++) {
        snap_link_init(link+i,11+i);
        link[i].calibration=SNAP_CAL_READY;
        sd_radio_init(r+i,boot[i],40,now);
    }
    run(50);
    dock(222,SNAP_EDGE_RIGHT);
    run(500);
    check(SD_LOBBY,0);
    input(0,SD_MISSION,1);
    run(200);
    CHECK(state(1)->mission==SD_FINAL && state(1)->maze.practice);
    if(field) {
        input(0,SD_SWAP,0);
        run(400);
    }
    check(SD_LOBBY,field);
    input(field,SD_MISSION,1);
    run(200);
    CHECK(state(expert)->mission==SD_RUSH);
    input(field,SD_MISSION,1);
    run(200);
    CHECK(state(expert)->mission==SD_FINAL && !state(expert)->maze.practice);
    input(field,SD_MISSION,0);
    input(field,SD_MISSION,0);
    run(200);
    input(field,SD_READY,1); input(expert,SD_READY,1);
    run(450);
    check(SD_ARMED,field);
    pull();
    run(900);
    check(SD_PLAY,field);
    mz_state_t *m=&state(field)->maze,*e=&state(expert)->maze;
    CHECK(m->practice && e->practice && sd_in_maze(state(expert)) && !m->clock);
    CHECK(!sd_radio_input(r+field,1,SD_AXIS,41,now));
    CHECK(!sd_radio_input(r+expert,1,SD_TRIGGER,0,now));
    /* One sensor levels far too early, then goes silent. */
    input(field,SD_AXIS,MZ_LIMIT);
    run(310);
    input(expert,SD_AXIS,MZ_LIMIT);
    run(80);
    CHECK(!m->hold && !m->clock);
    lean(field,0,0,400);
    CHECK(m->phase==MZ_MOVING && e->phase==MZ_MOVING);
    unsigned epoch=state(field)->sl.epoch;
    drop[expert]=1;
    lean(field,16,0,40);
    CHECK(m->x==MZ_START_X*MZ_UNIT);
    lean(field,16,0,80);
    CHECK(m->x>MZ_START_X*MZ_UNIT && m->horizontal==16 && e->horizontal==16);
    for(int i=0;i<6;i++) { input(field,SD_AXIS,MZ_LIMIT); run(40); }
    CHECK(m->phase==MZ_CENTER && state(field)->sl.epoch!=epoch);
    unsigned clock=m->clock;
    run(500);
    CHECK(m->clock==clock && e->clock==clock);
    lean(field,0,0,400);
    lean(field,20,0,1220);
    CHECK(m->phase==MZ_HIT && m->hit==MZ_INFRARED && e->hit==m->hit);
    CHECK(e->clock==m->clock && e->x==m->x && e->y==m->y);
    lean(field,0,0,1400);
    CHECK(!m->hit && !e->hit && m->x==MZ_START_X*MZ_UNIT);
    /* A full 16 degree run with radio delivery on both roles. */
    lean(field,0,16,850);
    for(unsigned i=0;i<810 && (m->clock>1160 || m->clock<1140);i++) lean(field,0,0,10);
    CHECK(m->clock>=1140 && m->clock<=1160);
    lean(field,16,0,1820);
    lean(field,0,0,500);
    CHECK(m->relay && e->relay && !m->hit);
    lean(field,16,16,1370);
    lean(field,16,0,930);
    lean(field,0,0,520);
    CHECK(m->phase==MZ_DOCKED && e->phase==MZ_DOCKED);
    CHECK(!sd_radio_input(r+expert,1,SD_AXIS,20,now));
    input(expert,SD_TRIGGER,0);
    drop[expert]=2;
    run(200);
    CHECK(state(field)->sl.first==SL_EXPERT && !r[expert].pending);
    input(field,SD_TRIGGER,0);
    run(150);
    CHECK(m->phase==MZ_DONE && e->phase==MZ_DONE && !state(field)->solved);
    dock(223,SNAP_EDGE_RIGHT);
    run(350);
    check(SD_LOBBY,field);
    CHECK(state(expert)->round==2 && e->practice && !state(expert)->ready && !e->x);
    CHECK(!sd_radio_input(r+expert,1,SD_TRIGGER,0,now));
    input(field,SD_MISSION,0);
    run(250);
    CHECK(state(expert)->mission==SD_TRAINING && !e->practice);
}

static void wireless_radio(void)
{
    for (unsigned i=0;i<2;i++) {
        snap_link_init(link+i,201+i);
        link[i].partner_id=202-i;
        link[i].calibration=SNAP_CAL_FAILED;
        link[i].manual_session=99+i;
        sd_radio_init(r+i,boot[i],40,now);
        drop[i]=0;
    }
    run(500);
    CHECK(!r[0].online && !r[1].online && state(0)->phase==SD_PAIR);
    link[1].manual_session=99;
    r[1].progress.book.profile.time_cs[SD_TANDEM]=4250;
    r[1].progress.book.profile.stars[SD_TANDEM]=3;
    run(1000);
    check(SD_LOBBY,0);
    CHECK(r[0].progress.exchange.matched && r[1].progress.exchange.matched);
    CHECK(state(0)->unlocked && state(1)->unlocked && state(0)->manual && state(1)->manual);
    input(1,SD_MENU,SD_SETUP);
    drop[1]=2;
    run(500);
    CHECK(state(0)->menu==SD_SETUP && state(1)->menu==SD_SETUP);
    /* Queue the expert's toggle against a stale screen, then change
       two other controls locally before the first packet arrives. */
    input(1,SD_PREFERENCE,sd_preference(SD_NO_MOTOR,SD_NO_MOTOR));
    input(0,SD_PREFERENCE,sd_preference(SD_VOLUME_BITS,SD_VOLUME_BITS));
    input(0,SD_PREFERENCE,sd_preference(SD_SHOW_TIME,SD_SHOW_TIME));
    drop[0]=2;
    run(500);
    CHECK(state(0)->options==15 && state(1)->options==15);
    input(0,SD_MENU,SD_MAIN);
    run(250);
    input(0,SD_SWAP,0);
    run(400);
    check(SD_LOBBY,1);
    input(1,SD_READY,1);
    input(0,SD_READY,1);
    run(1100);
    check(SD_PLAY,1);
    CHECK(state(1)->options==15 && state(1)->manual);
    for (unsigned panel=1;panel<=2;panel++) {
        input(1,SD_OPEN,(uint8_t)panel);
        input(1,SD_SWIPE,sd_choice(&state(1)->puzzle,panel).number);
        run(1200);
    }
    check(SD_VENT,1);
    for(unsigned j=0;j<2;j++) {
        sd_vent_t q=sd_vent_deal(state(1)->seed,j);
        uint8_t expert=(uint8_t)(12*j+sd_vent_edge(q,false,q.field,0));
        uint8_t field=(uint8_t)(12*j+sd_vent_edge(q,true,q.expert,0));
        input(0,SD_LATCH,expert);
        drop[0]=1;
        run(300);
        CHECK(state(0)->latch && state(0)->latch==state(1)->latch);
        input(1,SD_LATCH,field);
        run(1200);
        CHECK(!state(0)->latch && state(0)->vents==j+1);
    }
    check(SD_RESULT,1);
    CHECK(!state(1)->strikes && state(0)->result==SD_CLEAR);
    CHECK(!link[0].docked && !link[1].dock_count && r[1].progress.exchange.matched);
}

int main(void)
{
    now=50000;
    for(unsigned i=0;i<2;i++){
        snap_link_init(link+i,11+i);
        link[i].calibration=SNAP_CAL_READY;
        sd_radio_init(r+i,boot[i],714+i,now);
    }
    run(50);
    dock(100,SNAP_EDGE_LEFT);
    drop[0]=3;
    run(800);
    check(SD_LOBBY,1);
    input(0,SD_SWAP,0);
    drop[0]=2;
    drop[1]=3;
    run(680);
    check(SD_LOBBY,0);
    input(0,SD_SWAP,0);
    drop[0]=3;
    run(520);
    check(SD_LOBBY,1);
    input(0,SD_READY,1);
    input(1,SD_READY,1);
    drop[1]=2;
    run(480);
    check(SD_ARMED,1);
    pull();
    link[0].detected_edges=SNAP_EDGE_MASK_LEFT;
    run(900);
    check(SD_ARMED,1);
    link[0].detected_edges=0;
    run(100);
    drop[0]=20;
    run(660);
    CHECK(state(1)->phase==SD_ARMED);
    drop[0]=0;
    run(970);
    check(SD_PLAY,1);
    CHECK(state(1)->remaining>=119000 && state(1)->remaining<120000);
    uint32_t before=state(1)->remaining;
    drop[0]=30; drop[1]=30; run(1200);
    CHECK(!r[0].online && !r[1].online && state(1)->remaining==before-1200);
    CHECK(!sd_radio_input(&r[1],1,SD_OPEN,1,now));
    drop[0]=drop[1]=0;
    run(510);
    check(SD_PLAY,1);
    for (uint8_t m=1;m<=2;m++) {
        input(1,SD_OPEN,m);
        run(110);
        uint8_t correct=sd_choice(&state(1)->puzzle,m).number;
        if(m==1) {
            input(1,SD_SWIPE,correct==1?2:1);
            run(1900);
            CHECK(state(0)->strikes==1 && state(1)->strikes==1);
        }
        input(1,SD_SWIPE,correct);
        drop[1]=1;
        run(SD_FLASH_MS+320);
        CHECK(state(0)->cut[m-1]==state(1)->cut[m-1] && state(0)->cut[m-1]);
    }
    check(SD_VENT,1);
    sd_vent_t q=sd_vent_deal(state(1)->seed,0);
    dock(101,sd_vent_edge(q,false,q.field,1));
    drop[1]=2;
    run(1450);
    check(SD_VENT,1);
    CHECK(state(0)->vents==1 && !state(0)->can_snap);
    pull();
    run(900);
    check(SD_VENT,1);
    CHECK(state(0)->can_snap);
    q=sd_vent_deal(state(1)->seed,1);
    dock(102,sd_vent_edge(q,false,q.field,0)); /* The first wire miss still counts. */
    drop[1]=2;
    run(1900);
    check(SD_VENT,1);
    CHECK(state(0)->retry_dock && state(0)->vents==1 && state(0)->strikes==2);
    pull();
    run(930);
    dock(103,sd_vent_edge(q,false,q.field,2));
    run(1450);
    check(SD_RESULT,1);
    CHECK(state(0)->result==SD_CLEAR && state(0)->elapsed==state(1)->elapsed);
    input(0,SD_RETRY,0);
    run(460);
    check(SD_ARMED,1);
    CHECK(state(0)->round==2 && state(0)->strikes==0);
    pull(); run(900);
    check(SD_PLAY,1);
    /* A different radio boot cannot resume an old round in mid-air. */
    ++boot[0];
    sd_radio_init(&r[0],boot[0],932,now);
    run(1400);
    CHECK(!r[1].online);
    dock(104,SNAP_EDGE_RIGHT);
    run(1050);
    check(SD_LOBBY,0);
    CHECK(state(1)->seed==932);
    input(0,SD_MISSION,0);
    run(220);
    input(0,SD_MISSION,0);
    run(220);
    input(0,SD_MISSION,0);
    run(220);
    input(0,SD_READY,1);
    input(1,SD_READY,1);
    run(200);
    pull(); run(800);
    input(0,SD_OPEN,2);
    run(220);
    CHECK(sd_in_map(state(1)));
    CHECK(!sd_radio_input(&r[1],state(1)->round,SD_GATE,FW_A,now));
    input(1,SD_CHART,(uint8_t)(state(1)->fw.layout+1));
    drop[1]=1;
    run(320);
    CHECK(fw_matched(&state(0)->fw) && fw_matched(&state(1)->fw) && !r[1].pending);
    input(1,SD_GATE,FW_A);
    drop[1]=2;
    run(1200);
    CHECK(state(0)->fw.gate==FW_A && state(1)->fw.gate==FW_A && r[1].pending);
    drop[1]=2;
    input(1,SD_GATE,FW_SHUT);
    run(300);
    CHECK(!state(0)->fw.gate && !state(1)->fw.gate && !r[1].pending);
    input(1,SD_GATE,FW_B);
    run(200);
    CHECK(state(0)->fw.gate==FW_B);
    drop[1]=20;
    run(350);
    CHECK(!state(0)->fw.gate && r[0].online);
    drop[1]=0;
    run(2400);
    CHECK(!state(0)->fw.gate && !r[1].pending);
    input(1,SD_GATE,FW_A);
    run(5300);
    CHECK(!state(0)->fw.gate && !state(0)->fw.cool_ms[0] && !r[1].pending);
    input(1,SD_GATE,FW_A);
    run(200);
    CHECK(state(0)->fw.gate==FW_A);
    drop[0]=drop[1]=60;
    run(1300);
    CHECK(!r[0].online && !r[1].online && !state(0)->fw.gate);
    drop[0]=drop[1]=0;
    run(2300);
    check(SD_PLAY,0);
    CHECK(!state(0)->fw.gate && !state(1)->fw.gate);

    /* End the map round, then run a real lobby transition to the last mission. */
    run(151000);
    check(SD_RESULT,0);
    dock(105,SNAP_EDGE_RIGHT);
    run(400);
    input(1,SD_HOME,0);
    run(500);
    check(SD_LOBBY,0);
    input(0,SD_MISSION,1);
    input(0,SD_MISSION,1);
    run(300);
    CHECK(state(1)->mission==SD_RUNES);
    input(0,SD_READY,1);
    input(1,SD_READY,1);
    run(400);
    pull();
    run(1100);
    input(0,SD_OPEN,2);
    run(300);
    rune_deal_t runes=rune_deal(state(0)->seed);
    drop[0]=2;
    input(0,SD_RUNE,runes.order[0]);
    run(500);
    check(SD_PLAY,0);
    CHECK(state(0)->rune_step==1 && state(1)->rune_step==1);
    input(0,SD_RUNE,runes.order[2]);
    run(300);
    CHECK(state(1)->rune_wrong==runes.order[2]+1 && state(1)->strikes==1);
    drop[0]=drop[1]=50;
    run(1400);
    CHECK(!r[0].online && !r[1].online);
    CHECK(!sd_radio_input(r,state(0)->round,SD_RUNE,runes.order[1],now));
    drop[0]=drop[1]=0;
    run(1700);
    check(SD_PLAY,0);
    CHECK(state(1)->rune_step==1 && !state(1)->rune_wrong);
    for (unsigned k=1;k<RUNE_KEYS;k++) input(0,SD_RUNE,runes.order[k]);
    run(1200);
    check(SD_PLAY,0);
    CHECK(state(1)->solved==2 && state(1)->rune_step==4 && !state(1)->cut[1]);
    input(0,SD_OPEN,1);
    input(0,SD_SWIPE,sd_choice(&state(0)->puzzle,2).number);
    run(1100);
    check(SD_VENT,0);
    CHECK(state(1)->solved==3 && state(1)->rune_step==4 && state(1)->strikes==1);
    /* Reselect the new mission over real radio packets, then transfer authority. */
    run(125000);
    dock(108,SNAP_EDGE_RIGHT);
    run(500);
    input(1,SD_HOME,0);
    run(500);
    check(SD_LOBBY,0);
    input(0,SD_MISSION,0);
    run(400);
    CHECK(state(1)->mission==SD_TACTILE);
    input(0,SD_SWAP,0);
    drop[0]=3;
    run(800);
    check(SD_LOBBY,1);
    CHECK(!strcmp(state(0)->puzzle.serial,state(1)->puzzle.serial));
    input(0,SD_READY,1);
    run(300);
    input(1,SD_READY,1);
    run(300);
    pull();
    run(950);
    check(SD_PLAY,1);
    input(1,SD_OPEN,2);
    run(300);
    CHECK(!sd_radio_input(r,state(0)->round,SD_LISTEN,0,now));
    input(1,SD_LISTEN,0);
    run(300);
    CHECK(state(1)->tp.play_ms && !state(0)->tp.play_ms && !state(0)->tp.playback);
    drop[0]=drop[1]=50;
    run(1100);
    CHECK(!r[1].online && !state(1)->tp.play_ms);
    drop[0]=drop[1]=0;
    run(1100);
    check(SD_PLAY,1);
    input(1,SD_LISTEN,0);
    run(1850);
    sd_state_t *field=state(1);
    tp_deal_t tactile=tp_deal(field->seed);
    uint8_t band=(uint8_t)tp_band(tactile.pattern,&field->puzzle);
    input(1,SD_TUNE,band);
    drop[1]=2;
    input(1,SD_LOCK,0);
    run(1200);
    CHECK(state(0)->solved==2 && state(0)->tp.band==band && !state(0)->strikes);
    input(1,SD_OPEN,1);
    input(1,SD_BUTTON,TP_DOWN);
    if (!tp_tap(tactile,field->puzzle.batteries)) {
        run(600);
        field->tp.roll=tactile.strip==TP_BLUE?-35:tactile.strip==TP_YELLOW?35:0;
        field->tp.pitch=tactile.strip==TP_GREEN?50:0;
        for (int i=0;i<1050 && !tp_digit_visible(field->remaining,tp_digit(tactile.strip));++i) run(10);
    }
    input(1,SD_BUTTON,TP_RELEASE);
    run(1050);
    check(SD_VENT,1);
    CHECK(state(0)->solved==3 && !state(0)->strikes && !state(0)->tp.pressed);
    tandem();
    combo_radio();
    maze_radio(0);
    maze_radio(1);
    wireless_radio();
    printf("radio passed, %u dropped frames, all delivered frames duplicated\n",lost);
    return 0;
}
