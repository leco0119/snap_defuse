// SPDX-License-Identifier: Apache-2.0
#include "firewall_view.h"
#include <stdio.h>

enum {
    GRID_X=159, FIELD_TOP=145, MAP_TOP=120, TILE=56, SPAN=TILE*FW_SIDE,
    KEY_X=49, KEY_Y=412, KEY_W=184, KEY_H=54, KEY_PITCH=198,
    WALL=0xc6e6f4, BEAM=0xff3548, BEACON=0xbaff93, RING=0xf698ff, OCEAN=0x0d3c44
};

unsigned fw_cell_at(bool field,int x,int y)
{
    x-=GRID_X;
    y-=field?FIELD_TOP:MAP_TOP;
    if(x<0 || y<0 || x>=SPAN || y>=SPAN) return FW_NO_CELL;
    return (unsigned)(x/TILE+y/TILE*FW_SIDE);
}

unsigned fw_button_at(int x,int y)
{
    if(y<KEY_Y || y>=KEY_Y+KEY_H) return FW_SHUT;
    for(int i=0;i<2;i++)
        if(x>=KEY_X+i*KEY_PITCH && x<KEY_X+i*KEY_PITCH+KEY_W) return FW_A+i;
    return FW_SHUT;
}

static void bot(panel_t *p,int x,int y,int r)
{
    glow(p,x,y,r*2,CYAN,80);
    rim(p,x-r/3,y-r-2,2*(r/3)+1,8,3,1,INK,CYAN);
    rim(p,x-r-3,y-r/2,2*r+6,r,4,1,INK,0x9edfff);
    rim(p,x-r,y-r+2,r*2,r*2-2,r/2,2,INK,0x069cd6);
    box(p,x-r+2,y-r+4,r*2-4,2*r-8,r/3,0x67d8ff);
    box(p,x-r+4,y-r/2+1,r*2-8,r,r/3,0x081b32);
    int e=r/4;
    for(int d=-1;d<=1;d+=2) box(p,x+d*(e+1)-1,y-e+1,3,e+1,1,WHITE);
    if(r>11) {
        line(p,x-2,y+4,x,y+5,1,WHITE);
        line(p,x,y+5,x+2,y+4,1,WHITE);
        block(p,x-4,y+r-3,8,2,INK);
    }
}

static void target(panel_t *p,int x,int y,int r)
{
    glow(p,x,y,r+10,GREEN,100);
    box(p,x-3,y-r-2,6,2*r+5,2,GREEN);
    box(p,x-r-2,y-3,2*r+5,6,2,GREEN);
    disk(p,x,y,r,INK);
    disk(p,x,y,r-2,GREEN);
    disk(p,x,y,r-4,0x244737);
    disk(p,x,y,r-6,BEACON);
    bolt(p,x,y,r/2,0x13362a);
}

static void barrier(panel_t *p,int x,int y,int r,unsigned gate,bool vertical,bool open,bool cool)
{
    ink_t c=open?MINT:cool?0xbdcad6:LEMON;
    if(open) {
        for(int d=-1;d<=1;d+=2) {
            int w=vertical?7:38, h=vertical?38:7;
            int a=vertical?x+d*19:x, b=vertical?y:y+d*19;
            rim(p,a-w/2,b-h/2,w,h,3,1,INK,TEAL);
            box(p,a-w/2+3,b-h/2+3,w-6,h-6,1,c);
        }
    } else {
        ink_t shade=cool?0x273442:0x3c2817;
        rim(p,x-r-1,y-r,2*r+2,2*r,4,1,INK,c);
        int stripe=r<14?3:6;
        block(p,x-r+stripe,y-r+3,2*r-2*stripe,2*r-6,shade);
        for(int i=-r+6;i<r-1;i+=6) {
            line(p,x-r+1,y+i,x-r+stripe-1,y+i-3,2,shade);
            line(p,x+r-stripe,y+i,x+r-2,y+i-3,2,shade);
        }
    }
    center(p,x,y,r+3,c,gate==FW_A?"A":"B");
}

