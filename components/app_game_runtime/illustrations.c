// SPDX-License-Identifier: Apache-2.0
#include "paint.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void spark(panel_t *p,int x,int y,int r,ink_t c)
{
    for(int d=-1;d<=1;d+=2) {
        tri(p,x+d*r,y,x,y-r/3,x,y+r/3,c);
        tri(p,x,y+d*r,x-r/3,y,x+r/3,y,c);
    }
}
void tick(panel_t *p,int x,int y,int r,ink_t c)
{
    int w=hi(3,r/3);
    line(p,x-r,y,x-r/3,y+r*2/3,w,c);
    line(p,x-r/3,y+r*2/3,x+r,y-r*2/3,w,c);
}
void chevron(panel_t *p,int x,int y,int d,int r,int w,ink_t c)
{
    line(p,x-d*r/2,y-r,x+d*r/2,y,w,c);
    line(p,x+d*r/2,y,x-d*r/2,y+r,w,c);
}
void bolt(panel_t *p,int x,int y,int r,ink_t c)
{
    tri(p,x+r/4,y-r,x-r*2/3,y+r/7,x+r/6,y+r/7,c);
    tri(p,x-r/4,y+r,x+r*2/3,y-r/7,x-r/6,y-r/7,c);
}
void screw(panel_t *p,int x,int y)
{
    disk(p,x,y,5,INK);
    disk(p,x,y-1,3,0x71808b);
    line(p,x-2,y+1,x+2,y-3,1,COAL);
}
void slits(panel_t *p,int x,int y,int n,int h,ink_t c)
{
    for(int i=0;i<n;i++) line(p,x+10*i,y+h,x+10*i+7,y,5,c);
}

static void orbit(panel_t *p,int x,int y,int radius,int speed)
{
    for(int i=0;i<72;i++) {
        float a=i*.0872665f;
        int b=(i+(int)(p->now/70)*speed+7200)%24;
        int r=radius+(i%6?3:8);
        ink_t c=b<6?p->accent:p->line;
        line(p,x+(int)(cosf(a)*radius),y+(int)(sinf(a)*radius),
             x+(int)(cosf(a)*r),y+(int)(sinf(a)*r),i%6?1:3,c);
    }
}

