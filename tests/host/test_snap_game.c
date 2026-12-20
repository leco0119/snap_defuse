// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static const sd_pose_t apart={.online=true,.apart=true};
static const sd_pose_t joined={.online=true,.confirmed=true,.session=1,
                                .edge={SNAP_EDGE_RIGHT,SNAP_EDGE_LEFT}};

static void play(sd_game_t *g)
{
    sd_init_seeded(g,0);
    sd_step(g,joined,0);
    CHECK(g->state.phase==SD_LOBBY);
    CHECK(sd_apply(g,(sd_input_t){1,1,0,SD_READY,1}));
    CHECK(!sd_apply(g,(sd_input_t){1,1,0,SD_READY,0}));
    CHECK(sd_apply(g,(sd_input_t){1,1,1,SD_READY,1}));
    sd_step(g,apart,599);
    CHECK(g->state.phase==SD_ARMED);
    sd_step(g,joined,1);
    sd_step(g,(sd_pose_t){.apart=true},3000);
    CHECK(g->state.phase==SD_ARMED);
    sd_step(g,apart,600);
    CHECK(g->state.phase==SD_PLAY && g->state.remaining==120000);
    CHECK(!sd_apply(g,(sd_input_t){1,2,1,SD_OPEN,1}));
}

static void solve(sd_game_t *g)
{
    CHECK(sd_apply(g,(sd_input_t){1,2,0,SD_OPEN,2}));
    CHECK(sd_apply(g,(sd_input_t){1,3,0,SD_SWIPE,sd_choice(&g->state.puzzle,2).number}));
    CHECK(g->state.focus==2 && g->state.solved==2 && g->state.note==SD_SOLVED);
    sd_pose_t hold = g->state.docked ? joined : apart;
    sd_step(g,hold,SD_FLASH_MS-1);
    CHECK(!sd_apply(g,(sd_input_t){1,4,0,SD_BACK,0}));
    CHECK(g->state.focus==2);
    sd_step(g,hold,1);
    CHECK(!g->state.focus && g->state.note==SD_IDLE);
    CHECK(sd_apply(g,(sd_input_t){1,5,0,SD_OPEN,1}));
    CHECK(sd_apply(g,(sd_input_t){1,6,0,SD_SWIPE,sd_choice(&g->state.puzzle,1).number}));
    CHECK(g->state.phase==SD_VENT);
}

static void test_lifecycle(void)
{
    sd_game_t g;
    play(&g);
    sd_step(&g,apart,119000);
    solve(&g);
    CHECK(g.state.remaining==15000 && g.state.elapsed==119000+SD_FLASH_MS);
    sd_pose_t snap=joined;
    snap.session++;
    snap.rotation=180;
    sd_step(&g,snap,10);
    CHECK(g.state.strikes==1 && !g.state.can_snap && g.state.retry_dock && !g.state.focus);
    sd_step(&g,(sd_pose_t){.online=true},2400);
    snap.session++;
    sd_step(&g,snap,10);
    CHECK(g.state.strikes==1);
    sd_step(&g,apart,600);
    snap.rotation=0;
    snap.session++;
    sd_vent_t q=sd_vent_deal(g.state.seed,0);
    snap.edge[0]=sd_vent_edge(q,true,q.expert,1);
    snap.edge[1]=sd_vent_edge(q,false,q.field,1);
    sd_step(&g,snap,10);
    CHECK(g.state.phase==SD_VENT && g.state.vents==1 && !g.state.retry_dock);
    CHECK(!g.state.can_snap && !g.state.result);
    sd_step(&g,apart,600);
    snap.session++;
    q=sd_vent_deal(g.state.seed,1);
    snap.edge[0]=sd_vent_edge(q,true,q.expert,1);
    snap.edge[1]=sd_vent_edge(q,false,q.field,1);
    sd_step(&g,snap,10);
    CHECK(g.state.result==SD_CLEAR && g.state.strikes==1);
    sd_step(&g,snap,50000);
    CHECK(g.state.result==SD_CLEAR);
    CHECK(sd_apply(&g,(sd_input_t){1,7,0,SD_RETRY,1}));
    CHECK(g.state.round==2 && g.state.phase==SD_ARMED);
    CHECK(g.state.seed==sd_next_seed(0) && !g.state.solved && !g.state.last_wire && !g.state.vents);
    CHECK(!g.state.cut[0] && !g.state.cut[1] && !g.state.retry_dock);
    sd_puzzle_t expected=sd_deal(g.state.seed);
    CHECK(!strcmp(g.state.puzzle.serial,expected.serial));
    CHECK(!sd_apply(&g,(sd_input_t){1,9,0,SD_READY,0}));
    play(&g);
    sd_step(&g,snap,50);
    CHECK(g.state.strikes==0 && g.state.note==SD_EARLY);
    solve(&g);
    CHECK(!g.state.can_snap);
    sd_step(&g,snap,50);
    CHECK(!g.state.result && g.state.strikes==0);
    sd_step(&g,apart,600);
    snap.session++;
    sd_step(&g,snap,g.state.remaining);
    CHECK(g.state.result==SD_TIMEOUT);
}

