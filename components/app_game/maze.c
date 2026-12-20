// SPDX-License-Identifier: Apache-2.0
#include "include/maze.h"
#include <stdlib.h>

/* Each rail motor reverses at the end stops. Preserve sub-pixel positions
   for both sloping segments and their moving tips. */
enum { STAGGER=540, DELAY=1000, OPEN_STEP=43, WIDE=23, HALF=MZ_PERIOD/2 };

static int ramp(unsigned clock)
{
    int t=(int)(clock%MZ_PERIOD);
    return t<=HALF?t:MZ_PERIOD-t;
}

static int slide(int a,int b,int t)
{
    return a*MZ_UNIT+(b-a)*MZ_UNIT*t/HALF;
}

/* Time to the next change in common aperture width, not a promise that
   the ball is at the right height to cross. */
unsigned mz_window(unsigned clock,bool *open)
{
    const unsigned first=DELAY+WIDE*OPEN_STEP;
    const unsigned start=first+STAGGER,end=MZ_PERIOD-first+1;
    clock%=MZ_PERIOD;
    *open=clock>=start && clock<end;
    return *open?end-clock:clock<start?start-clock:start+MZ_PERIOD-clock;
}

static mz_point_t along(mz_point_t a,mz_point_t d,int y)
{
    return (mz_point_t){a.x+(d.x-a.x)*y/d.y,y};
}

mz_beam_t mz_beam(unsigned index,unsigned clock,bool relay)
{
    mz_point_t a,d;
    int center,half;
    if (index<MZ_SCANS) {
        /* Two skew rails, opposite travel. The cuts move along the light
           while the emitters themselves slide across the upper/lower rails. */
        int t=ramp(clock+(index?3000:1600));
        a=(mz_point_t){index?slide(190,167,t):slide(25,52,t),0};
        d=(mz_point_t){index?slide(48,73,t):slide(232,174,t),MZ_H*MZ_UNIT};
        center=index?slide(224,71,ramp(clock)):slide(65,220,ramp(clock));
        half=35*MZ_UNIT;
    } else if (index<MZ_SWEEPER) {
        bool far=index==MZ_SCANS+1;
        int t=ramp(clock+(far?MZ_PERIOD-1700:1200));
        int aperture=ramp(clock+MZ_PERIOD-(far?STAGGER:0u));
        a=(mz_point_t){far?slide(282,316,t):slide(208,246,t),0};
        d=far?(mz_point_t){MZ_W*MZ_UNIT,slide(144,233,t)}
             :(mz_point_t){slide(400,348,t),MZ_H*MZ_UNIT};
        center=far?slide(130,44,aperture):slide(158,84,aperture);
        half=relay && aperture>DELAY?(aperture-DELAY)*MZ_UNIT/OPEN_STEP:0;
        int max=(far?34:39)*MZ_UNIT;
        if (half>max) half=max;
        if (center+half>d.y) center=d.y-half;
    } else {
        /* The return sweep closes the space below a team that moves right
           too early. Both checkpoints stay clear for the entire cycle. */
        int t=ramp(clock+3600);
        a=(mz_point_t){slide(105,175,t),MZ_H*MZ_UNIT};
        d=(mz_point_t){MZ_W*MZ_UNIT,slide(48,145,t)};
        return (mz_beam_t){a,a,a,d};
    }
    return (mz_beam_t){a,along(a,d,center-half),along(a,d,center+half),d};
}

void mz_recenter(mz_state_t *m)
{
    m->horizontal=m->vertical=0;
    if (m->phase==MZ_MOVING || m->phase==MZ_CENTER) {
        m->phase=MZ_CENTER;
        m->hold=0;
    }
}

static void checkpoint(mz_state_t *m)
{
    const mz_course_t *course=mz_course(m->map);
    mz_pad_t pad=m->relay?course->relay:course->start;
    m->x=pad.x*MZ_UNIT;
    m->y=pad.y*MZ_UNIT;
    m->phase=MZ_CENTER;
    m->hit=MZ_NONE;
    m->hold=0;
}

