// SPDX-License-Identifier: Apache-2.0
#include "../../components/app_game/include/maze.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"maze failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static void move(mz_state_t *m,int x,int y,unsigned ms)
{
    m->horizontal=(int8_t)x;
    m->vertical=(int8_t)y;
    if (mz_tick(m,ms)) {
        fprintf(stderr,"unexpected hit %u at (%u,%u), clock %u\n",m->hit,m->x,m->y,m->clock);
        exit(1);
    }
}

static void path(unsigned seed,int tilt)
{
    mz_state_t m;
    mz_start(&m,seed,false);
    unsigned start=m.clock;
    move(&m,4,-4,800);
    CHECK(m.phase==MZ_CENTER && m.clock==start);
    move(&m,-3,3,MZ_HOLD);
    CHECK(m.phase==MZ_MOVING);
    /* Cross the opposed apertures as they pass, stop inside the copper ring,
       wait a full cycle, then cut diagonally through the staggered beams. */
    unsigned v=tilt==16?8:10;
    move(&m,0,tilt,6800/v);
    if (m.clock<1150) move(&m,0,0,1150-m.clock);
    move(&m,tilt,0,14600/v);
    CHECK(m.x==MZ_RELAY_X*MZ_UNIT && m.y==154*MZ_UNIT && !m.relay);
    move(&m,0,0,MZ_PERIOD+MZ_HOLD);
    CHECK(m.relay && m.clock<=3500);
    move(&m,0,0,3500-m.clock);
    move(&m,tilt,tilt,11000/v);
    move(&m,tilt,0,7400/v);
    CHECK(m.x==MZ_END_X*MZ_UNIT && m.y==MZ_END_Y*MZ_UNIT);
    move(&m,0,0,MZ_HOLD-1);
    CHECK(m.phase==MZ_MOVING);
    move(&m,0,0,1);
    CHECK(m.phase==MZ_DOCKED);
    move(&m,-20,-20,8000);
    CHECK(m.x==MZ_END_X*MZ_UNIT && m.y==MZ_END_Y*MZ_UNIT);
}

static void geometry(void)
{
    mz_state_t m={0};
    for (unsigned t=0;t<MZ_PERIOD;t++) {
        bool open,after;
        unsigned ahead=mz_window(t,&open);
        mz_beam_t a=mz_beam(2,t,true),b=mz_beam(3,t,true);
        CHECK(open==(a.c.y-a.b.y>=46*MZ_UNIT && b.c.y-b.b.y>=46*MZ_UNIT));
        mz_window((t+ahead)%MZ_PERIOD,&after);
        CHECK(ahead && open!=after);
        m.clock=(uint16_t)t;
        mz_beam_t first=mz_beam(0,t,false),second=mz_beam(1,t,false);
        mz_beam_t sweep=mz_beam(MZ_SWEEPER,t,true);
        /* No two sliding emitters may obscure one another on any rail. */
        const int pad=24*MZ_UNIT;
        CHECK(second.a.x-first.a.x>=pad && a.a.x-second.a.x>=pad && b.a.x-a.a.x>=pad);
        CHECK(sweep.a.x-second.d.x>=pad && first.d.x-sweep.a.x>=pad && a.d.x-first.d.x>=pad);
        CHECK(b.d.y-sweep.d.y>=pad);
        for (unsigned i=0;i<MZ_BEAMS;i++) {
            mz_beam_t beam=mz_beam(i,t,true);
            CHECK(beam.a.x!=beam.d.x && beam.a.y!=beam.d.y);
            if (i!=MZ_SWEEPER) CHECK(beam.b.y>=0 && beam.c.y<=beam.d.y && beam.b.y<=beam.c.y);
            if (i>=MZ_SCANS && i<MZ_SWEEPER) {
                mz_beam_t closed=mz_beam(i,t,false);
                CHECK(closed.b.x==closed.c.x && closed.b.y==closed.c.y);
            }
            m.x=(uint16_t)((beam.c.x+beam.d.x)/2);
            m.y=(uint16_t)((beam.c.y+beam.d.y)/2);
            m.relay=true;
            CHECK(mz_contact(&m)!=MZ_NONE);
        }
        /* A player may wait indefinitely at any checkpoint. */
        m.x=MZ_START_X*MZ_UNIT; m.y=MZ_START_Y*MZ_UNIT;
        m.relay=false;
        CHECK(!mz_contact(&m));
        m.x=MZ_RELAY_X*MZ_UNIT; m.y=MZ_RELAY_Y*MZ_UNIT;
        CHECK(!mz_contact(&m));
        m.relay=true;
        CHECK(!mz_contact(&m));
        m.x=MZ_END_X*MZ_UNIT; m.y=MZ_END_Y*MZ_UNIT;
        CHECK(!mz_contact(&m));
    }
    /* The finite, circular tip is live at exact tangency, the red halo isn't. */
    m.clock=2200;
    mz_beam_t beam=mz_beam(0,m.clock,false);
    m.x=(uint16_t)beam.b.x;
    m.y=(uint16_t)(beam.b.y+(MZ_R+MZ_BEAM_R)*MZ_UNIT);
    CHECK(mz_contact(&m)==MZ_INFRARED);
    ++m.y;
    CHECK(!mz_contact(&m));
}

