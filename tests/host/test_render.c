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
            CHECK(id==pair.authority);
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

int main(void)
{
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
    /* The earlier wrong cut already moved the purple core into the nonzero column. */
    CHECK(pair.peer[0].game.state.strikes==1);
    pair_control(&pair,SD_ATTACH_LEFT);
    frames(6);
    CHECK(pair.peer[0].game.state.retry_dock);
    pair_control(&pair,SD_DETACH);
    frames(24);
    pair_control(&pair,SD_ATTACH_RIGHT);
    frames(45);
    CHECK(pair.peer[0].game.state.result==SD_CLEAR);
    CHECK(counts[SD_DRAW_FULL] && counts[SD_DRAW_CLOCK] && counts[SD_DRAW_NONE]);
    printf("pixel-exact frames full=%u clock=%u skipped=%u\n",
           counts[SD_DRAW_FULL],counts[SD_DRAW_CLOCK],counts[SD_DRAW_NONE]);
    return 0;
}