void mz_start(mz_state_t *m,uint32_t seed,bool practice,unsigned map)
{
    *m=(mz_state_t){.practice=practice,.clock=(uint16_t)((seed%5)*100),
                    .map=(uint8_t)(map<MZ_MAPS?map:MZ_CROSS)};
    checkpoint(m);
}

static int speed(int degrees)
{
    int a=abs(degrees);
    if (a<=MZ_DEAD) return 0;
    if (a>MZ_LIMIT) a=MZ_LIMIT;
    /* 10 units/ms = 100 px/s. No residual motion inside the dead zone. */
    return (degrees<0?-1:1)*((a-MZ_DEAD)*10+8)/(MZ_LIMIT-MZ_DEAD);
}

/* A live segment is a capsule with round tips. Use the closest point on
   the finite segment. Squared cross products need 64 bits in board units. */
static bool touches(mz_point_t a,mz_point_t b,int x,int y)
{
    const int r=(MZ_R+MZ_BEAM_R)*MZ_UNIT;
    if ((x+r<a.x && x+r<b.x) || (x-r>a.x && x-r>b.x) ||
        (y+r<a.y && y+r<b.y) || (y-r>a.y && y-r>b.y)) return false;
    int64_t dx=b.x-a.x,dy=b.y-a.y,px=x-a.x,py=y-a.y;
    int64_t dot=px*dx+py*dy,len=dx*dx+dy*dy;
    if (dot<=0) return px*px+py*py<=r*r;
    if (dot>=len) {
        px-=dx; py-=dy;
        return px*px+py*py<=r*r;
    }
    int64_t cross=px*dy-py*dx;
    return cross*cross<=len*r*r;
}

mz_hit_t mz_contact(const mz_state_t *m)
{
    int x=m->x,y=m->y;
    if (x<=MZ_R*MZ_UNIT || x>=(MZ_W-MZ_R)*MZ_UNIT ||
        y<=MZ_R*MZ_UNIT || y>=(MZ_H-MZ_R)*MZ_UNIT) return MZ_FRAME;
    unsigned count=mz_course(m->map)->beams;
    for (unsigned i=0;i<count;i++) {
        mz_beam_t b=mz_obstacle(m,i);
        if (touches(b.a,b.b,x,y) || touches(b.c,b.d,x,y))
            return m->map==MZ_CROSS && i==MZ_SWEEPER?MZ_SWEEP:MZ_INFRARED;
    }
    return MZ_NONE;
}

static bool inside_ring(const mz_state_t *m)
{
    const mz_course_t *course=mz_course(m->map);
    mz_pad_t goal=m->relay?course->end:course->relay;
    int dx=m->x-goal.x*MZ_UNIT;
    int dy=m->y-goal.y*MZ_UNIT;
    int reach=(MZ_RING-MZ_R)*MZ_UNIT;
    return abs(dx)<=reach && abs(dy)<=reach && dx*dx+dy*dy<=reach*reach;
}

mz_hit_t mz_tick(mz_state_t *m,uint32_t ms)
{
    int vx=speed(m->horizontal),vy=-speed(m->vertical);
    while (ms--) {
        if (m->phase==MZ_HIT) {
            if (++m->hold>=MZ_RETRY) checkpoint(m);
            continue;
        }
        if (m->phase==MZ_CENTER) {
            if (vx || vy) m->hold=0;
            else if (++m->hold>=MZ_HOLD) {
                m->phase=MZ_MOVING;
                m->hold=0;
            }
            continue;
        }
        if (m->phase!=MZ_MOVING) break;
        /* Sample relative motion every millisecond even on a long frame. */
        if (++m->clock>=mz_period(m->map)) m->clock=0;
        m->x=(uint16_t)(m->x+vx);
        m->y=(uint16_t)(m->y+vy);
        m->hit=(uint8_t)mz_contact(m);
        if (m->hit) {
            m->phase=MZ_HIT;
            m->hold=0;
            return (mz_hit_t)m->hit;
        }
        if (vx || vy || !inside_ring(m)) m->hold=0;
        else if (++m->hold>=MZ_HOLD) {
            m->hold=0;
            if (m->relay) m->phase=MZ_DOCKED;
            else if (m->map==MZ_ESCORT) m->clock=0;
            m->relay=true;
        }
    }
    return MZ_NONE;
}
