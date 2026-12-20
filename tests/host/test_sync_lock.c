// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"sync lock %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static void routes(void)
{
    unsigned seen=0;
    for (uint32_t seed=0;seed<100000;seed++) {
        sl_deal_t q=sl_deal(seed),again=sl_deal(seed);
        CHECK(!memcmp(&q,&again,sizeof q));
        sl_state_t t={.x=q.start_x,.y=q.start_y};
        bool vertical=t.x==50;
        bool reverse=(vertical?t.y:t.x)>50;
        bool flipped=vertical?q.hazard[0].left!=0:q.hazard[0].top!=0;
        seen|=1u<<(4*vertical+2*reverse+flipped);
        CHECK(!sl_contains(q.goal,t.x,t.y));
        sl_state_t sweep=t;
        CHECK(!sl_move(&sweep,&q,vertical,(uint8_t)(reverse?0:100)));
        for (int i=0;i<SL_HAZARDS;i++) {
            sl_box_t b=q.hazard[i];
            if (i) {
                sl_box_t a=q.hazard[i-1];
                int gap=vertical?(reverse?a.top-b.bottom:b.top-a.bottom)
                                :(reverse?a.left-b.right:b.left-a.right);
                CHECK(gap>=13);
            }
            CHECK(!sl_contains(b,sweep.x,sweep.y));
            CHECK(!sl_contains(b,t.x,t.y));
            CHECK(b.right<q.goal.left || b.left>q.goal.right || b.bottom<q.goal.top || b.top>q.goal.bottom);
            unsigned open=vertical?(b.left?15:85):(b.top?15:85);
            unsigned lane=i==0?37:i==1?63:92;
            CHECK(sl_move(&t,&q,!vertical,(uint8_t)open));
            CHECK(sl_move(&t,&q,vertical,(uint8_t)(reverse?100-lane:lane)));
        }
        CHECK(sl_move(&t,&q,true,(uint8_t)((q.goal.top+q.goal.bottom)/2)));
        CHECK(sl_move(&t,&q,false,(uint8_t)((q.goal.left+q.goal.right)/2)));
        CHECK(sl_contains(q.goal,t.x,t.y));
    }
    CHECK(seen==255);
}

static sd_peer_t host,remote;
static uint32_t seq[2];
static sd_state_t *const s=&host.game.state;

static bool send_op(bool field,uint8_t op,uint8_t value)
{
    uint8_t id=field?s->agent:(uint8_t)(1-s->agent);
    sd_command_t cmd;
    sd_pack_command((sd_input_t){s->round,++seq[id],id,op,value},s->sl.epoch,&cmd);
    bool ok=sd_handle_command(&host,id,&cmd);
    CHECK(!sd_handle_command(&host,id,&cmd));
    return ok;
}

static void tick(unsigned dt)
{
    sd_step(&host.game,(sd_pose_t){.online=true,.apart=true},dt);
}

static void publish(void)
{
    sd_packet_t pkt;
    sd_publish(&host,&pkt);
    CHECK(sd_receive(&remote,s->agent,&pkt));
    CHECK(!sd_receive(&remote,s->agent,&pkt));
    const sd_state_t *v=&remote.game.state;
    CHECK(s->sl.x==v->sl.x && s->sl.y==v->sl.y && s->sl.epoch==v->sl.epoch &&
          s->sl.first==v->sl.first && s->sl.pressed_at==v->sl.pressed_at &&
          s->sl.delta_ms==v->sl.delta_ms && s->solved==v->solved && s->note==v->note);
}

static void enter(unsigned agent)
{
    host=(sd_peer_t){0};
    remote=(sd_peer_t){0};
    sd_init_seeded(&host.game,40);
    sd_init_seeded(&remote.game,40);
    host.game.tactile_enabled=remote.game.tactile_enabled=true;
    s->agent=remote.game.state.agent=(uint8_t)agent;
    s->phase=SD_LOBBY;
    s->docked=true;
    for (unsigned i=1;i<5;i++) CHECK(send_op(true,SD_MISSION,0));
    CHECK(s->mission==SD_TANDEM);
    publish();
    CHECK(send_op(true,SD_READY,1) && send_op(false,SD_READY,1));
    tick(600);
    CHECK(s->phase==SD_PLAY && s->remaining==150000 && s->sl.x==50 && s->sl.y==92);
    CHECK(!send_op(false,SD_OPEN,2) && !send_op(false,SD_AXIS,5));
    CHECK(send_op(true,SD_OPEN,2) && sd_in_sync(s));
    CHECK(!send_op(false,SD_AXIS,101) && !send_op(true,SD_RUNE,1));
    CHECK(!send_op(true,SD_SWIPE,1) && !send_op(false,SD_TRIGGER,1));
    publish();
}

