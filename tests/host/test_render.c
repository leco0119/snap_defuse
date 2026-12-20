// SPDX-License-Identifier: Apache-2.0
/* Compare the board's partial updates against the full host renderer, including
   a stale back buffer. The two displays do not share any pixels or UI state. */
#include "../../tools/simulator/pair.h"
#include "../../components/app_game_runtime/paint.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)
enum { PIXELS=SD_WIDTH*SD_HEIGHT };
static uint16_t front[2][PIXELS],draw[PIXELS],expected[PIXELS];
static uint16_t backdrop_pixels[2][PIXELS];
static sd_maze_cache_t cache[2];
static sd_state_t last[2];
static sd_touch_t last_touch[2];
static sd_view_t old[2];
static unsigned counts[3];
static pair_t pair;
/* Every full frame is hashed so a refactor can prove it changed no pixel:
   set SD_FRAME_LOG to a path to also write one hash per frame. */
static uint64_t digest=1469598103934665603ull;
static unsigned hashed;
static FILE *frame_log;

static void hash_frame(const uint16_t *fb,unsigned id)
{
    uint64_t h=1469598103934665603ull;
    const uint8_t *b=(const uint8_t *)fb;
    for (size_t i=0;i<sizeof expected;i++) h=(h^b[i])*1099511628211ull;
    digest=(digest^h)*1099511628211ull;
    if (frame_log) fprintf(frame_log,"%u %u %016llx\n",pair.tick,id,(unsigned long long)h);
    hashed++;
}

