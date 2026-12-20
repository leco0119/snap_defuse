// SPDX-License-Identifier: Apache-2.0
#include "sync_view.h"
#include <stdio.h>
#include <stdlib.h>

/* The field grid separates the left thumb's rail from the right thumb's
   button. Both boards use the same scale and orientation. */
enum { FIELD_X=108, FIELD_Y=205, EXPERT_X=43, EXPERT_Y=135, PX=2, SPAN=SL_MAX*PX,
       VERTICAL=57, HORIZONTAL=391, V_RADIUS=31, H_RADIUS=32,
       FIELD_LEFT=332, EXPERT_LEFT=279, KEY_RIGHT=450 };
_Static_assert(VERTICAL+V_RADIUS < FIELD_X-12, "field rail must clear the grid");
_Static_assert(FIELD_X+SPAN+12 < FIELD_LEFT, "field button must clear the grid");
_Static_assert(EXPERT_X+SPAN+16 < EXPERT_LEFT, "expert button must clear the rail");

static int key_left(bool field) { return field?FIELD_LEFT:EXPERT_LEFT; }

static bool rail(bool field,int x,int y)
{
    return field ? abs(x-VERTICAL)<=V_RADIUS && y>=FIELD_Y-12 && y<=FIELD_Y+SPAN+12
                 : abs(y-HORIZONTAL)<=H_RADIUS && x>=EXPERT_X-16 && x<=EXPERT_X+SPAN+16;
}

static bool key(bool field,int x,int y)
{
    return x>=key_left(field) && x<=KEY_RIGHT && y>=309 && y<=407;
}

bool sl_gesture(sd_touch_t *t,const sd_state_t *s,bool field,bool press,bool release,int *op,uint8_t *value)
{
    bool slide=rail(field,t->start_x,t->start_y);
    if (!slide && !key(field,t->start_x,t->start_y)) return false;
    *op=-1;
    if (press) t->sync_epoch=s->sl.epoch;
    if (!sd_in_sync(s) || t->sync_epoch!=s->sl.epoch || s->note==SD_OVERLOAD ||
        t->down_focus!=s->focus) t->cancelled=true;
    if (t->cancelled || (!t->down && !release)) return true;
    if (slide) {
        int pos=field?t->y-FIELD_Y:t->x-EXPERT_X;
        *value=(uint8_t)lo(SL_MAX,hi(0,(pos+PX/2)/PX));
        /* Commit the last absolute value even if the replica is a frame behind. */
        if (release || *value!=(field?s->sl.y:s->sl.x)) *op=SD_AXIS;
    } else if (press) {
        *value=0;
        *op=SD_TRIGGER;
    }
    return true;
}

static bool expired(const sd_state_t *s)
{
    return s->sl.first && s->elapsed-s->sl.pressed_at>SL_WINDOW_MS;
}

bool sl_same_view(const sd_state_t *a,const sd_state_t *b)
{
    return a->sl.x==b->sl.x && a->sl.y==b->sl.y && a->sl.first==b->sl.first &&
           a->sl.delta_ms==b->sl.delta_ms && expired(a)==expired(b);
}

static void reticle(panel_t *p,int x,int y,ink_t c)
{
    disk(p,x,y,11,INK);
    disk(p,x,y,9,c);
    disk(p,x,y,7,0x092335);
    disk(p,x,y,3,WHITE);
    for (int i=-1;i<=1;i+=2) {
        line(p,x+7*i,y,x+13*i,y,2,WHITE);
        line(p,x,y+7*i,x,y+13*i,2,WHITE);
    }
}

static void brackets(panel_t *p,int x,int y,int w,int h,int size,ink_t c)
{
    for (int i=0;i<4;i++) {
        int a=i&1?x+w:x,b=i&2?y+h:y;
        line(p,a,b,a+(i&1?-size:size),b,3,c);
        line(p,a,b,a,b+(i&2?-size:size),3,c);
    }
}