/* A pair of floating repair droids. Mirror positioning, not the lettering. */
void robot(panel_t *p,int x,int y,bool mirror,bool happy)
{
    int d=mirror?-1:1;
    ink_t a=p->accent, hiC=mix(a,IVORY,122), low=p->shade;
    int bob=(int)(4*sinf(p->now*.0037f+mirror));
    glow(p,x,y,155,a,31);
    orbit(p,x,y+1,103,d);
    for(int i=-1;i<=1;i+=2) {
        int end=x+i*119;
        ink_t trace=mix(p->line,a,56);
        line(p,end,y+3,end+i*28,y+3,2,trace);
        line(p,end+i*28,y+3,end+i*50,y-19,2,trace);
        line(p,end+i*50,y-19,end+i*91,y-19,2,trace);
        disk(p,end+i*91,y-19,4,a);
        disk(p,end+i*91,y-19,2,INK);
        line(p,end+i*23,y+21,end+i*48,y+21,2,trace);
        line(p,end+i*48,y+21,end+i*68,y+41,2,trace);
        line(p,end+i*68,y+41,end+i*91,y+41,2,trace);
        for(int k=0;k<3;k++) block(p,end+i*(71+8*k)-2,y+33,4,4,trace);
    }
    ellipse(p,x,y+103,71-bob,6,0x080e15);
    ellipse(p,x,y+101,36-bob,3,mix(INK,a,72));
    spark(p,x-128*d,y-54-bob,10,hiC);
    spark(p,x+138*d,y+56+bob,9,IVORY);
    spark(p,x+d*109,y-74+bob,6,a);
    spark(p,x-d*98,y+81-bob,5,a);
    y+=bob;
    /* A flexible aerial and an illuminated cap. */
    int ax=x-d*37;
    line(p,ax,y-51,ax-d*15,y-83,9,INK);
    line(p,ax,y-51,ax-d*15,y-83,4,0x8e9cb1);
    glow(p,ax-d*15,y-83,24,a,90);
    disk(p,ax-d*15,y-83,11,INK);
    disk(p,ax-d*15,y-83,8,low);
    disk(p,ax-d*15,y-85,6,a);
    disk(p,ax-d*17,y-87,2,IVORY);
    /* Thrusters, articulated grips and chassis. */
    for (int i=-1;i<=1;i+=2) {
        int h=x+i*27;
        box(p,h-13,y+64,27,20,6,INK);
        box(p,h-9,y+70,19,9,3,0x515c70);
        line(p,h-5,y+82,h+5,y+82,3,a);
        glow(p,h,y+87,13,a,80);
        line(p,x+i*40,y+44,x+i*61,y+50,20,INK);
        line(p,x+i*40,y+44,x+i*61,y+50,12,0x5b6777);
        int hand=x+i*68, lift=i==d?0:10;
        rim(p,hand-14,y+30+lift,30,33,12,4,INK,low);
        box(p,hand-10,y+33+lift,22,20,8,a);
        line(p,hand-4,y+36+lift,hand+3,y+36+lift,3,hiC);
        line(p,hand-8,y+51+lift,hand+8,y+51+lift,3,INK);
    }
    rim(p,x-48,y+17,96,57,15,5,INK,low);
    box(p,x-42,y+24,84,39,9,a);
    rim(p,x-26,y+31,52,29,8,3,INK,0x263543);
    if(!mirror) bolt(p,x,y+45,11,LEMON);
    else for(int n=-1;n<=1;n++) block(p,x+n*9-2,y+40-(n==0?3:0),5,n==0?17:11,MINT);
    /* Helmet casting, ear cups, recessed tinted glass. */
    for(int i=-1;i<=1;i+=2) {
        int ex=x+75*i;
        rim(p,ex-14,y-27,29,45,9,4,INK,0x596678);
        block(p,ex-6,y-21,12,26,0x364153);
        line(p,ex,y-17,ex,y-4,5,a);
    }
    rim(p,x-76,y-62,152,99,30,5,INK,low);
    box(p,x-71,y-57,142,83,25,a);
    box(p,x-64,y-56,128,42,20,hiC);
    box(p,x-68,y-50,136,73,20,a);
    for(int i=-1;i<=1;i+=2) screw(p,x+i*59,y+19);
    slits(p,x-14,y-55,3,7,low);
    int cx=x+5*d,cy=y-11;
    rim(p,cx-61,cy-31,122,64,21,3,hiC,INK);
    box(p,cx-57,cy-27,114,54,17,0x152739);
    box(p,cx-55,cy-19,110,45,14,0x09131e);
    for(int k=-3;k<5;k++) { block(p,cx-47,cy+k*5,94,1,0x112030); }
    line(p,cx-46,cy-20,cx-23,cy-20,3,0x455568);
    for(int i=-1;i<=1;i+=2) {
        int ex=cx+24*i+d*4;
        ink_t eye=mirror?0x88fff0:0xffdf8c;
        glow(p,ex,cy,21,a,64);
        if(happy || (p->now+mirror*370)%3700<130) {
            line(p,ex-8,cy+2,ex,cy-6,5,eye);
            line(p,ex,cy-6,ex+8,cy+2,5,eye);
        } else {
            box(p,ex-6,cy-12,13,24,6,eye);
            box(p,ex-3,cy-10,6,7,3,IVORY);
        }
        line(p,ex-5,cy+16,ex+4,cy+16,3,mirror?0x36a9b8:0xe96547);
    }
    line(p,cx-6,cy+8,cx,cy+12,3,IVORY);
    line(p,cx,cy+12,cx+6,cy+8,3,IVORY);
}

void core(panel_t *p,int x,int y,ink_t c)
{
    glow(p,x,y,160,c,50);
    orbit(p,x,y,99,1);
    disk(p,x,y,91,INK);
    disk(p,x,y,87,0x53616d);
    disk(p,x,y,82,0x1d2936);
    for (int i=0;i<8;i++) {
        float a=i*.7853982f;
        screw(p,x+(int)(74*cosf(a)),y+(int)(74*sinf(a)));
    }
    int pulse=(int)(sinf(p->now*.007f)*4);
    disk(p,x,y,66,INK);
    disk(p,x,y,60,c);
    disk(p,x,y,55,mix(INK,c,100));
    disk(p,x,y,44+pulse,c);
    glow(p,x,y,90,c,130);
    disk(p,x,y,38+pulse,mix(c,IVORY,90));
    bolt(p,x,y,29,INK);
    for(int i=-1;i<=1;i+=2) {
        for(int j=0;j<3;j++) chevron(p,x+i*(131+j*19),y,-i,10,5,mix(c,INK,j*70));
    }
}
/* Rasterize each cable in one pass. Its outer end stays in the socket. */
static void socket_end(panel_t *p,int x,int y,int width)
{
    rim(p,x-width/2-2,y-width/2-4,width+4,width+8,4,2,INK,0x8b98a2);
    block(p,x-width/2,y-width/2,width,3,0xcbd5d7);
    block(p,x-width/2,y+width/3,width,4,0x596274);
}

void wire(panel_t *p,int x,int y,int w,int sag,int width,ink_t c)
{
    cable(p,x,y,w,sag,width,c,0,0);
}