static void check_views(void)
{
    for (unsigned id=0;id<2;id++) {
        const sd_view_t v={.s=&pair.peer[id].game.state,.touch=&pair.touch[id],
            .score=sd_score(&pair.player[pair.unit[id]].book,&pair.peer[id].game.state),
            .now=pair.now,.device=id,.lost=pair.offline_ms>=SD_STALE_MS,
            .snapshot_age=id==pair.authority?0:pair.now-pair.sent,
            .edge=(uint8_t)pair.links[id].local_edge};
        memset(draw,0x37,sizeof draw);
        sd_view_t hardware=v;
        cache[id].pixels=backdrop_pixels[id];
        hardware.maze_cache=&cache[id];
        sd_draw_t mode=sd_render_update(draw,SD_WIDTH,&hardware,old[id].s?&old[id]:NULL);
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
        hash_frame(expected,id);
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

static bool same_gauge(void)
{
    for(int y=210;y<411;y++) {
        int i=y*SD_WIDTH+250;
        if(memcmp(draw+i,expected+i,190*sizeof *draw)) return false;
    }
    return true;
}

static void check_inclinometer(const sd_state_t *s)
{
    sd_state_t copy=*s;
    sd_view_t base=old[0],v=base;
    base.s=s;
    v.s=&copy;
    sd_render_view(expected,SD_WIDTH,&base);
    /* Crossing the threshold must never signal success during a hold. */
    copy.tp.pose_locked=!s->tp.pose_locked;
    sd_render_view(draw,SD_WIDTH,&v);
    CHECK(!memcmp(draw,expected,sizeof draw));
    CHECK(sd_render_update(draw,SD_WIDTH,&v,&base)==SD_DRAW_NONE);

    /* The light strip changes the clue, never the instrument. */
    unsigned seen=0;
    for(copy.seed=1;copy.seed<=64 && seen!=15;copy.seed++) {
        if(sd_module(sd_deck(&copy),copy.focus)!=MOD_GRAVITY) continue;
        unsigned bit=1u<<tp_deal(copy.seed).strip;
        if(seen&bit) continue;
        seen|=bit;
        sd_render_view(draw,SD_WIDTH,&v);
        CHECK(same_gauge());
    }
    CHECK(seen==15);
    /* Even past the threshold the ball itself must move, not just the text. */
    copy=*s;
    copy.tp.pitch=48;
    sd_render_view(expected,SD_WIDTH,&v);
    copy.tp.pitch=60;
    sd_render_view(draw,SD_WIDTH,&v);
    CHECK(memcmp(draw+240*SD_WIDTH,expected+240*SD_WIDTH,70*SD_WIDTH*sizeof *draw));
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
    s.fw.chart=1;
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

static void check_wireless_swipes(void)
{
    static const struct { int x,y,u,v,edge; } cases[]={
        /* Actual starts in the old exclusion zone, including its first pixel. */
        {316,420,290,19,SNAP_EDGE_TOP}, {172,9,211,478,SNAP_EDGE_BOTTOM},
        {31,287,478,266,SNAP_EDGE_RIGHT}, {295,439,316,101,SNAP_EDGE_TOP},
        {0,0,75,37,SNAP_EDGE_RIGHT}, {479,479,404,442,SNAP_EDGE_LEFT},
        {0,479,38,403,SNAP_EDGE_TOP}, {479,0,441,76,SNAP_EDGE_BOTTOM},
        {0,0,74,0,0}, {0,0,75,38,0}, {479,479,400,400,0},
        {-1,70,100,70,0}, {365,120,480,120,0}, {0,0,0,0,0},
    };
    sd_state_t s={.phase=SD_VENT,.manual=true,.can_snap=true};
    for(int role=0;role<2;role++) {
        for(size_t i=0;i<sizeof cases/sizeof cases[0];i++) {
            sd_touch_t touch={0};
            uint8_t value=0;
            CHECK(sd_gesture(&touch,&s,role,cases[i].x,cases[i].y,true,&value)==-1);
            int op=sd_gesture(&touch,&s,role,cases[i].u,cases[i].v,false,&value);
            CHECK(op==(cases[i].edge?SD_LATCH:-1) && value==cases[i].edge);
        }
    }
    sd_touch_t touch={0};
    uint8_t value=0;
    CHECK(sd_gesture(&touch,&s,true,0,40,true,&value)==-1);
    CHECK(sd_gesture(&touch,&s,true,100,-1,true,&value)==-1);
    CHECK(sd_gesture(&touch,&s,true,200,40,false,&value)==-1);
    CHECK(sd_gesture(&touch,&s,true,0,40,true,&value)==-1);
    s.vents++;
    CHECK(sd_gesture(&touch,&s,true,200,40,false,&value)==-1);
    CHECK(sd_gesture(&touch,&s,false,0,40,true,&value)==-1);
    s.strikes++;
    CHECK(sd_gesture(&touch,&s,false,200,40,false,&value)==-1);
    s.manual=false;
    CHECK(sd_gesture(&touch,&s,true,0,40,true,&value)==-1);
    CHECK(sd_gesture(&touch,&s,true,200,40,false,&value)==-1);
}

static void check_swipe_feedback(void)
{
    sd_state_t s={.phase=SD_VENT,.manual=true,.can_snap=true,.remaining=60000};
    sd_touch_t touch={0};
    sd_view_t v={.s=&s,.device=1,.touch=&touch};
    sd_render_view(expected,SD_WIDTH,&v);
    s.latch=SNAP_EDGE_LEFT;
    s.note_ms=SD_SWIPE_WINDOW;
    sd_render_view(draw,SD_WIDTH,&v);
    /* A pending swipe changes the status and footer but never the lookup table. */
    CHECK(memcmp(draw+140*SD_WIDTH,expected+140*SD_WIDTH,32*SD_WIDTH*sizeof *draw));
    CHECK(memcmp(draw+410*SD_WIDTH,expected+410*SD_WIDTH,60*SD_WIDTH*sizeof *draw));
    CHECK(!memcmp(draw+180*SD_WIDTH,expected+180*SD_WIDTH,224*SD_WIDTH*sizeof *draw));
    /* A delayed snapshot must not keep asking a partner to swipe past expiry. */
    v.snapshot_age=SD_SWIPE_WINDOW;
    sd_render_view(draw,SD_WIDTH,&v);
    s.latch=0;
    sd_render_view(expected,SD_WIDTH,&v);
    CHECK(!memcmp(draw,expected,sizeof draw));
    v.snapshot_age=0;
    v.lost=true;
    sd_render_view(expected,SD_WIDTH,&v);
    s.latch=4+SNAP_EDGE_TOP;
    sd_render_view(draw,SD_WIDTH,&v);
    CHECK(!memcmp(draw,expected,sizeof draw));
}

static void check_link_icons(void)
{
    pair_init(&pair,40);
    pair_control(&pair,47); /* Pulse puzzle with the FRK lamp on. */
    sd_state_t *s=&pair.peer[0].game.state;
    CHECK(s->agent==0 && s->puzzle.frk);
    for(unsigned side=0;side<2;side++) {
        sd_view_t v={.s=s,.device=side,.touch=&pair.touch[side],.now=pair.now};
        int x=side?406:434;
        for(int lost=0;lost<=1;lost++) {
            v.lost=lost;
            sd_render_view(draw,SD_WIDTH,&v);
            ink_t c=lost?SD_DANGER:MINT;
            uint16_t color=(uint16_t)(((c>>8)&0xf800)|((c>>5)&0x7e0)|((c>>3)&31));
            for(int i=0;i<3;i++) {
                int center=x+2+7*i;
                CHECK(draw[37*SD_WIDTH+center]==color);
                CHECK(draw[(35-5*i)*SD_WIDTH+center]==color);
                CHECK(draw[(32-5*i)*SD_WIDTH+center]!=color);
                if(i<2) CHECK(draw[37*SD_WIDTH+center+3]!=color);
            }
        }
    }
    /* Only the clue changes when the lamp is turned off. */
    sd_view_t field={.s=s,.device=0,.touch=&pair.touch[0],.now=pair.now};
    sd_render_view(draw,SD_WIDTH,&field);
    s->puzzle.frk=false;
    sd_render_view(expected,SD_WIDTH,&field);
    CHECK(draw[32*SD_WIDTH+416]!=expected[32*SD_WIDTH+416]);
    for(int y=24;y<40;y++)
        CHECK(!memcmp(draw+y*SD_WIDTH+434,expected+y*SD_WIDTH+434,19*sizeof *draw));
}

int main(void)
{
    const char *log_path=getenv("SD_FRAME_LOG");
    if (log_path) CHECK((frame_log=fopen(log_path,"w"))!=NULL);
    /* The clock turns red when it shows 00:30.0, not a tenth earlier. */
    CHECK(timer_ink(30100)==SD_TIMER_CALM && timer_ink(30001)==SD_TIMER_CALM);
    CHECK(timer_ink(30000)==SD_TIMER_LATE && timer_ink(0)==SD_TIMER_LATE);
    check_link_icons();
    check_wireless_swipes();
    check_swipe_feedback();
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
    unsigned layout=pair.peer[0].game.state.fw.layout;
    int card_x=480+96+(int)(layout%3)*144;
    swipe(card_x,218+(int)(layout/3)*142,card_x);
    CHECK(fw_matched(&pair.peer[0].game.state.fw));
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
    pair_control(&pair,44);
    frames(2);
    const sd_state_t *s=&pair.peer[0].game.state;
    CHECK(s->mission==SD_RUNES && s->focus==2);
    rune_deal_t q=rune_deal(s->seed);
    for (int r=0;r<RUNE_ROWS;r++) for (int c=0;c<RUNE_COLS;c++) {
        int cx=SD_WIDTH+68+c*86,cy=168+r*45;
        swipe(cx,cy,cx);
        CHECK(pair.touch[1].rune_marks==(1u<<rune_at(c,r)));
        swipe(cx,cy,cx);
        CHECK(!pair.touch[1].rune_marks);
    }
    for (unsigned i=0;i<RUNE_KEYS;i++) {
        int k=q.order[i],cx=131+217*(k%2),cy=248+112*(k/2);
        swipe(cx,cy,cx);
        CHECK(s->rune_step==i+1 && s->strikes==0);
        frames(5);
    }
    frames(30);
    CHECK(s->solved==2 && !s->focus);
    pair_control(&pair,46);
    frames(10);
    CHECK(s->mission==SD_TACTILE && s->focus==1);
    pair_pointer(&pair,0,134,298,true);
    pair_imu(&pair,0,0.62932f,0.77715f); /* 39 degrees. */
    frames(15);
    CHECK(!s->tp.pose_locked && s->tp.pitch==39);
    check_inclinometer(s);
    /* The 40 degree sample grants release tolerance even between frames. */
    pair_imu(&pair,0,0.64279f,0.76604f);
    pair_tick(&pair);
    CHECK(s->tp.pose_locked && s->tp.pitch==40);
    pair_imu(&pair,0,0.62932f,0.77715f);
    frames(1);
    CHECK(s->tp.pose_locked && s->tp.pitch==39);
    check_inclinometer(s);
    pair_pointer(&pair,0,134,298,false);
    frames(32);
    CHECK(s->solved==1 && !s->strikes);
    swipe(317,289,317);
    swipe(816,81,816);
    CHECK(pair.touch[1].tab==1);
    for (int i=0;i<8;i++) {
        int col=480+121+215*(i/4),row=168+42*(i%4);
        swipe(col,row,col);
        CHECK(pair.touch[1].bookmark[1]==(unsigned)i+1);
    }
    swipe(222,239,222);
    frames(56);
    CHECK(s->tp.playback==1 && !s->tp.play_ms);
    swipe(65,318,315);
    CHECK(s->tp.band==6);
    swipe(323,381,323);
    frames(35);
    CHECK(s->phase==SD_VENT && !s->strikes);
    pair_control(&pair,49);
    frames(3);
    CHECK(sd_in_sync(s) && s->sl.x==50 && s->sl.y==92);
    swipe(480+143,391,480+73);
    CHECK(s->sl.x==15);
    swipe(57,331,57);
    swipe(480+213,391,480+213);
    swipe(57,279,57);
    swipe(480+73,391,480+73);
    swipe(57,221,57);
    CHECK(!s->strikes && s->sl.x==15 && s->sl.y==8);
    swipe(391,355,391);
    frames(22);
    swipe(844,355,844);
    CHECK(s->note==SD_LATE && !s->strikes && !s->solved);
    swipe(844,355,844);
    swipe(391,355,391);
    frames(34);
    CHECK(s->solved==2 && !s->focus && !s->strikes);
    /* The live consoles in the fourth slot must survive clock-only redraws. */
    pair_control(&pair,57);
    frames(3);
    swipe(127,362,127);
    swipe(775,80,775);
    CHECK(sd_in_map(s) && pair.touch[1].tab==2);
    pair_pointer(&pair,1,620,439,true);
    frames(53);
    pair_pointer(&pair,1,620,439,false);
    frames(9);
    swipe(75,168,75);
    swipe(335,205,335);
    swipe(665,80,665);
    pair_pointer(&pair,0,134,298,true);
    pair_imu(&pair,0,0.64279f,0.76604f);
    frames(15);
    check_inclinometer(s);
    pair_pointer(&pair,0,134,298,false);
    frames(30);
    CHECK(s->solved==2 && !s->focus);
    pair_control(&pair,51);
    frames(2);
    swipe(126,218,126);
    swipe(135,385,177);
    frames(34);
    CHECK(s->cut[0]==8 && s->strikes==1);
    swipe(80,168,80);
    pair_control(&pair,55);
    swipe(334,366,334);
    swipe(858,80,858);
    swipe(480+143,391,480+73);
    swipe(391,355,391);
    frames(24);
    CHECK(s->sl.x==15 && s->sl.first==SL_FIELD && pair.touch[1].tab==3);
    pair_control(&pair,55);
    frames(3);
    swipe(128,366,128);
    swipe(480+294,80,480+294);
    swipe(233,239,233);
    frames(56);
    swipe(265,325,265);
    CHECK(s->tp.band==5 && pair.touch[1].tab==2);
    pair_control(&pair,57);
    swipe(334,371,334);
    swipe(480+402,80,480+402);
    frames(4);
    CHECK(sd_in_sync(s) && pair.touch[1].tab==3);
    pair_control(&pair,60);
    frames(14);
    pair_imu(&pair,0,0.35f,1);
    frames(12);
    CHECK(sd_in_maze(s) && s->maze.y<MZ_START_Y*MZ_UNIT);
    /* The two map interiors should match pixel by pixel during live motion. */
    for(int y=105;y<105+MZ_H;y++)
        CHECK(!memcmp(front[0]+y*SD_WIDTH+30,front[1]+y*SD_WIDTH+30,MZ_W*sizeof(uint16_t)));
    CHECK(cache[0].valid && cache[1].valid);
    /* Reuse one cache across roles, relay activation, reconnects, docking
       and recovery. The independent uncached path must match every pixel. */
    for(unsigned i=0;i<32;i++) {
        sd_state_t state=*s;
        state.maze.clock=i*223;
        state.maze.relay=(i>>1)&1;
        state.docked=(i>>2)&1;
        sd_view_t v={.s=&state,.device=(i>>3)&1,.touch=&pair.touch[0],.lost=(i>>4)&1};
        sd_render_view(expected,SD_WIDTH,&v);
        v.maze_cache=&cache[0];
        sd_render_view(draw,SD_WIDTH,&v);
        CHECK(!memcmp(expected,draw,sizeof expected));
    }
    /* The optional expert clock and silent pulse must stay pixel-exact
       when the update path suppresses frames between visible changes. */
    pair_control(&pair,SIM_OPTIONS);
    frames(2);
    swipe(350,108,350);
    swipe(855,340,855);
    swipe(345,418,345);
    CHECK(s->options==(SD_SHOW_TIME|SD_NO_MOTOR) && s->menu==SD_MAIN);
    for(int i=0;i<2;i++) swipe(400,172,400);
    swipe(325,410,325);
    swipe(805,410,805);
    pair_control(&pair,22);
    frames(21);
    swipe(351,270,351);
    swipe(840,82,840);
    swipe(233,237,233);
    CHECK(s->mission==SD_TACTILE && s->focus==2 && s->tp.playback);
    frames(66);
    CHECK(counts[SD_DRAW_FULL] && counts[SD_DRAW_CLOCK] && counts[SD_DRAW_NONE]);
    printf("pixel-exact frames full=%u clock=%u skipped=%u\n",
           counts[SD_DRAW_FULL],counts[SD_DRAW_CLOCK],counts[SD_DRAW_NONE]);
    printf("frame digest %016llx over %u frames\n",(unsigned long long)digest,hashed);
    if (frame_log) fclose(frame_log);
    return 0;
}