void fw_thumbnail(panel_t *p,int x,int y)
{
    rim(p,x-74,y-45,148,90,10,3,INK,p->dark);
    for(int i=-2;i<=2;i++) for(int j=-1;j<=1;j++) {
        int a=x+27*i,b=y+26*j;
        rim(p,a-12,b-12,24,24,4,1,0x435e76,0x22374a);
        disk(p,a,b,1,STEEL);
    }
    barrier(p,x,y,10,FW_A,false,false,false);
    target(p,x+54,y-26,11);
    bot(p,x-54,y+26,9);
    line(p,x-30,y-26,x-1,y-26,4,BEAM);
    line(p,x-30,y-26,x-1,y-26,2,IVORY);
}

static void reticle(panel_t *p,int x,int y,int r,ink_t c,bool object)
{
    for(int d=-1;d<=1;d+=2) {
        for(int a=-r+2;a<r;a+=9) {
            box(p,x+a,y+d*r-1,5,2,1,c);
            box(p,x+d*r-1,y+a,2,5,1,c);
        }
    }
    if(object) return;
    int k=r/2;
    disk(p,x,y,k+1,c);
    disk(p,x,y,k-1,p->dark);
    disk(p,x,y,k/3,c);
    for(int d=-1;d<=1;d+=2) {
        line(p,x+d*(k-2),y,x+d*(k+4),y,2,c);
        line(p,x,y+d*(k-2),x,y+d*(k+4),2,c);
    }
}

/* Both beacon shapes are readable without relying on colour. The field
   keeps their location visible even when the player's marker covers one. */
static void beacon(panel_t *p,int x,int y,int r,unsigned kind)
{
    ink_t color=kind?RING:CYAN;
    if(kind) {
        disk(p,x,y,r,color);
        disk(p,x,y,r-(r>9?4:2),p->dark);
    } else {
        for(int d=-1;d<=1;d+=2) {
            tri(p,x-r,y,x+r,y,x,y+d*r,color);
            int k=r-(r>9?5:3);
            tri(p,x-k,y,x+k,y,x,y+d*k,p->dark);
        }
    }
    disk(p,x,y,r>9?3:1,color);
}

static void patrol(panel_t *p,const sd_state_t *s)
{
    unsigned id=s->fw.layout;
    const fw_map_t *m=fw_map(id);
    for(int i=0;i<m->count;i++) {
        int a=m->path[i];
        int u=GRID_X+TILE*(a%FW_SIDE)+TILE/2,v=FIELD_TOP+TILE*(a/FW_SIDE)+TILE/2;
        if(i+1<m->count) {
            int b=m->path[i+1],dx=b%FW_SIDE-a%FW_SIDE,dy=b/FW_SIDE-a/FW_SIDE;
            for(int j=6;j<TILE-6;j+=9)
                line(p,u+dx*j,v+dy*j,u+dx*(j+4),v+dy*(j+4),2,0xe95665);
        }
        disk(p,u,v,5,0xff5966);
        disk(p,u,v,3,0x431c2d);
    }
    int a=(int)fw_laser_cell(id,s->elapsed),b=(int)fw_laser_next(id,s->elapsed);
    int x=GRID_X+TILE*(a%FW_SIDE)+TILE/2,y=FIELD_TOP+TILE*(a/FW_SIDE)+TILE/2;
    int dx=b%FW_SIDE-a%FW_SIDE,dy=b/FW_SIDE-a/FW_SIDE;
    glow(p,x,y,29,BEAM,90);
    rim(p,x-22,y-22,44,44,6,2,BEAM,0x542134);
    for(int d=-1;d<=1;d+=2) {
        int u=x+dy*d*16,v=y+dx*d*16;
        rim(p,u-(dx?11:3),v-(dx?3:11),dx?23:7,dx?7:23,2,1,BEAM,0x692536);
    }
    /* The bright line spans the direction of travel. Chevron points at
       the next actual cell, including both endpoints of a reversal. */
    line(p,x-dx*16,y-dy*16,x+dx*16,y+dy*16,6,BEAM);
    line(p,x-dx*16,y-dy*16,x+dx*16,y+dy*16,2,IVORY);
    for(int d=-1;d<=1;d+=2)
        line(p,x+dx*10,y+dy*10,x+dy*d*9,y+dx*d*9,3,IVORY);
}

static void wall(panel_t *p,int x,int y,int u,int v)
{
    line(p,x,y,u,v,9,INK);
    line(p,x,y,u,v,6,0x7da2b5);
    line(p,x,y-1,u,v-1,4,WALL);
}

static bool waiting_for_state(const sd_view_t *v)
{
    return v->s->fw.gate && (v->snapshot_age>=v->s->fw.left_ms || v->snapshot_age>=FW_LEASE_MS);
}

