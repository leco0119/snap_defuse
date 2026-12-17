// SPDX-License-Identifier: Apache-2.0
/* Compare the board's partial updates against the full host renderer, including
   a stale back buffer. The two displays do not share any pixels or UI state. */
#include "../../tools/simulator/pair.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { PIXELS=SD_WIDTH*SD_HEIGHT };
static uint16_t front[2][PIXELS],draw[PIXELS],expected[PIXELS];
static sd_state_t last[2];
static sd_touch_t last_touch[2];
static sd_view_t old[2];
static unsigned counts[3];
static pair_t pair;

static void check_views(void)
{
    for (unsigned id=0;id<2;id++) {
        const sd_view_t v={.s=&pair.peer[id].game.state,.touch=&pair.touch[id],
            .now=pair.now,.device=id,.lost=pair.offline_ms>=SD_STALE_MS,
            .snapshot_age=id==pair.authority?0:pair.now-pair.sent};
        memset(draw,0x37,sizeof draw);
        sd_draw_t mode=sd_render_update(draw,SD_WIDTH,&v,old[id].s?&old[id]:NULL);
        counts[mode]++;
        if (mode==SD_DRAW_FULL) memcpy(front[id],draw,sizeof draw);
        if (mode==SD_DRAW_CLOCK) {
            CHECK(id==pair.authority || v.s->phase==SD_VENT);
            for(int y=SD_CLOCK_Y;y<SD_CLOCK_Y+SD_CLOCK_H;y++) {
                int i=y*SD_WIDTH+SD_CLOCK_X;
                memcpy(front[id]+i,draw+i,SD_CLOCK_W*sizeof *draw);
            }
        }
        if(mode!=SD_DRAW_NONE) {
            last[id]=*v.s;
            last_touch[id]=*v.touch;
            old[id]=v;
            old[id].s=&last[id];
            old[id].touch=&last_touch[id];
        }
        sd_render_view(expected,SD_WIDTH,&v);
        if (memcmp(front[id],expected,sizeof expected)) {
            for(int i=0;i<PIXELS;i++) if (front[id][i]!=expected[i]) {
                fprintf(stderr,"tick %u, side %u, update %d, mismatch (%d,%d)\n",
                        pair.tick,id,mode,i%SD_WIDTH,i/SD_WIDTH);
                exit(1);
            }
        }
    }
}

static void frames(int n)
{
    while(n--) { pair_tick(&pair); check_views(); }
}

static void swipe(int x,int y,int to)
{
    pair_pointer(&pair,0,x,y,true);
    frames(1);
    pair_pointer(&pair,0,to,y,true);
    frames(1);
    pair_pointer(&pair,0,to,y,false);
    frames(1);
}

static void map_taps(void)
{
    sd_state_t s={.phase=SD_PLAY,.mission=SD_FIREWALL,.focus=2};
    /* Check every pair, including the false neighbours at a row boundary. */
    for(int from=0;from<FW_CELLS;from++) for(int to=0;to<FW_CELLS;to++) {
        s.fw.pos=(uint8_t)from;
        sd_touch_t touch={0};
        uint8_t dir=0xff;
        int x=187+56*(to%FW_SIDE),y=173+56*(to/FW_SIDE);
        CHECK(sd_gesture(&touch,&s,true,x,y,true,&dir)==-1);
        int op=sd_gesture(&touch,&s,true,x,y,false,&dir);
        if(to==from-FW_SIDE) CHECK(op==SD_MOVE && dir==FW_UP);
        else if(to==from+FW_SIDE) CHECK(op==SD_MOVE && dir==FW_DOWN);
        else if(to==from-1 && from%FW_SIDE!=0) CHECK(op==SD_MOVE && dir==FW_LEFT);
        else if(to==from+1 && to%FW_SIDE!=0) CHECK(op==SD_MOVE && dir==FW_RIGHT);
        else CHECK(op==-1);
        CHECK(sd_gesture(&touch,&s,true,x,y,false,&dir)==-1);
    }
}

int main(void)
{
    map_taps();
    pair_init(&pair,SD_EXAMPLE_SEED);
    pair_control(&pair,39);
    frames(91);
    swipe(630,184,630);
    swipe(218,234,254);
    frames(40);
    swipe(333,298,185);
    frames(35);
    swipe(358,299,358);
    swipe(865,74,865);
    swipe(120,332,425);
    frames(41);
    CHECK(pair.peer[0].game.state.solved==3);
    /* One earlier wrong cut. Using the zero-strike edge now costs one more. */
    CHECK(pair.peer[0].game.state.strikes==1);
    pair_control(&pair,SD_ATTACH_LEFT);
    frames(6);
    CHECK(pair.peer[0].game.state.retry_dock);
    pair_control(&pair,SD_DETACH);
    frames(24);
    CHECK(pair.peer[0].game.state.strikes==2);
    pair_control(&pair,SD_ATTACH_LEFT);
    frames(9);
    CHECK(pair.peer[0].game.state.vents==1 && !pair.peer[0].game.state.retry_dock);
    pair_control(&pair,SD_DETACH);
    frames(25);
    swipe(198,325,198);
    swipe(775,377,775);
    pair_control(&pair,SD_ATTACH_TOP);
    frames(45);
    CHECK(pair.peer[0].game.state.result==SD_CLEAR);
    pair_control(&pair,42);
    frames(2);
    swipe(700,228,700);
    pair_pointer(&pair,1,620,439,true);
    frames(52);
    CHECK(pair.peer[0].game.state.fw.gate==FW_A);
    pair_pointer(&pair,1,620,439,false);
    frames(65);
    int pos=pair.peer[0].game.state.fw.pos;
    int next=pos%FW_SIDE==0?pos+1:pos-1;
    int x=187+56*(next%FW_SIDE),y=173+56*(next/FW_SIDE);
    pair_pointer(&pair,0,x,y,true);
    frames(3);
    CHECK(pair.touch[0].armed && pair.peer[0].game.state.fw.pos==pos);
    pair_pointer(&pair,0,x,y,false);
    frames(5);
    pair_control(&pair,SD_OFFLINE);
    frames(28);
    pair_control(&pair,SD_OFFLINE);
    frames(3);
    CHECK(counts[SD_DRAW_FULL] && counts[SD_DRAW_CLOCK] && counts[SD_DRAW_NONE]);
    printf("pixel-exact frames full=%u clock=%u skipped=%u\n",
           counts[SD_DRAW_FULL],counts[SD_DRAW_CLOCK],counts[SD_DRAW_NONE]);
    return 0;
}