static snap_edge_t opposite(snap_edge_t edge)
{
    CHECK(edge>=SNAP_EDGE_TOP && edge<=SNAP_EDGE_LEFT);
    return (snap_edge_t)(1+((edge+1)%4));
}

static void test_tables(void)
{
    unsigned pairs[SD_VENTS]={0},edges[SD_VENTS]={0};
    for(uint32_t seed=0;seed<10000;seed++) {
        sd_vent_t first=sd_vent_deal(seed,0);
        for(unsigned stage=0;stage<SD_VENTS;stage++) {
            sd_vent_t q=sd_vent_deal(seed,stage);
            CHECK(q.field<SD_CORES && q.expert<SD_CORES && q.field!=q.expert);
            CHECK(sd_vent_edge(q,true,q.field,0)==SNAP_EDGE_NONE);
            CHECK(sd_vent_edge(q,false,q.expert,0)==SNAP_EDGE_NONE);
            if(stage) {
                CHECK(q.field!=first.field && q.expert!=first.expert);
                CHECK((q.field_edge%2)!=(first.field_edge%2));
            }
            unsigned decoy=3u-q.field-q.expert;
            pairs[stage]|=1u<<(q.field*3+q.expert);
            edges[stage]|=1u<<q.field_edge;
            for(unsigned strikes=0;strikes<3;strikes++) {
                snap_edge_t a=sd_vent_edge(q,true,q.expert,strikes);
                snap_edge_t b=sd_vent_edge(q,false,q.field,strikes);
                CHECK(b==opposite(a));
                CHECK(a==(strikes==1?opposite(q.field_edge):q.field_edge));
                CHECK(sd_vent_edge(q,true,decoy,strikes)==b);
                CHECK(sd_vent_edge(q,false,decoy,strikes)==a);
            }
        }
    }
    for(int stage=0;stage<SD_VENTS;stage++) {
        CHECK(pairs[stage]==0xEE); /* All six ordered pairs, excluding 0,4,8. */
        CHECK(edges[stage]==0x1E);
    }
}