static void grid(panel_t *p,const sd_view_t *v)
{
    const fw_state_t *f=&v->s->fw;
    const fw_map_t *m=fw_map(f->layout);
    int top=p->agent?FIELD_TOP:MAP_TOP;
    const sd_touch_t *t=v->touch;
    unsigned pressed=p->agent && t->down && t->armed && !t->cancelled && !v->lost &&
        t->start_pos==f->pos && t->start_strikes==v->s->strikes ?
        fw_cell_at(true,t->start_x,t->start_y):FW_NO_CELL;
    rim(p,GRID_X-6,top-6,SPAN+12,SPAN+12,13,2,p->line,p->dark);
    for(int i=0;i<FW_CELLS;i++) {
        int x=GRID_X+TILE*(i%FW_SIDE)+TILE/2,y=top+TILE*(i/FW_SIDE)+TILE/2;
        unsigned gate=fw_gate_at(f->layout,(unsigned)i);
        bool signal=i==m->beacon[0] || i==m->beacon[1];
        bool open=gate && f->gate==gate && !v->lost && !waiting_for_state(v);
        bool pin=!p->agent && v->touch->pin==i+1;
        bool selected=pressed==(unsigned)i;
        rim(p,x-27,y-27,54,54,6,selected?3:1,selected?CYAN:p->agent?0x3c5062:p->line,
            open||pin?OCEAN:p->agent?0x202d3c:0x103549);
        if(i==f->goal) target(p,x,y,18);
        else if(gate && !(p->agent && f->pos==i && open))
            barrier(p,x,y,18,gate,fw_wall(f->layout,i,i+1),open,!v->lost && f->cool_ms[gate-1]);
        else if(signal) {
            beacon(p,x,y,p->agent && f->pos==i?23:14,i==m->beacon[1]);
        }
        else disk(p,x,y,2,p->agent?0x586579:0x376579);
        if(pin) reticle(p,x,y,21,MINT,signal || gate || i==f->goal);
    }
    if(p->agent) {
        patrol(p,v->s);
        int x=GRID_X+(f->pos%FW_SIDE)*TILE+TILE/2,y=top+(f->pos/FW_SIDE)*TILE+TILE/2;
        bool passing=fw_gate_at(f->layout,f->pos)!=FW_SHUT;
        bool on_signal=f->pos==m->beacon[0] || f->pos==m->beacon[1];
        if(passing) barrier(p,x,y,18,f->gate,fw_wall(f->layout,f->pos,f->pos+1),true,false);
        bot(p,x,y,passing||on_signal?12:17);
    } else {
        for(int i=0;i<FW_CELLS;i++) {
            int x=GRID_X+(i%FW_SIDE)*TILE,y=top+(i/FW_SIDE)*TILE;
            if(i+FW_SIDE<FW_CELLS && fw_wall(f->layout,i,i+FW_SIDE))
                wall(p,x+2,y+TILE,x+TILE-2,y+TILE);
            if(i%FW_SIDE!=FW_SIDE-1 && fw_wall(f->layout,i,i+1))
                wall(p,x+TILE,y+2,x+TILE,y+TILE-2);
        }
    }
}

static void lock_icon(panel_t *p,int x,int y,ink_t c,bool open,bool cool)
{
    if(cool) {
        disk(p,x,y,9,c); disk(p,x,y,7,p->panel);
        line(p,x,y-4,x,y,2,c); line(p,x,y,x+4,y+2,2,c);
    } else {
        rim(p,x-6,y-11,12,16,6,2,c,p->panel);
        if(open) block(p,x+2,y-5,5,4,p->panel);
        box(p,x-8,y-2,16,12,3,c);
        box(p,x-1,y+1,3,6,1,INK);
    }
}

/* Only interpolate the displayed countdown. Opening still requires a snapshot. */
static unsigned tenths(const sd_view_t *v,unsigned ms)
{
    return ms>v->snapshot_age?(ms-v->snapshot_age+99)/100:0;
}

