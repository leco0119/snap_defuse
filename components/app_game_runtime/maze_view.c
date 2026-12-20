// SPDX-License-Identifier: Apache-2.0
#include "maze_view.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* One coordinate system and one lighting pass for the two devices. */
enum { X=30, Y=105, DECK=SD_MAZE_BASE, GRID=SD_MAZE_GRID, COPPER=SD_MAZE_RELAY };

static int px(int q) { return (q+MZ_UNIT/2)/MZ_UNIT; }

enum { LIGHT_STEPS=44, FLOOR565=((DECK>>8)&0xf800)|((DECK>>5)&0x7e0)|((DECK>>3)&31) };

/* Add red light directly in the native RGB565 buffer. The center has a
   narrow incandescent core. Only the inner two pixels are solid in play. */
static uint16_t illuminate(uint16_t base,int quarter)
{
    static const uint8_t hot[]={54,46,28,14,7,4,3,2,2,1,1,1};
    static const uint8_t red[]={31,31,31,31,31,31,31,31,30,27,24,21,
        18,16,14,12,11,10,9,8,7,6,6,5,5,4,4,4,3,3,3,2,2,2,2,2,1,1,1,1,1,1,1,1};
    _Static_assert(sizeof red==LIGHT_STEPS,"beam falloff");
    int g=quarter<(int)sizeof hot?hot[quarter]:0;
    int r=(base>>11)+red[quarter];
    int b=(base&31)+(g/3+red[quarter]/6);
    g+=(base>>5)&63;
    return (uint16_t)((r>31?31:r)<<11 | (g>63?63:g)<<5 | (b>31?31:b));
}

/* Walk the longer axis. Only shade the narrow band alongside the beam,
   even for a long diagonal. Endpoints stay in subpixels until rasterized. */
static void laser(panel_t *p,mz_point_t a,mz_point_t b,const uint16_t *floor_light)
{
    bool steep=abs(b.y-a.y)>abs(b.x-a.x);
    int u=steep?a.y:a.x,v=steep?a.x:a.y;
    int end=steep?b.y:b.x,to=steep?b.x:b.y;
    if(end<u) { int tmp=u; u=end; end=tmp; tmp=v; v=to; to=tmp; }
    int du=end-u,dv=to-v;
    if(!du) return;
    int scale=(int)(1024.f*du/sqrtf((float)du*du+(float)dv*dv));
    int limit=steep?MZ_W:MZ_H;
    int stride=steep?1:p->pitch;
    for(int i=px(u);i<=px(end);i++) {
        int at=v+(i*MZ_UNIT-u)*dv/du;
        int first=hi(0,px(at)-16),last=lo(limit,px(at)+16);
        uint16_t *pixel=p->fb+(Y+(steep?i:first))*p->pitch+X+(steep?first:i);
        int distance=(first*MZ_UNIT-at)*scale;
        for(int j=first;j<=last;j++,pixel+=stride,distance+=MZ_UNIT*scale) {
            unsigned q=(unsigned)abs(distance)/(256*MZ_UNIT);
            if(q>=LIGHT_STEPS) continue;
            uint16_t base=*pixel;
            *pixel=base==FLOOR565?floor_light[q]:illuminate(base,(int)q);
        }
    }
}

static void optics(panel_t *p,mz_point_t pt,bool mount)
{
    int x=X+px(pt.x),y=Y+px(pt.y);
    if(mount) {
        bool edge=!pt.x || pt.x==MZ_W*MZ_UNIT;
        int w=edge?6:11,h=edge?11:6;
        rim(p,x-w,y-h,2*w+1,2*h+1,4,1,SD_MAZE_STEEL,INK);
        box(p,x-w+2,y-h+2,2*w-3,2*h-3,3,SD_MAZE_STRIPE);
    }
    glow(p,x,y,mount?19:14,SD_MAZE_RED,mount?150:112);
    if(mount) {
        block(p,x-6,y,13,1,SD_DANGER);
        block(p,x,y-6,1,13,SD_DANGER);
    }
    disk(p,x,y,mount?4:3,SD_MAZE_RED);
    disk(p,x,y,2,IVORY);
}

static void sweep(panel_t *p,mz_point_t a,mz_point_t b,unsigned phase,const uint16_t *floor_light)
{
    laser(p,a,b,floor_light);
    int x=X+px(a.x+(b.x-a.x)*(int)phase/1000);
    int y=Y+px(a.y+(b.y-a.y)*(int)phase/1000);
    glow(p,x,y,12,SD_MAZE_RED,104);
    disk(p,x,y,1,WHITE);
}