static void navigate(void)
{
    static const uint8_t path[]={15,63,85,37,15,8};
    for (unsigned i=0;i<sizeof path;i++) {
        int fixed=i%2?s->sl.x:s->sl.y;
        CHECK(send_op(i%2!=0,SD_AXIS,path[i]));
        CHECK((i%2?s->sl.x:s->sl.y)==fixed && !s->strikes);
        tick(100);
        publish();
    }
    CHECK(s->sl.x==15 && s->sl.y==8);
}

static void timing(unsigned agent,bool field)
{
    enter(agent);
    CHECK(send_op(false,SD_TRIGGER,0) && send_op(true,SD_TRIGGER,0));
    CHECK(s->note==SD_OUTSIDE && !s->strikes && !s->solved);
    navigate();
    CHECK(send_op(field,SD_TRIGGER,0));
    tick(400);
    CHECK(send_op(field,SD_TRIGGER,0));
    publish();
    tick(251);
    CHECK(send_op(!field,SD_TRIGGER,0) && s->note==SD_LATE && s->sl.delta_ms==651);
    CHECK(!s->strikes && !s->solved && !s->sl.first);
    publish();
    CHECK(send_op(field,SD_TRIGGER,0));
    tick(650);
    CHECK(send_op(!field,SD_TRIGGER,0) && s->solved==2 && s->sl.delta_ms==650);
    publish();
    tick(950);
    CHECK(!s->focus && send_op(true,SD_OPEN,1));
    rune_deal_t r=rune_deal(s->seed);
    for (unsigned i=0;i<RUNE_KEYS;i++) CHECK(send_op(true,SD_RUNE,r.order[i]));
    CHECK(s->phase==SD_VENT && s->solved==3 && !s->strikes);
    publish();
}

int main(void)
{
    routes();
    for (unsigned i=0;i<4;i++) timing(i&1,(i&2)!=0);
    enter(0);
    CHECK(send_op(false,SD_TRIGGER,0) && send_op(false,SD_AXIS,15) && !s->sl.first);
    CHECK(send_op(false,SD_TRIGGER,0));
    sd_command_t stale;
    sd_pack_command((sd_input_t){s->round,seq[1]+10,1,SD_AXIS,95},s->sl.epoch,&stale);
    CHECK(send_op(true,SD_BACK,0) && send_op(true,SD_OPEN,2));
    CHECK(!sd_handle_command(&host,1,&stale) && !s->sl.first && s->sl.x==15);
    CHECK(send_op(true,SD_TRIGGER,0));
    sd_step(&host.game,(sd_pose_t){0},80);
    CHECK(!s->sl.first && !send_op(false,SD_TRIGGER,0));
    tick(50);
    publish();
    sd_packet_t pkt,bad;
    sd_publish(&host,&pkt);
    for (unsigned i=67;i<70;i++) {
        bad=pkt;
        bad.bytes[i]=101;
        CHECK(!sd_receive(&remote,0,&bad));
    }
    bad=pkt;
    bad.bytes[67]=55; bad.bytes[68]=77;
    CHECK(!sd_receive(&remote,0,&bad) && sd_receive(&remote,0,&pkt));
    CHECK(send_op(false,SD_AXIS,50));
    for (unsigned i=1;i<=3;i++) {
        CHECK(send_op(true,SD_AXIS,5) && s->strikes==i && s->sl.y==86);
        CHECK(!send_op(true,SD_AXIS,1));
        publish();
        tick(1200);
    }
    CHECK(s->phase==SD_RESULT && s->result==SD_STRIKES);
    puts("sync lock: 100000 routes, swept collisions, both roles, 650/651 ms, stale inputs and snapshots OK");
    return 0;
}