static void status(panel_t *p,const sd_view_t *v,unsigned g)
{
    const fw_state_t *f=&v->s->fw;
    bool open=!v->lost && f->gate==g;
    bool cool=!v->lost && f->cool_ms[g-1];
    unsigned t=tenths(v,open?f->left_ms:f->cool_ms[g-1]);
    int y=g==FW_A?294:360;
    ink_t c=open?MINT:cool||v->lost?STEEL:LEMON;
    rim(p,29,y,108,57,12,2,open?TEAL:p->line,open?0x103936:p->panel);
    lock_icon(p,49,y+19,c,open,cool);
    center(p,91,y+18,18,c,g==FW_A?"A 门":"B 门");
    char buf[32];
    snprintf(buf,sizeof buf,"%s %u.%u 秒",open?"剩":"冷却",t/10,t%10);
    center(p,83,y+41,15,open?c:p->soft,v->lost?"已断线":open||cool?buf:"已关闭");
}

void fw_field(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    box(p,29,141,108,52,10,p->panel);
    if(s->note==SD_SOLVED) {
        tick(p,48,167,7,GREEN);
        label(p,64,167,18,GREEN,"已完成");
    } else {
        chevron(p,48,167,-1,7,3,p->accent);
        label(p,73,167,18,WHITE,"返回");
    }
    rim(p,29,202,108,83,12,2,p->line,p->panel);
    bot(p,55,224,12); target(p,55,262,14);
    label(p,81,225,18,WHITE,"自己"); label(p,81,262,18,WHITE,"核心");
    status(p,v,FW_A); status(p,v,FW_B);
    grid(p,v);
    const char *msg="点机器人上下左右的相邻格移动";
    ink_t c=p->soft;
    if(v->lost) { msg="连接中断，闸门已关闭"; c=SD_DANGER; }
    else if(s->note==SD_BAD_MAP) { msg="图纸不符，请再描述两个信标的位置"; c=SD_DANGER; }
    else if(!fw_matched(&s->fw)) { msg="描述菱形和圆环的位置，等专家选图"; c=LEMON; }
    else if(s->note==SD_SOLVED) { msg="已抵达核心"; c=GREEN; }
    else if(s->note==SD_HIT_WALL) { msg="撞墙，失误 +1"; c=SD_DANGER; }
    else if(s->note==SD_HIT_LASER) { msg="碰到激光，已退回安全处，失误 +1"; c=SD_DANGER; }
    else if(s->note==SD_PUSHED) { msg="闸门关闭，已退回门外，不计失误"; c=LEMON; }
    else if(s->note==SD_NEED_A || s->note==SD_NEED_B) {
        msg=s->note==SD_NEED_A?"请搭档按住 A 门开关":"请搭档按住 B 门开关"; c=LEMON;
    } else if(s->note==SD_EARLY) { msg="还有模块未完成，请分开"; c=SD_DANGER; }
    else if(fw_gate_at(s->fw.layout,s->fw.pos)) {
        msg="再点门另一侧的格子，走出闸门"; c=MINT;
    } else if(s->fw.gate) {
        msg=s->fw.gate==FW_A?"A 门已开，穿过后告诉搭档":"B 门已开，穿过后告诉搭档"; c=MINT;
    } else if(s->fw.pos==fw_deal(s->seed).pos) msg="图纸已匹配，报位置后点相邻格";
    center(p,240,448,18,c,msg);
}