static void chamber(panel_t *p)
{
    rim(p,X-7,Y-6,MZ_W+14,MZ_H+12,8,2,SD_MAZE_STEEL,SD_WELL);
    block(p,X,Y,MZ_W,MZ_H,DECK);
    /* Steel floor tiles, recessed routing channels and survey marks.
       They stay much dimmer than any live part of the scanner. */
    for(int x=X+18;x<X+MZ_W;x+=48) {
        block(p,x,Y,1,MZ_H,GRID);
        block(p,x+1,Y,1,MZ_H,SD_WELL);
    }
    for(int y=Y+16;y<Y+MZ_H;y+=48) {
        block(p,X,y,MZ_W,1,GRID);
        block(p,X,y+1,MZ_W,1,SD_WELL);
        for(int x=X+18;x<X+MZ_W;x+=48) {
            block(p,x-2,y,5,1,SD_MAZE_MARK);
            block(p,x,y-2,1,5,SD_MAZE_MARK);
            if(x+24<X+MZ_W && y+24<Y+MZ_H) block(p,x+24,y+24,1,1,SD_MAZE_MARK);
        }
    }
    for(int i=0;i<2;i++) {
        int a=i?X+MZ_W:X,b=i?Y+MZ_H:Y,d=i?-1:1;
        for(int j=0;j<3;j++) {
            int y=b+d*(31+6*j);
            line(p,a,y,a+54*d,y,1,SD_MAZE_MARK);
            line(p,a+54*d,y,a+82*d,y+28*d,1,SD_MAZE_MARK);
            line(p,a+82*d,y+28*d,a+112*d,y+28*d,1,SD_MAZE_MARK);
            disk(p,a+112*d,y+28*d,2,SD_MAZE_MARK);
        }
        for(int x=X+12;x<X+MZ_W-8;x+=12)
            block(p,x,b+(i?2:-4),2,3,SD_MAZE_STEEL);
        for(int y=Y+10;y<Y+MZ_H;y+=12)
            block(p,a+(i?2:-4),y,3,2,SD_MAZE_STEEL);
        block(p,X,b,MZ_W,1,SD_MAZE_RAIL);
        block(p,a,Y,1,MZ_H,SD_MAZE_RAIL);
        for(int k=0;k<2;k++) {
            int x=k?X+MZ_W:X;
            block(p,k?x-16:x,b-1,16,3,SD_DANGER);
            block(p,x-1,i?b-16:b,3,16,SD_DANGER);
        }
    }
}

static void socket_ring(panel_t *p,int x,int y,ink_t c,bool active)
{
    if(active) glow(p,x,y,44,c,100);
    disk(p,x,y,MZ_RING+3,INK);
    disk(p,x,y,MZ_RING,c);
    disk(p,x,y,MZ_RING-2,DECK);
    disk(p,x,y,MZ_RING-6,mix(DECK,c,active?72:36));
    disk(p,x,y,MZ_RING-9,SD_WELL);
}

static void socket_marks(panel_t *p,int x,int y,ink_t c,unsigned clock)
{
    for(int i=0;i<16;i++) {
        float a=6.2831853f*(i/16.f+clock/4000.f);
        int u=(int)lroundf(28*cosf(a)),v=(int)lroundf(28*sinf(a));
        if(i%4) disk(p,x+u,y+v,1,c);
        else line(p,x+u*3/4,y+v*3/4,x+u,y+v,3,c);
    }
}

/* A short burst originates at the actual point of arrest. Keep the center
   clear so the player can see which part of the beam touched the ball. */
static void sparks(panel_t *p,int x,int y,unsigned age)
{
    static const int8_t rays[][2]={{22,9},{7,17},{-12,21},{-17,4},
                                     {-23,-11},{-5,-19},{12,-22},{18,-5}};
    int t=lo(350,(int)age);
    glow(p,x,y,36,SD_MAZE_RED,188-t/4);
    for(unsigned i=0;i<sizeof rays/sizeof rays[0];i++) {
        int dx=rays[i][0],dy=rays[i][1],tail=52+t/8,tip=88+t/9;
        int u=x+dx*tip/100,v=y+dy*tip/100;
        if(u<X || u>=X+MZ_W || v<Y || v>=Y+MZ_H) continue;
        line(p,x+dx*tail/100,y+dy*tail/100,u,v,1,SD_DANGER);
        disk(p,u,v,1,i%2?SD_DANGER:LEMON);
    }
}

