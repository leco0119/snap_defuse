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
    snap_edge_t right=left==SNAP_EDGE_LEFT?SNAP_EDGE_RIGHT:SNAP_EDGE_LEFT;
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
    CHECK(!memcmp(state(0)->puzzle.wires,state(1)->puzzle.wires,8));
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
    snap_edge_t target=sd_target(state(1)->color,1);
    dock(101,target==SNAP_EDGE_LEFT?SNAP_EDGE_RIGHT:SNAP_EDGE_LEFT);
    drop[1]=2;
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
    dock(102,SNAP_EDGE_RIGHT);
    run(1050);
    check(SD_LOBBY,0);
    CHECK(state(1)->seed==932);
    printf("radio passed, %u dropped frames, all delivered frames duplicated\n",lost);
    return 0;
}