static void test_contacts(void)
{
    sd_game_t initial;
    play(&initial);
    solve(&initial);
    for(unsigned side=0;side<2;side++) for(unsigned stage=0;stage<SD_VENTS;stage++)
    for(unsigned strikes=0;strikes<3;strikes++) {
        sd_vent_t q=sd_vent_deal(initial.state.seed,stage);
        snap_edge_t field=sd_vent_edge(q,true,q.expert,strikes);
        for(int i=1;i<=4;i++) for(int j=1;j<=4;j++) {
            sd_game_t g=initial;
            g.state.agent=(uint8_t)side;
            g.state.vents=(uint8_t)stage;
            g.state.strikes=(uint8_t)strikes;
            sd_pose_t p=joined;
            p.session=2;
            p.edge[side]=(snap_edge_t)i;
            p.edge[1-side]=(snap_edge_t)j;
            bool good=p.edge[side]==field && p.edge[1-side]==opposite(field);
            sd_step(&g,p,10);
            CHECK(!g.state.can_snap && g.state.vents==stage+good);
            CHECK(g.state.strikes==strikes+!good);
            CHECK((g.state.result==SD_CLEAR)==(good && stage==1));
            CHECK((g.state.result==SD_STRIKES)==(!good && strikes==2));
        }
    }
    /* A second release must be continuous, online and confirmed by both peers.
       Device sessions can change while still physically attached. */
    sd_game_t g=initial;
    sd_pose_t p=joined;
    p.session=2;
    sd_vent_t q=sd_vent_deal(g.state.seed,0);
    p.edge[0]=q.field_edge;
    p.edge[1]=opposite(q.field_edge);
    sd_step(&g,p,5);
    sd_step(&g,p,1000);
    p.session++;
    sd_step(&g,p,1000);
    CHECK(g.state.vents==1 && !g.state.can_snap && !g.state.strikes);
    sd_step(&g,apart,599);
    sd_step(&g,(sd_pose_t){.apart=true},1000);
    sd_step(&g,apart,599);
    CHECK(!g.state.can_snap);
    sd_step(&g,(sd_pose_t){.online=true},1000);
    sd_step(&g,apart,599);
    CHECK(!g.state.can_snap);
    sd_step(&g,apart,1);
    CHECK(g.state.can_snap);
    sd_step(&g,p,1);
    CHECK(g.state.vents==1 && !g.state.strikes);
    p.session++;
    sd_step(&g,p,1);
    CHECK(g.state.vents==1 && g.state.strikes==1 && g.state.retry_dock);
    sd_step(&g,apart,600);
    sd_step(&g,apart,g.state.remaining);
    CHECK(g.state.result==SD_TIMEOUT && g.state.vents==1);
}

static void test_wiring(void)
{
    sd_game_t g;
    play(&g);
    uint8_t correct=sd_choice(&g.state.puzzle,1).number;
    uint8_t wrong=correct==1?2:1;
    CHECK(!sd_apply(&g,(sd_input_t){1,2,0,SD_SWIPE,correct}));
    CHECK(sd_apply(&g,(sd_input_t){1,3,0,SD_OPEN,1}));
    CHECK(sd_apply(&g,(sd_input_t){1,4,0,SD_BACK,0}));
    CHECK(sd_apply(&g,(sd_input_t){1,5,0,SD_OPEN,1}));
    CHECK(correct==sd_choice(&g.state.puzzle,1).number && !g.state.strikes);
    CHECK(!sd_apply(&g,(sd_input_t){1,6,0,SD_SWIPE,4}));
    CHECK(sd_apply(&g,(sd_input_t){1,7,0,SD_SWIPE,wrong}));
    CHECK(!sd_apply(&g,(sd_input_t){1,8,0,SD_SWIPE,wrong}));
    CHECK(g.state.strikes==1 && g.state.note==SD_WRONG_WIRE && g.state.last_wire==wrong);
    sd_step(&g,apart,1800);
    CHECK(!sd_apply(&g,(sd_input_t){1,9,0,SD_SWIPE,wrong}));
    CHECK(g.state.strikes==1 && g.state.cut[0]==(1u<<(wrong-1)));
    CHECK(sd_apply(&g,(sd_input_t){1,10,0,SD_BACK,0}));
    CHECK(sd_apply(&g,(sd_input_t){1,11,0,SD_OPEN,1}));
    CHECK(!sd_apply(&g,(sd_input_t){1,12,0,SD_SWIPE,wrong}));
    uint8_t other=(uint8_t)(6-correct-wrong);
    CHECK(sd_apply(&g,(sd_input_t){1,13,0,SD_SWIPE,other}));
    CHECK(sd_apply(&g,(sd_input_t){1,14,0,SD_SWIPE,correct}));
    CHECK(g.state.solved==1 && g.state.strikes==2 && g.state.cut[0]==7);
    sd_step(&g,apart,SD_FLASH_MS);
    CHECK(sd_apply(&g,(sd_input_t){1,15,0,SD_OPEN,2}));
    wrong=sd_choice(&g.state.puzzle,2).number==1?2:1;
    CHECK(sd_apply(&g,(sd_input_t){1,16,0,SD_SWIPE,wrong}));
    CHECK(g.state.result==SD_STRIKES && g.state.strikes==3 && g.state.focus==2);
    CHECK(g.state.note_ms==SD_FLASH_MS && g.state.cut[1]==(1u<<(wrong-1)));
}