void sl_thumbnail(panel_t *p,int x,int y)
{
    rim(p,x-70,y-43,140,86,10,2,p->line,0x071622);
    for (int i=-2;i<=2;i++) block(p,x+i*20,y-37,1,74,0x224052);
    for (int i=-1;i<=1;i++) block(p,x-63,y+i*20,126,1,0x224052);
    for (int i=-1;i<=1;i++) {
        int a=x+i*39,b=y+(i? -37:-8);
        rim(p,a-7,b,15,45,3,1,SD_DANGER,0x672738);
        for(int j=0;j<4;j++) line(p,a-4,b+11+j*9,a+4,b+4+j*9,2,0xaf3949);
    }
    brackets(p,x+11,y-32,19,20,6,GREEN);
    reticle(p,x-23,y+17,CYAN);
}

static void hazard(panel_t *p,sl_box_t b)
{
    int x=FIELD_X+PX*b.left,y=FIELD_Y+PX*b.top,w=PX*(b.right-b.left),h=PX*(b.bottom-b.top);
    rim(p,x,y,w+1,h+1,3,2,SD_DANGER,0x4a1c2a);
    /* Stripe endpoints clipped to the bar, including transposed layouts. */
    for (int d=10;d<w+h-5;d+=10) {
        int a=hi(3,d-h+3),z=lo(w-3,d-3);
        if (a<z) line(p,x+a,y+d-a,x+z,y+d-z,2,0x862e40);
    }
    int cx=x+w/2,cy=y+h/2;
    disk(p,cx,cy,10,0x39121f);
    tri(p,cx,cy-9,cx+8,cy+6,cx-8,cy+6,SD_DANGER);
    block(p,cx-1,cy-4,3,6,INK);
    disk(p,cx,cy+4,1,INK);
}

static void grid(panel_t *p,const sl_state_t *t,const sl_deal_t *q,bool hit,bool done)
{
    int gx=p->agent?FIELD_X:EXPERT_X,gy=p->agent?FIELD_Y:EXPERT_Y;
    int x=gx+PX*t->x,y=gy+PX*t->y;
    rim(p,gx-12,gy-12,SPAN+25,SPAN+25,12,2,hit?SD_DANGER:p->line,0x071520);
    for (int i=0;i<=10;i++) {
        ink_t c=i%5?0x193444:0x315267;
        int d=i*SPAN/10;
        block(p,gx+d,gy,1,SPAN+1,c);
        block(p,gx,gy+d,SPAN+1,1,c);
        if (!(i%2)) for (int j=0;j<=10;j+=2) disk(p,gx+d,gy+j*SPAN/10,1,0x537184);
    }
    if (p->agent) {
        for (int i=0;i<SL_HAZARDS;i++) hazard(p,q->hazard[i]);
    } else {
        sl_box_t b=q->goal;
        int a=gx+PX*b.left,d=gy+PX*b.top,w=PX*(b.right-b.left),h=PX*(b.bottom-b.top);
        glow(p,a+w/2,d+h/2,32,GREEN,68);
        rim(p,a,d,w+1,h+1,2,1,0x57b976,0x17533b);
        brackets(p,a,d,w,h,8,GREEN);
        disk(p,a+w/2,d+h/2,3,GREEN);
    }
    for (int i=0;i<SPAN;i+=7) {
        block(p,gx+i,y,3,1,0x60a6bc);
        block(p,x,gy+i,1,3,0x60a6bc);
    }
    reticle(p,x,y,done?GREEN:hit?SD_DANGER:CYAN);
}