static void orb(panel_t *p,int x,int y,bool hit)
{
    ink_t c=hit?SD_DANGER:SD_FOCUS;
    glow(p,x,y,26,c,138);
    disk(p,x,y,MZ_R+2,INK);
    disk(p,x,y,MZ_R,WHITE);
    disk(p,x,y,MZ_R-1,c);
    disk(p,x+1,y+2,5,hit?SD_STRIKE_CORE:SD_OBJ_BLUE);
    disk(p,x,y,4,c);
    disk(p,x-2,y-3,3,WHITE);
}

void mz_thumbnail(panel_t *p,int x,int y)
{
    rim(p,x-67,y-40,134,80,9,2,p->line,DECK);
    for(int i=-1;i<=1;i++) {
        int u=x+32*i,d=i==-1?-1:1;
        int gap=y-12*i;
        line(p,u-20*d,y-34,u-6*d,gap-12,3,SD_MAZE_RED);
        line(p,u+6*d,gap+12,u+20*d,y+34,3,SD_MAZE_RED);
        for(int j=-1;j<=1;j+=2) {
            int tx=u+6*j*d,ty=gap+j*12;
            glow(p,tx,ty,13,SD_MAZE_RED,160);
            disk(p,tx,ty,2,WHITE);
        }
    }
    disk(p,x+48,y-19,10,MINT);
    disk(p,x+48,y-19,7,INK);
    bolt(p,x+48,y-19,6,MINT);
    orb(p,x-47,y+18,false);
}

static const char *const map_names[MZ_MAPS]={
    "01 交叉封锁","02 钟摆走廊","03 蛇形通道","04 旋转风车","05 剪刀陷阱","06 移动安全区"
};
static const char *const tips[MZ_MAPS][2]={
    {"对准两道缺口，穿到铜环停稳","向右上斜穿，在闪电标记处停稳"},
    {"先绕过上方钟摆，等两摆分开","从下往上穿过摆臂，靠右停稳"},
    {"先上后下，两人交替控制球","穿过上、下缺口，再靠右上停稳"},
    {"顺着风车转动，向中央铜环靠拢","从两束光之间出发，向右上移动"},
    {"等左侧双线张开，从上方穿过","等右侧双线张开，从下方穿过"},
    {"随方框向右上移动，在铜环停稳","随方框向右下移动，在闪电处停稳"}
};

const char *mz_title(unsigned map)
{
    return map_names[map];
}

static void miniature(panel_t *p,mz_point_t a,mz_point_t b)
{
    int x=165+px(a.x)*5/14,y=115+px(a.y)*5/14;
    int u=165+px(b.x)*5/14,v=115+px(b.y)*5/14;
    line(p,x,y,u,v,3,0x7a1a33);
    line(p,x,y,u,v,1,SD_DANGER);
    disk(p,x,y,2,SD_MAZE_RED);
    disk(p,u,v,2,IVORY);
}

void mz_selection(panel_t *p,unsigned map)
{
    static const uint16_t sample[]={1800,420,430,640,740,1800};
    const mz_course_t *c=mz_course(map);
    mz_state_t frame={.map=(uint8_t)map,.clock=sample[map],.relay=map==MZ_CROSS};
    rim(p,160,110,160,107,10,2,p->line,DECK);
    for(int i=1;i<6;i++) block(p,165+i*25,115,1,97,GRID);
    for(int i=1;i<4;i++) block(p,165,115+i*24,150,1,GRID);
    for(unsigned i=0;i<c->beams;i++) {
        mz_beam_t b=mz_obstacle(&frame,i);
        if(b.b.x==b.c.x && b.b.y==b.c.y) miniature(p,b.a,b.d);
        else { miniature(p,b.a,b.b);miniature(p,b.d,b.c); }
    }
    for(int k=0;k<3;k++) {
        mz_pad_t pad=k==0?c->start:k==1?c->relay:c->end;
        int x=165+pad.x*5/14,y=115+pad.y*5/14;
        disk(p,x,y,8,k==0?SD_FOCUS:k==1?COPPER:MINT);
        disk(p,x,y,6,INK);
        if(k==2) bolt(p,x,y,5,MINT);
        else disk(p,x,y,3,k?COPPER:WHITE);
    }
    center(p,240,235,22,IVORY,mz_title(map));
    if(!p->agent) {
        center(p,240,280,18,p->soft,"由现场端选图  ·  你控制左右");
        return;
    }
    for(unsigned i=0;i<MZ_MAPS;i++) {
        int x=80+(int)i*64;
        bool on=i==map;
        char number[]={'0',(char)('1'+i),0};
        rim(p,x-28,258,56,43,9,2,on?p->accent:p->line,on?p->accent:p->dark);
        center(p,x,280,18,on?INK:IVORY,number);
    }
}