static void legend(panel_t *p,const sd_view_t *v)
{
    const fw_state_t *f=&v->s->fw;
    unsigned gate=f->gate?f->gate:v->touch->held;
    bool cool=!gate && (f->cool_ms[0] || f->cool_ms[1]);
    if(cool) gate=f->cool_ms[0]>=f->cool_ms[1]?FW_A:FW_B;
    bool waiting=gate && !cool && !f->gate;
    ink_t c=f->gate?MINT:waiting?LEMON:STEEL;
    bool synced=!v->lost && !waiting_for_state(v);
    rim(p,28,115,108,157,12,2,gate&&!cool&&synced?(waiting?0xb58230:TEAL):p->line,
        f->gate&&synced?OCEAN:p->panel);
    if(v->lost) {
        disk(p,82,157,12,SD_DANGER); center(p,82,157,18,INK,"!");
        center(p,82,193,18,SD_DANGER,"连接中断");
        center(p,82,222,15,WHITE,"请靠近搭档");
        center(p,82,247,15,p->soft,"重连后再按");
    } else if(!synced) {
        lock_icon(p,82,164,STEEL,false,true);
        center(p,82,202,18,STEEL,"等待同步");
    } else if(gate) {
        lock_icon(p,82,153,c,f->gate!=0,cool);
        char buf[32];
        snprintf(buf,sizeof buf,"%s%c 门%s",waiting?"正在开 ":"",gate==FW_A?'A':'B',waiting?"":cool?"冷却":"已开");
        center(p,82,184,18,c,buf);
        if(waiting) {
            center(p,82,220,15,WHITE,"门变绿后");
            center(p,82,246,15,p->soft,"再让搭档走");
        } else {
            unsigned t=tenths(v,cool?f->cool_ms[gate-1]:f->left_ms);
            snprintf(buf,sizeof buf,"剩 %u.%u 秒",t/10,t%10);
            center(p,82,216,18,WHITE,buf);
            box(p,42,246,80,6,3,p->dark);
            box(p,42,246,80*t*100/(cool?FW_COOL_MS:FW_OPEN_MS),6,3,c);
        }
    } else {
        center(p,82,139,15,p->soft,"图例");
        wall(p,42,172,62,172); barrier(p,52,207,11,FW_A,false,false,false); target(p,52,245,13);
        label(p,72,172,18,WHITE,"墙"); label(p,72,207,18,WHITE,"闸门"); label(p,72,245,18,WHITE,"核心");
    }
    rim(p,28,282,108,124,12,2,p->line,p->panel);
    center(p,82,305,15,p->soft,"我的标记");
    reticle(p,82,345,16,v->touch->pin?MINT:TEAL,false);
    center(p,82,384,15,v->lost?STEEL:MINT,v->lost?"已暂停":v->touch->pin?"再点取消":"点格标记");
}

static void key(panel_t *p,const sd_view_t *v,unsigned g)
{
    const fw_state_t *f=&v->s->fw;
    unsigned held=v->touch->held;
    bool enabled=!v->lost && !waiting_for_state(v) && sd_in_map(v->s);
    bool open=enabled && f->gate==g, waiting=enabled && held==g && !open;
    bool cool=enabled && f->cool_ms[g-1];
    bool active=enabled && !cool && ((!f->gate && !held) || open || waiting);
    int x=KEY_X+(g-1)*KEY_PITCH,y=KEY_Y+(waiting||open?3:0);
    ink_t face=!active?0x152b3b:waiting?LEMON:open?0xa7ffdf:MINT;
    unsigned t=tenths(v,open?f->left_ms:f->cool_ms[g-1]);
    char buf[40],letter=g==FW_A?'A':'B';
    if(v->lost) snprintf(buf,sizeof buf,"%c 门已锁",letter);
    else if(waiting_for_state(v)) snprintf(buf,sizeof buf,"等待同步");
    else if(!enabled) snprintf(buf,sizeof buf,"%s",sd_done(v->s,MOD_FIREWALL)?"地图已完成":"等待搭档进入");
    else if(cool) snprintf(buf,sizeof buf,"%c 门冷却 %u.%u 秒",letter,t/10,t%10);
    else if(!active) snprintf(buf,sizeof buf,"%c 门待命",letter);
    else if(waiting) snprintf(buf,sizeof buf,"保持按住");
    else snprintf(buf,sizeof buf,open?"松手关 %c 门":"按住开 %c 门",letter);
    box(p,x-1,KEY_Y+3,KEY_W+2,KEY_H+2,14,INK);
    box(p,x,KEY_Y+4,KEY_W,KEY_H,13,active?TEAL:p->dark);
    rim(p,x,y,KEY_W,KEY_H,12,2,active?mix(face,WHITE,125):p->line,face);
    center(p,x+KEY_W/2,y+25,cool?17:20,active?INK:STEEL,buf);
    if(open || cool) {
        box(p,x+14,y+43,156,4,2,open?0x65cfb1:p->line);
        box(p,x+14,y+43,156*t*100/(open?FW_OPEN_MS:FW_COOL_MS),4,2,open?TEAL:STEEL);
    }
}

/* Three columns and two rows fit under the expert's tab bar. The
   gallery contains only public beacon pairs, never the current route. */
enum {
    CARD_X=29, CARD_Y=151, CARD_W=134, CARD_H=131, PITCH_X=144, PITCH_Y=141,
    MINI_TILE=22, MINI_HALF=MINI_TILE*FW_SIDE/2
};

unsigned fw_chart_at(int x,int y)
{
    x-=CARD_X; y-=CARD_Y;
    if(x<0 || y<0 || x>=3*PITCH_X || y>=2*PITCH_Y ||
       x%PITCH_X>=CARD_W || y%PITCH_Y>=CARD_H) return 0;
    return 1u+(unsigned)(x/PITCH_X+3*(y/PITCH_Y));
}

