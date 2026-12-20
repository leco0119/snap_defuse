// SPDX-License-Identifier: Apache-2.0
#include "include/maze.h"
#include <stdlib.h>

static const mz_course_t courses[MZ_MAPS]={
    [MZ_CROSS]={{MZ_START_X,MZ_START_Y},{MZ_RELAY_X,MZ_RELAY_Y},{MZ_END_X,MZ_END_Y},MZ_BEAMS},
    [MZ_PENDULUM]={{38,136},{210,136},{382,136},4},
    [MZ_SNAKE]={{42,188},{210,136},{378,84},4},
    [MZ_ROTOR]={{44,218},{210,136},{376,54},4},
    [MZ_SCISSORS]={{40,210},{210,136},{380,62},4},
    [MZ_ESCORT]={{52,218},{210,54},{368,218},4}
};

const mz_course_t *mz_course(unsigned map)
{
    return &courses[map<MZ_MAPS?map:MZ_CROSS];
}

static mz_beam_t solid(mz_point_t a,mz_point_t d)
{
    return (mz_beam_t){a,a,a,d};
}

/* The same integer interpolation runs in the collision sampler and both
   renderers. One turn per 8 seconds, a quarter wave in 32 short chords. */
static int sine(unsigned clock)
{
    static const int16_t wave[]={
        0,491,980,1467,1951,2430,2903,3369,3827,4276,4714,
        5141,5556,5957,6344,6716,7071,7410,7730,8032,8315,8577,
        8819,9040,9239,9415,9569,9700,9808,9892,9952,9988,10000
    };
    unsigned q=clock%MZ_PERIOD;
    int sign=q<4000?1:-1;
    q%=4000;
    if(q>2000) q=4000-q;
    unsigned at=q*32,i=at/2000;
    if(i==32) return sign*wave[i];
    return sign*(wave[i]+(wave[i+1]-wave[i])*(int)(at%2000)/2000);
}

static mz_beam_t pendulum(unsigned index,unsigned clock)
{
    /* Opposed pivots alternately spread and overlap. Pass below the first
       tip and climb in the opening before the second tip swings back. */
    bool lower=index&1;
    int x=(int[]){100,151,269,320}[index]*MZ_UNIT;
    int y=lower?MZ_H*MZ_UNIT:0;
    int swing=sine(2*clock+2000+(index>=2?4000:0));
    int dx=32*swing/100;
    int len=158*MZ_UNIT-dx*dx/(316*MZ_UNIT);
    return solid((mz_point_t){x,y},(mz_point_t){x+(lower?dx:-dx),y+(lower?-len:len)});
}

static mz_beam_t snake(unsigned index,unsigned clock)
{
    int x=(int[]){90,164,256,330}[index]*MZ_UNIT;
    int center=((index&1)?188:84)*MZ_UNIT+25*sine(2*clock+index*2000)/100;
    int gap=39*MZ_UNIT;
    return (mz_beam_t){{x,0},{x,center-gap},{x,center+gap},{x,MZ_H*MZ_UNIT}};
}

static mz_beam_t rotor(unsigned index,unsigned clock)
{
    /* The copper ring is the safe hub. Both halves rotate continuously. */
    unsigned angle=clock+index*2000;
    int dx=sine(angle+2000),dy=sine(angle);
    int x=courses[MZ_ROTOR].relay.x*MZ_UNIT,y=courses[MZ_ROTOR].relay.y*MZ_UNIT;
    return solid((mz_point_t){x+dx*42/100,y+dy*42/100},
                 (mz_point_t){x+dx*130/100,y+dy*130/100});
}

static mz_point_t at_height(mz_point_t a,mz_point_t d,int y)
{
    return (mz_point_t){a.x+(d.x-a.x)*y/(MZ_H*MZ_UNIT),y};
}