static void fader(panel_t *p,int value,bool active)
{
    bool v=p->agent;
    int x=v?VERTICAL:EXPERT_X,y=v?FIELD_Y:HORIZONTAL,d=PX*value;
    ink_t c=active?p->accent:GRAY;
    box(p,x-(v?27:10),y-(v?10:27),v?55:221,v?221:55,12,p->panel);
    for (int i=0;i<=20;i++) {
        int step=i*10,n=i%5?3:7;
        if (v) block(p,x-11-n,y+step,n,2,i%5?p->soft:IVORY);
        else block(p,x+step,y-11-n,2,n,i%5?p->soft:IVORY);
    }
    box(p,x-4,y-4,v?9:SPAN+9,v?SPAN+9:9,4,INK);
    box(p,x-2,y-2,v?5:d+5,v?d+5:5,2,c);
    if (v) y+=d; else x+=d;
    rim(p,x-(v?22:13),y-(v?13:22),v?45:27,v?27:45,6,2,INK,c);
    for (int i=-1;i<=1;i++) {
        if (v) block(p,x-9,y+4*i-1,19,2,p->shade);
        else block(p,x+4*i-1,y-9,2,19,p->shade);
    }
}

void sl_console(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sl_state_t *t=&s->sl;
    sl_deal_t q=sl_deal(s->seed);
    bool field=p->agent,done=sd_done(s,MOD_SYNC),hit=s->note==SD_OVERLOAD || s->phase==SD_RESULT;
    bool active=sd_in_sync(s) && !hit && !v->lost;
    bool mine=t->first==(field?SL_FIELD:SL_EXPERT);
    bool ready=!field && sl_contains(q.goal,t->x,t->y);
    int left=key_left(field),w=KEY_RIGHT-left,x=left+w/2;
    char text[80];
    if (field) {
        if (!done && s->phase==SD_PLAY) {
            box(p,29,141,108,49,10,p->panel);
            chevron(p,48,166,-1,7,3,p->accent);
            label(p,66,166,18,WHITE,"返回");
        }
        center(p,240,166,22,IVORY,"双轴同步锁");
        right(p,440,166,18,done?GREEN:SD_DANGER,done?"已完成":"避开红区");
    } else {
        ink_t c=ready?GREEN:MINT;
        center(p,x,146,18,c,done?"已完成":ready?"已对准":"对准绿框");
        center(p,x,171,15,p->soft,done?"双轴已锁定":ready?"一起倒数三二一":"听现场端指路");
    }
    grid(p,t,&q,hit,done);
    fader(p,field?t->y:t->x,active);
    rim(p,left,194,w,103,12,2,p->line,p->panel);
    center(p,x,219,18,p->soft,field?"纵轴  Y":"横轴  X");
    snprintf(text,sizeof text,"%u",field?t->y:t->x);
    center(p,x,261,40,p->accent,text);
    bool down=active && v->touch->down && !v->touch->cancelled &&
              key(field,v->touch->start_x,v->touch->start_y);
    int top=down?315:309;
    ink_t cap=done?GREEN:!active?GRAY:mine && !expired(s)?IVORY:p->accent;
    box(p,left,310,w,99,14,INK);
    box(p,left,314,w,92,13,done?0x387f50:active?p->shade:0x3b4756);
    rim(p,left,top,w,89,13,2,mix(cap,WHITE,86),cap);
    bolt(p,x,top+24,12,INK);
    center(p,x,top+60,22,INK,done?"完成":mine&&!expired(s)?"已按":"同步");
    if (v->lost || s->note==SD_EARLY) return;
    const char *hint=field?"拖动纵轴避开红区，听口令按同步":"拖动横轴对准绿框，倒数三二一按同步";
    ink_t color=p->soft;
    if (done || s->note==SD_LATE) {
        snprintf(text,sizeof text,done?"同步成功   ·   相差 %u 毫秒":"相差 %u 毫秒，超过 650 毫秒，重试",
                 (unsigned)t->delta_ms);
        hint=text;
        color=done?GREEN:LEMON;
    } else if (hit) {
        hint="碰到红区  ·  失误 +1，松开后再拖动";
        color=SD_DANGER;
    } else if (!active) hint="等待现场端打开双轴同步锁";
    else if (s->note==SD_OUTSIDE) { hint="未对准绿框，请专家确认位置后重试"; color=LEMON; }
    else if (mine) {
        hint=expired(s)?"已过 650 毫秒，重新倒数再按":"已按下，等待搭档同步";
        color=LEMON;
    }
    center(p,240,440,18,color,hint);
}