static void test_updates(void)
{
    sd_peer_t a={0},b={0};
    sd_init(&a.game);
    CHECK(sd_answer(1)==2 && sd_answer(2)==3);
    sd_init_seeded(&b.game,0);
    sd_step(&a.game,joined,0);
    sd_packet_t first,second;
    a.game.state.cut[0]=3;
    a.game.state.cut[1]=12;
    a.game.state.retry_dock=true;
    sd_publish(&a,&first);
    second=first;
    second.bytes[2]=3; /* Older snapshots used byte 10 for a color. */
    CHECK(!sd_receive(&b,0,&second));
    second=first;
    second.bytes[10]=1;
    CHECK(!sd_receive(&b,0,&second));
    second=first;
    second.bytes[64]=8;
    CHECK(!sd_receive(&b,0,&second));
    second=first;
    second.bytes[65]=16;
    CHECK(!sd_receive(&b,0,&second));
    CHECK(!sd_receive(&b,1,&first));
    CHECK(sd_receive(&b,0,&first));
    CHECK(b.game.state.cut[0]==3 && b.game.state.cut[1]==12 && b.game.state.retry_dock);
    CHECK(b.game.state.seed==1499 && !strcmp(b.game.state.puzzle.serial,"S39-3A9"));
    CHECK(!memcmp(a.game.state.puzzle.wires,b.game.state.puzzle.wires,sizeof a.game.state.puzzle.wires));
    sd_command_t evt;
    sd_pack_command((sd_input_t){1,1,1,SD_SWAP,0},0,&evt);
    CHECK(!sd_handle_command(&a,0,&evt));
    CHECK(sd_handle_command(&a,1,&evt));
    CHECK(!sd_handle_command(&a,1,&evt));
    sd_publish(&a,&second);
    CHECK(sd_receive(&b,0,&second));
    CHECK(!sd_receive(&b,0,&first) && b.game.state.agent==1);
    CHECK(!sd_handle_command(&b,1,&evt));
    sd_publish(&b,&first);
    CHECK(sd_receive(&a,1,&first));
    CHECK(!sd_receive(&a,1,&first));
    CHECK(!sd_receive(&a,1,&second));
}

static void test_observation(void)
{
    snap_link_t links[2];
    snap_link_init(links,1);
    snap_link_init(links+1,2);
    snap_link_on_attached(links,2,15,SNAP_EDGE_RIGHT,SNAP_EDGE_LEFT,0,0);
    CHECK(!sd_observe(links,true).confirmed);
    snap_link_on_attached(links+1,1,15,SNAP_EDGE_LEFT,SNAP_EDGE_RIGHT,0,0);
    CHECK(sd_observe(links,true).confirmed);
    snap_link_on_detached(links,2,15,100);
    CHECK(!sd_observe(links,true).apart);
    snap_link_on_detached(links+1,1,15,100);
    links[1].detected_edges=SNAP_EDGE_MASK_LEFT;
    CHECK(!sd_observe(links,true).apart);
    links[1].detected_edges=0;
    CHECK(sd_observe(links,true).apart);
}

int main(void)
{
    test_lifecycle();
    test_tables();
    test_contacts();
    test_wiring();
    test_updates();
    test_observation();
    puts("snap_game: passed");
    return 0;
}