static void chart_card(panel_t *p,int x,int y,unsigned id,bool down,bool wrong)
{
    const fw_map_t *m=fw_map(id);
    ink_t edge=wrong?SD_DANGER:down?MINT:0x336076;
    ink_t surface=wrong?0x39202a:down?0x0f444b:0x0b2839;
    box(p,x,y+3,CARD_W,CARD_H,11,INK);
    rim(p,x,y,CARD_W,CARD_H,11,wrong?3:2,edge,surface);
    int cx=x+CARD_W/2,cy=y+CARD_H/2;
    box(p,cx-MINI_HALF,cy-MINI_HALF,2*MINI_HALF+1,2*MINI_HALF+1,6,p->dark);
    for(int i=0;i<FW_SIDE;i++) {
        int d=(i-FW_SIDE/2)*MINI_TILE;
        line(p,cx-MINI_HALF+6,cy+d,cx+MINI_HALF-6,cy+d,1,0x133346);
        line(p,cx+d,cy-MINI_HALF+6,cx+d,cy+MINI_HALF-6,1,0x133346);
    }
    for(int i=0;i<FW_CELLS;i++) {
        int u=cx+(i%FW_SIDE-FW_SIDE/2)*MINI_TILE,v=cy+(i/FW_SIDE-FW_SIDE/2)*MINI_TILE;
        if(i==m->beacon[0] || i==m->beacon[1])
            beacon(p,u,v,9,i==m->beacon[1]);
        else disk(p,u,v,2,0x477086);
    }
    if(wrong) {
        int u=x+CARD_W-12,v=y+12;
        disk(p,u,v,10,SD_DANGER);
        line(p,u-4,v-4,u+4,v+4,3,INK);
        line(p,u-4,v+4,u+4,v-4,3,INK);
    }
}

static void gallery(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sd_touch_t *t=v->touch;
    bool active=sd_in_map(s) && !v->lost;
    bool wrong=s->note==SD_BAD_MAP;
    label(p,34,129,21,MINT,"信标配图");
    right(p,446,130,16,p->soft,"听现场描述位置");
    for(unsigned i=0;i<FW_MAPS;i++) {
        int x=CARD_X+(int)(i%3)*PITCH_X,y=CARD_Y+(int)(i/3)*PITCH_Y;
        bool down=active && !wrong && t->down && !t->cancelled &&
            fw_chart_at(t->start_x,t->start_y)==i+1 && fw_chart_at(t->x,t->y)==i+1;
        chart_card(p,x,y,i,down,wrong && s->fw.chart==i+1);
    }
    const char *msg=v->lost?"连接中断，等待搭档":!active?"等待现场端进入防火墙":
        wrong?"图纸不符，请核对两个信标":"点选两个信标都相符的图纸";
    center(p,240,449,18,wrong||v->lost?SD_DANGER:active?MINT:p->soft,msg);
}

void fw_blueprint(panel_t *p,const sd_view_t *v)
{
    if(!fw_matched(&v->s->fw)) { gallery(p,v); return; }
    grid(p,v);
    legend(p,v);
    key(p,v,FW_A); key(p,v,FW_B);
}

bool fw_same_view(const sd_view_t *v,const sd_view_t *old)
{
    const sd_state_t *a=v->s,*b=old->s;
    bool field=a->agent==v->device;
    if(a->phase!=SD_PLAY || sd_module(sd_deck(a),field?a->focus:v->touch->tab+1)!=MOD_FIREWALL) return true;
    if(a->fw.layout!=b->fw.layout || a->fw.chart!=b->fw.chart) return false;
    if(field && (a->fw.pos!=b->fw.pos || a->elapsed/FW_LASER_MS!=b->elapsed/FW_LASER_MS)) return false;
    return a->fw.goal==b->fw.goal && a->fw.gate==b->fw.gate &&
           waiting_for_state(v)==waiting_for_state(old) &&
           tenths(v,a->fw.left_ms)==tenths(old,b->fw.left_ms) &&
           tenths(v,a->fw.cool_ms[0])==tenths(old,b->fw.cool_ms[0]) &&
           tenths(v,a->fw.cool_ms[1])==tenths(old,b->fw.cool_ms[1]);
}