static mz_beam_t scissors(unsigned index,unsigned clock)
{
    /* Each pair closes completely. The second pair opens half a cycle later. */
    bool far=index>=2;
    int pivot=(far?299:121)*MZ_UNIT,side=(index&1)?1:-1;
    int lift=sine(2*clock+(far?4000:0));
    int excursion=40*MZ_UNIT+24*lift/100;
    mz_point_t a={pivot+side*38*MZ_UNIT,0},d={pivot-side*excursion,MZ_H*MZ_UNIT};
    int half=(lift+3000)*48/100;
    if(half<=0) return solid(a,d);
    if(half>44*MZ_UNIT) half=44*MZ_UNIT;
    int y=(far?172:100)*MZ_UNIT;
    return (mz_beam_t){a,at_height(a,d,y-half),at_height(a,d,y+half),d};
}

mz_point_t mz_escort_center(const mz_state_t *m)
{
    const mz_course_t *course=&courses[MZ_ESCORT];
    mz_pad_t from=m->relay?course->relay:course->start,to=m->relay?course->end:course->relay;
    /* Start halfway through the stop at the pad. Both stops last 1.5 s. */
    int t=m->clock>MZ_ESCORT_PERIOD/2?MZ_ESCORT_PERIOD-m->clock:m->clock;
    t-=MZ_ESCORT_PAUSE;
    if(t<0) t=0;
    if(t>MZ_ESCORT_TRAVEL) t=MZ_ESCORT_TRAVEL;
    return (mz_point_t){from.x*MZ_UNIT+(to.x-from.x)*MZ_UNIT*t/MZ_ESCORT_TRAVEL,
                        from.y*MZ_UNIT+(to.y-from.y)*MZ_UNIT*t/MZ_ESCORT_TRAVEL};
}

static mz_beam_t escort(unsigned index,const mz_state_t *m)
{
    mz_point_t mid=mz_escort_center(m);
    bool vertical=index<2;
    int k=(vertical?mid.x:mid.y)+((index&1)?1:-1)*(vertical?48:46)*MZ_UNIT;
    /* Horizontal rails end before reaching the inactive dock. Leave a
       protected opening as the four rails sweep across either active pad. */
    int lo=vertical || !m->relay?0:106*MZ_UNIT;
    int hi=vertical?MZ_H*MZ_UNIT:(m->relay?MZ_W:314)*MZ_UNIT;
    mz_point_t a=vertical?(mz_point_t){k,lo}:(mz_point_t){lo,k};
    mz_point_t d=vertical?(mz_point_t){k,hi}:(mz_point_t){hi,k};
    const mz_course_t *c=&courses[MZ_ESCORT];
    /* Keep the original 68 px opening through the full 32 px guard.
       Beyond it, the two tips meet over 14 px of travel (about 260 ms).
       At rest all four rails are solid. The return trip mirrors this. */
    enum { FULL_GAP_AT=32*MZ_UNIT, CLOSED_AT=46*MZ_UNIT, HALF_GAP=34*MZ_UNIT };
    mz_pad_t pad=m->relay?c->end:c->start;
    int distance=abs(k-(vertical?pad.x:pad.y)*MZ_UNIT);
    if(distance>=CLOSED_AT) {
        pad=c->relay;
        distance=abs(k-(vertical?pad.x:pad.y)*MZ_UNIT);
    }
    if(distance>=CLOSED_AT) return solid(a,d);
    int half=distance<=FULL_GAP_AT?HALF_GAP:HALF_GAP*(CLOSED_AT-distance)/(CLOSED_AT-FULL_GAP_AT);
    int center=(vertical?pad.y:pad.x)*MZ_UNIT;
    int l=center-half,h=center+half;
    mz_point_t b=vertical?(mz_point_t){k,l}:(mz_point_t){l,k};
    mz_point_t e=vertical?(mz_point_t){k,h}:(mz_point_t){h,k};
    return (mz_beam_t){a,b,e,d};
}

mz_beam_t mz_obstacle(const mz_state_t *m,unsigned index)
{
    switch(m->map) {
        case MZ_PENDULUM:return pendulum(index,m->clock);
        case MZ_SNAKE:return snake(index,m->clock);
        case MZ_ROTOR:return rotor(index,m->clock);
        case MZ_SCISSORS:return scissors(index,m->clock);
        case MZ_ESCORT:return escort(index,m);
        default:return mz_beam(index,m->clock,m->relay);
    }
}