/* The illuminated rails move. Leave a quiet reference for their trajectories. */
static void guides(panel_t *p,const mz_state_t *m)
{
    if(m->map==MZ_ROTOR) {
        for(int i=0;i<72;i++) {
            float a=6.2831853f*i/72.f;
            for(int r=42;r<=130;r+=88) {
                int x=X+210+(int)lroundf(r*cosf(a)),y=Y+136+(int)lroundf(r*sinf(a));
                disk(p,x,y,i%6?1:2,SD_MAZE_RAIL);
            }
        }
    }
    if(m->map==MZ_ESCORT) {
        const mz_course_t *c=mz_course(m->map);
        mz_pad_t a=m->relay?c->relay:c->start,b=m->relay?c->end:c->relay;
        for(int i=1;i<14;i++) disk(p,X+a.x+(b.x-a.x)*i/14,Y+a.y+(b.y-a.y)*i/14,2,SD_MAZE_STEEL);
    }
}

static void escort_marks(panel_t *p,const mz_state_t *m)
{
    mz_point_t mid=mz_escort_center(m);
    for(int i=-1;i<=1;i+=2) for(int j=-1;j<=1;j+=2) {
        int x=X+px(mid.x)+35*i,y=Y+px(mid.y)+33*j;
        line(p,x,y,x-12*i,y,2,MINT);
        line(p,x,y,x,y-12*j,2,MINT);
    }
}

void mz_base(panel_t *p,const mz_state_t *m)
{
    chamber(p);
    guides(p,m);
    const mz_course_t *c=mz_course(m->map);
    int rx=X+c->relay.x,ry=Y+c->relay.y,gx=X+c->end.x,gy=Y+c->end.y;
    socket_ring(p,rx,ry,m->relay?MINT:COPPER,!m->relay);
    if(m->relay) tick(p,rx,ry,9,MINT);
    else {
        disk(p,rx,ry,8,COPPER);
        disk(p,rx,ry,5,INK);
        disk(p,rx,ry,3,LEMON);
    }
    socket_ring(p,gx,gy,m->relay?MINT:SD_MAZE_STEEL,m->relay);
    bolt(p,gx,gy,12,m->relay?MINT:STEEL);
}

static void board(panel_t *p,const mz_state_t *m)
{
    const mz_course_t *c=mz_course(m->map);
    socket_marks(p,X+c->relay.x,Y+c->relay.y,m->relay?MINT:COPPER,m->relay?0:m->clock);
    socket_marks(p,X+c->end.x,Y+c->end.y,m->relay?MINT:SD_MAZE_STEEL,m->relay?m->clock:0);
    if(m->map==MZ_ESCORT) escort_marks(p,m);
    /* Most of the lit pixels are bare floor. Reuse the same RGB565 result
       there and still blend crossings, markings and rings pixel by pixel. */
    uint16_t floor_light[LIGHT_STEPS];
    for(int i=0;i<LIGHT_STEPS;i++) floor_light[i]=illuminate(FLOOR565,i);
    /* Draw all light before drawing the optics, so intersections brighten
       without washing out the emitter mounts or the player. */
    for(int pass=0;pass<2;pass++) for(unsigned i=0;i<c->beams;i++) {
        mz_beam_t b=mz_obstacle(m,i);
        bool gap=b.c.y!=b.b.y || b.c.x!=b.b.x;
        if(!pass) {
            unsigned t=(m->clock*2+163*i)%1000;
            if(gap) {
                sweep(p,b.a,b.b,t,floor_light);
                sweep(p,b.d,b.c,t,floor_light);
            } else sweep(p,b.a,b.d,t,floor_light);
        } else {
            optics(p,b.a,m->map!=MZ_ROTOR);
            optics(p,b.d,m->map!=MZ_PENDULUM && m->map!=MZ_ROTOR);
            if(gap) {
                optics(p,b.b,false);
                optics(p,b.c,false);
            }
        }
    }
    int x=X+px(m->x),y=Y+px(m->y);
    if(m->hit) sparks(p,x,y,m->hold);
    orb(p,x,y,m->hit!=0);
}

static const char *reason(const mz_state_t *m)
{
    return m->hit==MZ_SWEEP?"被下方扫线截获":m->hit==MZ_FRAME?"碰到外框":"触发红外警报";
}