void cable(panel_t *p,int x,int y,int w,int sag,int width,ink_t c,int gap,int spring)
{
    int r=width/2;
    ink_t edge=c==BLACK_WIRE?0xa5adbc:mix(INK,c,132);
    ink_t high=c==BLACK_WIRE?0x555969:mix(c,WHITE,135);
    ink_t low=mix(c,INK,70);
    int span=gap?(w-gap)/2:w;
    if(span<1) return;
    for(int half=0;half<(gap?2:1);half++) {
        int dir=half?-1:1, start=half?x+w:x;
        int lift=gap?(half?1:-1)*spring:0;
        for(int i=0;i<=span;i++) {
            int xx=start+dir*i;
            int yy=y+(4*sag*i*(span-i)+lift*i*i)/(span*span);
            block(p,xx,yy-r-2,1,width+6,INK);
            block(p,xx,yy-r-1,1,width+2,edge);
            block(p,xx,yy-r,1,width,c);
            block(p,xx,yy-r+hi(1,width/6),1,hi(1,width/6),high);
            block(p,xx,yy+r-hi(1,width/6)+1,1,hi(1,width/6),low);
        }
        if(gap) {
            int xx=start+dir*span, yy=y+lift;
            int tip=lo(width, gap/2-3);
            disk(p,xx,yy,r+1,edge);
            disk(p,xx,yy,r,c);
            disk(p,xx+dir*2,yy,r-1,0x502c1e);
            for(int k=-1;k<=1;k++) {
                int dy=k*hi(1,width/5);
                line(p,xx+dir*2,yy+dy,xx+dir*(tip-abs(k)*2),yy+dy*2,2,k?0xf29842:0xffdf8e);
            }
        }
    }
    socket_end(p,x,y,width);
    socket_end(p,x+w,y,width);
}

void book(panel_t *p,int x,int y)
{
    for(int i=-1;i<=1;i+=2) {
        int xx=x+32*i;
        rim(p,xx-34,y-38,68,88,9,4,INK,TEAL);
        rim(p,xx-30,y-44,60,84,7,3,0x137580,0xb7ebe3);
        box(p,xx-26,y-40,52,73,4,IVORY);
        block(p,xx-17,y-27,31,5,TEAL);
        for(int j=0;j<3;j++) block(p,xx-17,y-14+j*8,34-j*4,3,0x709ca0);
        if(i>0) { disk(p,xx+10,y+19,15,TEAL);tick(p,xx+10,y+19,8,WHITE); }
    }
    block(p,x-2,y-35,4,74,TEAL);
}

static void digit(panel_t *p,int x,int y,int width,int n,ink_t c)
{
    static const uint8_t bits[]={63,6,91,79,102,109,125,7,127,111};
    int t=hi(3,width/5),h=width-1;
    for(int i=0;i<7;i++) {
        int hor=i==0||i==3||i==6;
        int xx=(i==1||i==2)?x+width:x, yy=y+((i==3)?2:(i==2||i==4||i==6)?1:0)*h;
        int pad=t/2+2;
        ink_t ink=(bits[n]&(1<<i))?c:mix(COAL,c,30);
        if(hor) box(p,xx+pad-1,yy-t/2,width-2*pad+3,t,2,ink);
        else box(p,xx-t/2,yy+pad-1,t,h-2*pad+3,2,ink);
    }
}
/* Judge by the shown tenths, so 00:30.0 is already red. */
ink_t timer_ink(uint32_t ms)
{
    return (ms+99)/100*100<=SD_TIMER_LATE_MS?SD_TIMER_LATE:SD_TIMER_CALM;
}
void timer_mmss(panel_t *p,int x,int y,uint32_t ms,int w,ink_t c)
{
    unsigned tenths=(ms+99)/100;
    unsigned sec=tenths/10;
    int gap=w+hi(7,w/3);
    int digits[]={(int)sec/600%10,(int)sec/60%10,(int)sec/10%6,(int)sec%10};
    for(int i=0;i<4;i++) digit(p,x+i*gap+(i>1?w/2:0),y,w,digits[i],c);
    int dots=x+gap+(gap+w+w/2)/2;
    disk(p,dots,y+w*2/3-2,w/9+1,c);
    disk(p,dots,y+w*4/3-1,w/9+1,c);
}
void timer(panel_t *p,int x,int y,uint32_t ms,int w,ink_t c)
{
    timer_mmss(p,x,y,ms,w,c);
    unsigned tenths=(ms+99)/100;
    int gap=w+hi(7,w/3);
    int point=x+3*gap+w/2+w+8;
    disk(p,point,y+2*w-4,3,c);
    digit(p,point+8,y+2*(w-15),15,(int)(tenths%10),c);
}