/* Feed the same board coordinates captured by SDMZ into the native model.
   Also export the endpoints for an independent distance check in the report. */
static int inspect_frames(void)
{
    char line[96];
    while (fgets(line,sizeof line,stdin)) {
        unsigned x,y,clock,relay;
#ifdef _MSC_VER
        int count=sscanf_s(line,"%u %u %u %u",&x,&y,&clock,&relay);
#else
        int count=sscanf(line,"%u %u %u %u",&x,&y,&clock,&relay);
#endif
        if (count!=4 || clock>=MZ_PERIOD || relay>1 || x>MZ_W*MZ_UNIT || y>MZ_H*MZ_UNIT) return 2;
        mz_state_t m={.x=(uint16_t)x,.y=(uint16_t)y,.clock=(uint16_t)clock,.relay=relay!=0};
        printf("%d %d %d %d %d %d",mz_contact(&m),MZ_UNIT,MZ_W,MZ_H,MZ_R,MZ_BEAM_R);
        for (unsigned i=0;i<MZ_BEAMS;i++) {
            mz_beam_t b=mz_beam(i,clock,m.relay);
            printf(" %d %d %d %d %d %d %d %d",b.a.x,b.a.y,b.b.x,b.b.y,b.c.x,b.c.y,b.d.x,b.d.y);
        }
        putchar('\n');
    }
    return ferror(stdin)?1:0;
}

int main(int argc,char **argv)
{
    if (argc==2 && strcmp(argv[1],"--contacts")==0) return inspect_frames();
    for (unsigned seed=0;seed<5;seed++) {
        path(seed,16);
        path(seed,20);
    }
    geometry();
    mz_state_t m;
    mz_start(&m,0,true);
    move(&m,0,0,MZ_PERIOD+MZ_HOLD);
    move(&m,-20,0,359);
    CHECK(mz_tick(&m,1)==MZ_FRAME && m.x==MZ_R*MZ_UNIT);
    CHECK(!mz_tick(&m,MZ_RETRY-1) && m.phase==MZ_HIT);
    CHECK(!mz_tick(&m,1) && m.phase==MZ_CENTER && m.x==MZ_START_X*MZ_UNIT);
    move(&m,0,0,MZ_HOLD);
    /* Holding right from the starting point runs into a closed beam. */
    m.horizontal=20;
    CHECK(mz_tick(&m,1800)==MZ_INFRARED);
    mz_start(&m,0,true);
    move(&m,0,0,MZ_HOLD+2000);
    m.x=117*MZ_UNIT; m.y=146*MZ_UNIT;
    CHECK(!mz_contact(&m));
    CHECK(mz_tick(&m,MZ_PERIOD)==MZ_INFRARED);
    m.relay=true;
    CHECK(!mz_tick(&m,MZ_RETRY) && m.x==MZ_RELAY_X*MZ_UNIT && m.y==MZ_RELAY_Y*MZ_UNIT);
    move(&m,0,0,MZ_HOLD);
    m.clock=0;
    m.x=265*MZ_UNIT; m.y=196*MZ_UNIT;
    CHECK(!mz_contact(&m));
    CHECK(mz_tick(&m,MZ_PERIOD)==MZ_SWEEP);
    puts("Infrared openings, swept tips, moving interceptors, ten routes and checkpoints passed");
    return 0;
}