void mz_console(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const mz_state_t *m=&s->maze;
    int a=p->agent?m->vertical:m->horizontal;
    char angle[32];
    const char *axis=p->agent?"纵向":"横向";
    const char *dir=abs(a)<=MZ_DEAD?"中位":p->agent?(a>0?"前倾":"后倾"):(a>0?"右倾":"左倾");
    snprintf(angle,sizeof angle,"%s  %s %d°",axis,dir,abs(a));
    rim(p,27,54,426,39,10,1,p->line,p->dark);
    if(s->manual && m->practice) {
        rim(p,31,51,151,46,9,2,p->line,p->panel);
        label(p,40,74,16,p->accent,"返回");
        right(p,173,74,16,IVORY,angle);
    } else label(p,40,74,18,p->accent,angle);
    if(m->practice) center(p,385,74,18,SD_TIMER_CALM,"自由练习");
    else timer_mmss(p,350,59,s->remaining,15,timer_ink(s->remaining));
    for(int j=-4;j<=4;j++)
        box(p,251+10*j,67,6,14,2,(j==0 || (j*a>0 && abs(a)>MZ_DEAD && 5*abs(j)<=abs(a)+4))?p->accent:p->line);
    board(p,m);
    if(m->phase==MZ_DOCKED) {
        bool first=s->sl.first!=0;
        const char *prompt=s->note==SD_LATE?"超时，再一起按":first?"等待另一端":"倒数后一起按";
        label(p,39,419,18,s->note==SD_LATE?SD_CAUTION:p->soft,prompt);
        bool held=v->touch->down && v->touch->y>=391 && v->touch->x>=219;
        rim(p,219,391,225,56,13,2,IVORY,held?p->shade:p->accent);
        center(p,331,419,22,INK,"同步断电");
    } else {
        const char *top=m->phase==MZ_CENTER?"双方放平，保持中位":
                        m->hit?reason(m):m->phase==MZ_DONE?"同步成功":
                        m->hold?"停稳，保持中位":tips[m->map][m->relay];
        center(p,240,405,18,m->hit?SD_DANGER:m->phase==MZ_DONE?MINT:IVORY,top);
        if(m->hold && !m->hit) {
            box(p,117,431,246,8,4,p->line);
            box(p,117,431,hi(7,246*m->hold/MZ_HOLD),8,4,p->accent);
        } else if(m->map==MZ_CROSS && m->relay && m->phase==MZ_MOVING) {
            char countdown[64];
            bool open;
            unsigned tenths=(mz_window(m->clock,&open)+99)/100;
            snprintf(countdown,sizeof countdown,"%s  %u.%u 秒",
                     open?"缺口收窄倒计时":"缺口打开倒计时",tenths/10,tenths%10);
            center(p,240,438,18,open?MINT:LEMON,countdown);
        } else {
            const char *hint=m->hit?(m->practice || s->phase==SD_PLAY?"回到安全区后重新放平":"一次失误，任务结束"):
                m->phase==MZ_DONE?(m->practice?(s->manual?"练习完成，点左上角返回":"练习完成，重新吸合返回大厅"):s->manual?"准备滑动放电":"准备磁吸放电"):
                p->agent?"前倾向上，后倾向下，放平即停":"左倾向左，右倾向右，放平即停";
            center(p,240,438,15,p->soft,hint);
        }
    }
}

void mz_manual(panel_t *p,bool retry,unsigned map)
{
    center(p,240,142,22,IVORY,mz_title(map));
    rim(p,29,173,422,108,14,2,p->line,p->panel);
    label(p,48,204,18,AMBER,"现场端  /  前后倾，控制上下");
    label(p,48,248,18,MINT,"专家端  /  左右倾，控制左右");
    center(p,240,315,18,LEMON,"一起放平起步，先在铜环停稳");
    center(p,240,355,18,IVORY,tips[map][0]);
    center(p,240,393,18,IVORY,"球停稳后，650 毫秒内一起按同步");
    center(p,240,438,18,SD_DANGER,retry?"碰线计一次失误，放平后重试":"碰到红外线或外框即失败");
}

void mz_review(panel_t *p,const mz_state_t *m)
{
    center(p,240,266,18,SD_DANGER,m->hit?reason(m):"红外迷宫超时");
    center(p,240,307,18,IVORY,tips[m->map][m->relay]);
    center(p,240,347,18,MINT,"现场控制上下，专家控制左右");
}
