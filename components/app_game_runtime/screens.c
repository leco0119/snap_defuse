// SPDX-License-Identifier: Apache-2.0
#include "paint.h"
#include "firewall_view.h"
#include "rune_view.h"
#include "tactile_view.h"
#include "sync_view.h"
#include "vent_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool calibrated(const sd_view_t *v)
{
    return v->hardware?v->calibration==SNAP_CAL_READY:v->now>=SD_CAL_MS;
}

static void header(panel_t *p,const sd_view_t *v,const char *text)
{
    const sd_state_t *s=v->s;
    int y=32;
    ink_t c=p->accent;
    if(s->phase==SD_PAIR) {
        rim(p,52,y-9,18,18,5,2,c,p->dark);
        block(p,58,y-3,6,6,c);
        char identity[32];
        snprintf(identity,sizeof identity,"终端 %06X",(unsigned)v->device_suffix);
        label(p,82,y,18,IVORY,v->hardware?identity:v->device?"终端 02":"终端 01");
    } else {
        if(p->agent) bolt(p,64,y,12,c);
        else {
            rim(p,53,y-9,22,18,4,2,c,p->dark);
            block(p,63,y-8,2,16,c);
        }
        label(p,84,y,19,c,p->agent?"现场端":"专家端");
        line(p,156,y-8,156,y+8,2,p->line);
        label(p,169,y,17,WHITE,text);
    }
    ink_t link=v->lost?RED:s->phase==SD_PAIR?c:MINT;
    if(s->phase==SD_PAIR) {
        right(p,429,y,16,link,calibrated(v)?"校准完成":"校准中");
        int x=calibrated(v)?349:365;
        disk(p,x,y,4,link); glow(p,x,y,11,link,65);
    } else {
        right(p,398,y,15,v->lost?RED:p->soft,v->lost?"断线":s->docked?"已吸合":"在线");
        for(int i=0;i<3;i++) box(p,406+i*7,y+2-i*5,5,6+5*i,2,link);
    }
}

static void button(panel_t *p,const sd_view_t *v,int x,int y,int w,int h,
                   const char *copy,bool primary)
{
    const sd_touch_t *t=v->touch;
    bool active=t->down && t->x>=x && t->x<x+w && t->y>=y && t->y<y+h;
    int top=y+(active?3:0);
    ink_t face=primary?p->accent:p->panel;
    if(active) face=mix(face,WHITE,50);
    box(p,x-2,y+3,w+4,h+2,15,INK);
    box(p,x,y+2,w,h,13,primary?p->shade:0x090e16);
    rim(p,x,top,w,h-3,12,2,primary?mix(p->accent,IVORY,92):p->line,face);
    center(p,x+w/2,top+h/2-2,w<166?20:23,primary?INK:WHITE,copy);
}

static void pair_screen(panel_t *p,const sd_view_t *v)
{
    header(p,v,"");
    logo(p);
    robot(p,240,242,v->device!=0,false);
    if(!calibrated(v)) {
        if(v->hardware && v->calibration!=SNAP_CAL_CALIBRATING) {
            center(p,240,393,20,RED,"校准异常，请分开后点按重试");
            return;
        }
        center(p,240,388,21,IVORY,"请将两台设备分开放平");
        box(p,122,421,236,7,3,p->line);
        box(p,122,421,v->hardware?hi(10,(int)(p->now%1200)*236/1200):236*(int)p->now/SD_CAL_MS,7,3,p->accent);
        return;
    }
    center(p,240,383,25,IVORY,"靠近搭档，吸合组队");
    if(v->hardware) {
        center(p,240,422,18,p->accent,"两台保持正向，左右相对吸合");
        return;
    }
    int d=v->device?-1:1;
    for(int i=0;i<3;i++)
        chevron(p,240+d*(117+i*18),421,d,7,4,mix(p->line,p->accent,((p->now/4+256-64*i)%256)));
    center(p,240,421,18,p->accent,d==1?"右边贴对方左边":"左边贴对方右边");
    for(int j=-1;j<=1;j++) box(p,d==1?473:0,229+j*36,7,26,3,p->accent);
}

static int seam_direction(const sd_view_t *v)
{
    if(v->hardware && v->edge==SNAP_EDGE_LEFT) return -1;
    if(v->hardware && v->edge==SNAP_EDGE_RIGHT) return 1;
    return v->device?-1:1;
}

static void lobby(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool ready=s->ready&(1u<<v->device),other=s->ready&(1u<<(1-v->device));
    bool armed=s->phase==SD_ARMED;
    header(p,v,armed?"双人就绪":"任务大厅");
    if(armed) {
        center(p,240,100,40,IVORY,s->docked?"拉开设备":"正在确认分离");
        int d=-seam_direction(v);
        int a=(p->now/10)%48;
        int x=240+d*(a/2-12);
        glow(p,x,226,150,p->accent,35);
        rim(p,x-56,169,112,112,24,5,INK,p->accent);
        rim(p,x-46,179,92,92,16,3,p->shade,p->dark);
        disk(p,x,225,27,p->accent);
        tick(p,x,225,14,INK);
        for(int i=0;i<3;i++) chevron(p,x+d*(85+i*31),225,d,20,10,mix(p->line,p->accent,240-56*i));
        for(int i=0;i<7;i++) block(p,x-d*94-1,165+18*i,3,10,p->line);
        center(p,240,334,22,p->accent,"分开后立即开始计时");
        if(s->docked) button(p,v,128,383,224,59,"取消准备",false);
        else box(p,100,405,lo(280,(int)s->apart_ms*280/SD_SEPARATE_MS),8,4,p->accent);
        return;
    }
    rim(p,31,64,418,249,22,2,p->line,p->panel);
    screw(p,48,81); screw(p,432,81);
    bool firewall=s->mission==SD_FIREWALL,runes=s->mission==SD_RUNES;
    bool tactile=s->mission==SD_TACTILE,tandem=s->mission==SD_TANDEM;
    center(p,240,92,17,p->accent,tandem?"06  /  同步行动":tactile?"05  /  感应训练":runes?"04  /  图形传讯":firewall?"03  /  双人协作":s->mission?"02  /  限时挑战":"01  /  新手任务");
    if(p->agent) {
        if(tandem) sl_thumbnail(p,240,172);
        else if(tactile) tp_thumbnail(p,240,172,true);
        else if(runes) rune_thumbnail(p,240,172);
        else if(firewall) fw_thumbnail(p,240,172);
        else {
            rim(p,153,124,174,97,15,4,INK,0x38414c);
            rim(p,162,132,156,80,9,2,0x5e6a76,0x151d27);
            for(int i=0;i<3;i++) wire(p,181,148+24*i,118,i==1?-4:5,9,i==0?RED:i==1?CYAN:LEMON);
        }
        for(int d=-1;d<=1;d+=2) {
            box(p,240+d*160-24,141,48,62,12,p->dark);
            chevron(p,240+d*160,172,d,9,4,p->accent);
        }
    } else {
        for(int i=-1;i<=1;i+=2) {
            for(int j=0;j<3;j++) block(p,240+i*123-14,154+16*j,28,2,p->line);
            spark(p,240+i*96,155+i*21,7,p->accent);
        }
        book(p,240,171);
    }
    center(p,240,249,29,IVORY,tandem?(p->agent?"双轴同步锁":"同步控制台"):tactile?(p->agent?"触觉脉冲":"感应手册"):
           runes?(p->agent?"符文密语":"符文手册"):firewall?(p->agent?"防火墙突围":"协作支援"):
           p->agent?(s->mission?"极速接线":"接线初训"):"接线手册");
    center(p,240,287,17,p->soft,tandem?(p->agent?"150 秒    /    2 个模块    /    3 次失误":"古代符文   ·   双轴同步锁"):
           tactile?(p->agent?"135 秒    /    2 个模块    /    3 次失误":"触觉脉冲   ·   重力按钮与脉冲解码"):
           runes?(p->agent?"120 秒    /    2 个模块    /    3 次失误":"符文密语   ·   四线规则与符文表"):
           firewall?(p->agent?"150 秒    /    2 个模块    /    3 次失误":"防火墙突围   ·   四线规则与地图"):
           p->agent?(s->mission?"60 秒    /    2 个模块    /    2 次失误":"120 秒    /    2 个模块    /    3 次失误"):
           (s->mission?"极速接线   ·   三线与四线规则":"接线初训   ·   三线与四线规则"));
    disk(p,156,346,5,other?GREEN:p->soft);
    label(p,173,346,18,other?GREEN:p->soft,other?"搭档已准备就绪":"等待搭档准备");
    button(p,v,40,381,164,64,"交换角色",false);
    button(p,v,216,381,224,64,ready?"取消准备":"准备就绪",!ready);
}

static void hud_clock(panel_t *p,const sd_state_t *s,uint32_t ms)
{
    if(s->mission==SD_TACTILE && s->phase!=SD_VENT && s->focus==1)
        timer_mmss(p,61,73,ms,23,RED);
    else timer(p,46,73,ms,23,RED);
}

static void hud(panel_t *p,const sd_state_t *s)
{
    rim(p,28,57,424,75,14,2,p->line,0x080f16);
    hud_clock(p,s,s->remaining);
    label(p,211,94,15,STEEL,"剩余时间");
    block(p,282,71,1,48,p->line);
    label(p,302,94,16,STEEL,"失误");
    for(int i=0;i<sd_max_strikes(s);i++) {
        int x=360+i*29;
        disk(p,x,94,10,i<s->strikes?RED:p->line);
        disk(p,x,94,7,i<s->strikes?0xd83144:0x1c2530);
        if(i<s->strikes) { line(p,x-3,91,x+3,97,2,WHITE);line(p,x-3,97,x+3,91,2,WHITE); }
    }
}
static const ink_t insulation[SD_COLORS]={RED,0x50b7ff,0xffce36,WHITE,BLACK_WIRE};
static const char *const color_names[SD_COLORS]={"红","蓝","黄","白","黑"};

static void casing(panel_t *p,const sd_puzzle_t *q,bool lost)
{
    bolt(p,60,32,11,p->accent);
    label(p,76,32,18,p->accent,"现场端");
    block(p,141,23,2,18,p->line);
    label(p,154,32,16,STEEL,"编号");
    label(p,193,32,18,IVORY,q->serial);
    block(p,272,23,2,18,p->line);
    rim(p,285,25,19,14,3,2,STEEL,p->dark);
    block(p,304,29,3,6,STEEL);
    block(p,289,29,3*q->batteries,6,MINT);
    char count[]={'x',(char)('0'+q->batteries),0};
    label(p,311,32,17,WHITE,count);
    label(p,344,32,16,STEEL,"FRK");
    disk(p,387,32,7,q->frk?MINT:GRAY);
    if(q->frk) glow(p,387,32,17,MINT,65);
    else disk(p,387,32,5,p->dark);
    for(int i=0;i<3;i++) box(p,406+i*7,34-i*5,5,6+5*i,2,lost?RED:MINT);
}

static void deck(panel_t *p,const sd_state_t *s)
{
    bool mixed=sd_wire_panel(s,2)==0;
    center(p,240,167,20,IVORY,mixed?(s->solved?"继续完成另一项任务":"选择拆弹模块"):
           s->solved?"继续完成另一块面板":"选择接线模块");
    for(int i=0;i<2;i++) {
        bool solved=s->solved&(1u<<i);
        bool rune=sd_rune_slot(s->mission)==(unsigned)i+1;
        int x=29+217*i,m=sd_wire_panel(s,i+1);
        rim(p,x,200,205,185,17,2,solved?GREEN:p->line,p->panel);
        label(p,x+17,225,18,solved?GREEN:p->accent,i?"02":"01");
        disk(p,x+181,225,5,solved?GREEN:RED);
        glow(p,x+181,225,16,solved?GREEN:RED,80);
        if(s->mission==SD_TACTILE) tp_thumbnail(p,x+102,283,i!=0);
        else if(rune) rune_thumbnail(p,x+102,283);
        else if(s->mission==SD_TANDEM) sl_thumbnail(p,x+102,283);
        else if(!m) fw_thumbnail(p,x+102,283);
        else for(int j=0;j<m+2;j++) {
            bool cut=(s->cut[i]&(1u<<j))!=0;
            cable(p,x+39,259-(m==2?8:0)+j*22,126,cut?0:j%2?4:-4,8,
                  insulation[s->puzzle.wires[m-1][j]],cut?40:0,cut?4:0);
        }
        if(solved) {
            disk(p,x+181,225,11,GREEN);
            tick(p,x+181,225,7,INK);
        }
        center(p,x+102,354,22,solved?GREEN:IVORY,solved?"已完成":s->mission==SD_TACTILE?(i?"触觉脉冲":"重力按钮"):
               rune?"古代符文":s->mission==SD_TANDEM?"双轴同步锁":!m?"激光防火墙":m==2?"四线面板":"三线面板");
    }
    if(s->note==SD_IDLE)
        center(p,240,431,18,p->soft,mixed?"点开模块，和搭档一起完成两项任务":"点开面板，沿线短划即可剪断");
}

static int wire_y(unsigned module,int i) { return module==1 ? 234+64*i : 226+53*i; }

static void wiring(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sd_touch_t *t=v->touch;
    unsigned panel=sd_wire_panel(s,s->focus);
    int n=2+panel;
    bool done=s->note==SD_SOLVED;
    bool wrong=s->note==SD_WRONG_WIRE || s->phase==SD_RESULT;
    ink_t signal=done?GREEN:wrong?RED:p->accent;
    unsigned remaining=s->note_ms>v->snapshot_age?s->note_ms-v->snapshot_age:0;
    int duration=s->note==SD_WRONG_WIRE?SD_MISTAKE_MS:SD_FLASH_MS;
    int elapsed=hi(0,duration-(int)remaining);
    if(!done && s->phase==SD_PLAY) {
        box(p,29,141,108,52,10,p->panel);
        chevron(p,48,167,-1,7,3,p->accent);
        label(p,66,167,18,WHITE,"返回");
    } else {
        disk(p,58,166,14,signal);
        if(done) tick(p,58,166,9,INK);
        else {
            line(p,52,160,64,172,3,WHITE);
            line(p,52,172,64,160,3,WHITE);
        }
    }
    center(p,240,166,21,IVORY,n==3?"三线面板":"四线面板");
    disk(p,367,166,5,signal);
    glow(p,367,166,15,signal,60);
    right(p,433,166,17,done||wrong?signal:p->soft,done?"已完成":wrong?"剪错了":"待处理");
    rim(p,25,198,430,215,17,2,done||wrong?signal:p->line,done?0x19382d:p->panel);
    bool dragging=false;
    for(int i=0;i<n;i++) {
        int y=wire_y(panel,i);
        bool cut=(s->cut[s->focus-1]&(1u<<i))!=0;
        bool hot=t->down && !t->cancelled && !done && !cut && t->rows==(1u<<i);
        bool chosen=(done||wrong) && s->last_wire==i+1;
        unsigned color=s->puzzle.wires[panel-1][i];
        ink_t c=insulation[color];
        if(chosen || hot)
            box(p,33,y-23,414,46,10,hot?0x50402a:done?0x29583d:0x57212c);
        box(p,45,y-16,33,33,8,chosen?signal:hot?p->accent:p->dark);
        char id[]={(char)('1'+i),0};
        center(p,61,y,19,hot||chosen?INK:WHITE,id);
        if(cut) {
            int k=chosen?lo(240,elapsed):240;
            int gap=54+34*k/240;
            int bend=5+6*k/240+(k>70 && k<170?4:0);
            cable(p,103,y,268,i%2?2:-2,15,c,gap,bend);
            ink_t flag=chosen && done?GREEN:RED;
            if(chosen && elapsed<180) {
                glow(p,237,y,23,LEMON,168);
                spark(p,237,y,15,IVORY);
            } else {
                disk(p,237,y,14,INK);
                if(chosen && done) tick(p,237,y,9,flag);
                else {
                    line(p,231,y-6,243,y+6,3,flag);
                    line(p,231,y+6,243,y-6,3,flag);
                }
            }
        } else wire(p,103,y,268,hot?0:i%2?-8:8,15,c);
        if(hot) {
            dragging=true;
            int a=hi(102,lo(371,t->start_x)),b=hi(102,lo(371,t->x));
            line(p,a,y,b,y,4,t->armed?LEMON:WHITE);
            spark(p,b,y,11,IVORY);
        }
        center(p,414,y,20,color==SD_BLACK?WHITE:c,color_names[color]);
    }
    if(v->lost || s->note==SD_EARLY) return;
    if(done || wrong) {
        char caption[64];
        snprintf(caption,sizeof caption,"第 %u 条已剪断  ·  %s",s->last_wire,
                 done?(s->solved==3?"准备磁吸":"接线正确"):s->phase==SD_RESULT?"失误已满":"失误 +1");
        center(p,240,439,19,signal,caption);
    } else center(p,240,439,18,dragging?LEMON:p->soft,
                  dragging?(t->armed?"松手剪断":"沿线再划一点"):"从上往下报颜色，沿线短划剪断");
}

/* Indexed by the same rule IDs used for evaluation and the post-game report. */
typedef struct { const char *condition[2], *action; } rule_text_t;
static const rule_text_t rules[SD_RULE_COUNT]={
    [SD_THREE_NO_RED]     = {{"没有红线"},"第 2 条"},
    [SD_THREE_WHITE_END]  = {{"最后一条是白线"},"最后一条"},
    [SD_THREE_BLUES]      = {{"至少 2 条蓝线"},"最后一条蓝线"},
    [SD_THREE_OTHER]      = {{"以上都不符合"},"最后一条"},
    [SD_FOUR_ODD_REDS]    = {{"至少 2 条红线","且编号的最后一位是奇数"},"最后一条红线"},
    [SD_FOUR_YELLOW_END]  = {{"末条是黄线且没有红线"},"第 1 条"},
    [SD_FOUR_ONE_BLUE]    = {{"恰好 1 条蓝线"},"第 1 条"},
    [SD_FOUR_YELLOWS]     = {{"至少 2 条黄线"},"最后一条"},
    [SD_FOUR_OTHER]       = {{"以上都不符合"},"第 2 条"}
};
static int first_rule(unsigned tab) { return tab?SD_FOUR_ODD_REDS:0; }
static int rule_count(unsigned tab) { return tab?SD_RULE_COUNT-SD_FOUR_ODD_REDS:SD_FOUR_ODD_REDS; }
static int rule_top(unsigned tab,int i) { return 148+i*(tab?54:68); }
static int rule_height(unsigned tab) { return tab?52:63; }

static void manual(panel_t *p,const sd_view_t *v)
{
    bool firewall=v->s->mission==SD_FIREWALL,runes=v->s->mission==SD_RUNES;
    int selected_tab=(int)v->touch->tab;
    bool invite=(firewall || runes) && v->s->focus==2 && v->s->note!=SD_SOLVED && !selected_tab && !v->lost;
    for(int i=0;i<2;i++) {
        int x=28+216*i;
        bool active=i==selected_tab;
        rim(p,x,54,208,53,12,2,active?MINT:p->line,active?MINT:p->panel);
        const char *title=v->s->mission==SD_TANDEM?(i?"同步锁":"符文表"):
                            v->s->mission==SD_TACTILE?(i?"脉冲解码":"重力按钮"):
                            i?(runes?"符文表":firewall?"防火墙":"四线规则"):
                            (firewall||runes?"四线规则":"三线规则");
        center(p,x+104,80,21,active?INK:WHITE,title);
    }
    if(v->s->mission==SD_TACTILE) { tp_manual(p,v); return; }
    if(v->s->mission==SD_TANDEM) {
        if(selected_tab) sl_console(p,v);
        else rune_manual(p,v->touch);
        if(v->s->focus && v->s->focus!=selected_tab+1 && v->s->note!=SD_SOLVED && !v->lost) {
            int x=v->s->focus==2?416:201;
            disk(p,x,80,5,MINT);
            glow(p,x,80,18,MINT,140);
        }
        return;
    }
    if(firewall && selected_tab) { fw_blueprint(p,v); return; }
    if(runes && selected_tab) { rune_manual(p,v->touch); return; }
    if(invite) { disk(p,416,80,5,MINT); glow(p,416,80,18,MINT,140); }
    int tab=firewall||runes?1:selected_tab;
    label(p,35,127,17,p->soft,"从上往下，选首条符合的规则");
    right(p,445,127,16,p->accent,"点按标记");
    for(int i=0;i<rule_count(tab);i++) {
        int top=rule_top(tab,i),h=rule_height(tab),y=top+h/2;
        bool selected=v->touch->bookmark[selected_tab]==(unsigned)i+1;
        rim(p,26,top,428,h,11,selected?2:1,selected?MINT:p->line,selected?0x10494b:p->panel);
        disk(p,51,y,15,selected?MINT:p->line);
        if(selected) tick(p,51,y,9,INK);
        else {
            char index[]={(char)('1'+i),0};
            center(p,51,y,17,WHITE,index);
        }
        const rule_text_t *text=&rules[first_rule(tab)+i];
        if(text->condition[1]) {
            label(p,78,y-11,18,IVORY,text->condition[0]);
            label(p,78,y+10,18,LEMON,text->condition[1]);
        } else label(p,78,y,19,IVORY,text->condition[0]);
        block(p,320,y-13,1,26,selected?TEAL:p->line);
        center(p,386,y,19,MINT,text->action);
    }
    if(invite) center(p,240,442,17,MINT,runes?"搭档已打开符文，点「符文表」查找图形":"搭档已进地图，点「防火墙」查看图纸");
    else if(!v->lost && (v->s->note==SD_IDLE || v->s->note==SD_SOLVED))
        center(p,240,442,17,p->soft,tab?"编号在现场端顶部，请搭档报出最后一位":"请搭档从上到下报出颜色");
}

static void time_string(char *buf,size_t len,uint32_t ms)
{
    snprintf(buf,len,"%02u:%02u.%02u",(unsigned)(ms/60000),
             (unsigned)(ms/1000)%60,(unsigned)(ms/10)%100);
}

static void review(panel_t *p,const sd_state_t *s)
{
    bool failed=s->result==SD_STRIKES;
    bool at_vent=s->solved==3;
    unsigned module=s->focus;
    if(!module || (s->solved&(1u<<(module-1)))) module=(s->solved&1)?2:1;
    char title[64];
    if(at_vent) {
        vent_review(p,s);
        return;
    }
    if(s->mission==SD_TACTILE) { tp_review(p,s,module); return; }
    if(module==sd_rune_slot(s->mission)) {
        rune_review(p,s);
        return;
    }
    if(s->mission==SD_TANDEM) {
        center(p,240,266,18,RED,failed?"碰到红区":"双轴同步锁超时");
        center(p,240,307,19,IVORY,"现场端报红区，专家端指挥对准绿框");
        center(p,240,347,18,MINT,"停稳后一起倒数，在 650 毫秒内按同步");
        return;
    }
    module=sd_wire_panel(s,module);
    if(!module) {
        bool laser=s->fw.last_hit==SD_HIT_LASER;
        center(p,240,269,18,RED,!failed?"防火墙超时":laser?"碰到激光":"撞上隐藏墙");
        center(p,240,308,19,IVORY,laser?"现场端看红光，专家端看墙":"先说清机器人和闸门的相对位置");
        center(p,240,347,19,MINT,laser?"等红光离开后再穿过巡逻区":"走出门格后再松手");
        return;
    }
    sd_choice_t choice=sd_choice(&s->puzzle,module);
    unsigned row=choice.rule-first_rule(module-1)+1;
    snprintf(title,sizeof title,"%s   /   规则 %u   /   编号 %s",module==1?"三线":"四线",
             row,s->puzzle.serial);
    center(p,240,267,18,RED,title);
    const rule_text_t *text=&rules[choice.rule];
    snprintf(title,sizeof title,"%s%s",text->condition[0],text->condition[1]?text->condition[1]:"");
    center(p,240,307,19,IVORY,title);
    if(failed) snprintf(title,sizeof title,"选了第 %u 条，应选第 %u 条",s->last_wire,choice.number);
    else snprintf(title,sizeof title,"应选第 %u 条",choice.number);
    center(p,240,346,20,MINT,title);
}

static void result(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool win=s->result==SD_CLEAR;
    ink_t c=win?GREEN:RED;
    char time[28];
    time_string(time,sizeof time,s->elapsed);
    if(p->agent) {
        center(p,240,90,40,c,win?"拆弹成功":s->result==SD_TIMEOUT?"时间耗尽":"失误过多");
        if(win) {
            robot(p,240,227,false,true);
            for(int i=0;i<8;i++) {
                int x=48+(i*41)%98+(i%2)*277,y=141+((int)p->now/18+61*i)%173;
                line(p,x,y,x+6,y+5,4,i%3==0?RED:i%3==1?MINT:LEMON);
            }
        } else {
            core(p,240,225,RED);
            disk(p,240,225,38,0x40141c);
            line(p,224,209,256,241,9,RED);
            line(p,256,209,224,241,9,RED);
        }
        char summary[64];
        snprintf(summary,sizeof summary,"用时 %s   /   失误 %u 次",time,s->strikes);
        center(p,240,354,20,IVORY,summary);
    } else {
        center(p,240,win?93:79,win?31:26,IVORY,win?"任务复盘":s->result==SD_TIMEOUT?"超时复盘":"失误复盘");
        const char *const title[]={s->mission==SD_TANDEM?"古代符文":s->mission==SD_TACTILE?"重力按钮":sd_wire_panel(s,1)==2?"四线面板":"三线面板",
            s->mission==SD_TANDEM?"双轴同步锁":s->mission==SD_TACTILE?"触觉脉冲":s->mission==SD_RUNES?"古代符文":s->mission==SD_FIREWALL?"激光防火墙":"四线面板","磁吸对接"};
        for(int i=0;i<3;i++) {
            int y=win?145+i*61:119+i*44;
            bool done=i==2?win:(s->solved&(1u<<i))!=0;
            uint32_t spent=i==2?s->elapsed-s->split[0]-s->split[1]:s->split[i];
            label(p,46,y,19,WHITE,title[i]);
            /* Keep the centisecond splits additive while preserving the raw milliseconds. */
            uint32_t shown=i==2 && win?(s->elapsed/10-s->split[0]/10-s->split[1]/10)*10:spent;
            time_string(time,sizeof time,shown);
            right(p,434,y,18,done?MINT:STEEL,done?time:"未完成");
            box(p,46,y+21,388,8,4,p->line);
            if(done) box(p,46,y+21,hi(6,(int)(388*spent/hi(1,s->elapsed))),8,4,i==2?LEMON:MINT);
        }
        if(win) center(p,240,347,19,c,"合作完成，两端同步");
        else review(p,s);
    }
    if(s->docked) {
        button(p,v,39,387,167,58,"回大厅",false);
        button(p,v,218,387,223,58,"再来一局",true);
    } else {
        box(p,38,387,404,58,13,p->panel);
        center(p,240,416,20,p->accent,"重新吸合后可再来一局");
    }
}

void sd_render_view(uint16_t *fb,size_t stride,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool agent=s->agent==v->device;
    panel_t panel={fb,(int)stride,agent?AMBER:MINT,agent?0xb44a20:0x138184,agent?0x252e3a:0x102f41,
        agent?0xc1cad6:0xabcbd7,agent?0x424d5d:0x245064,agent?0x101621:0x081b2b,v->now,agent};
    panel_t *p=&panel;
    backdrop(p,230);
    /* The final cut is still visible while the real docking window opens. */
    bool show_sync=!agent && s->mission==SD_TANDEM && s->phase==SD_VENT && s->focus==2 && v->touch->tab==1;
    bool show_cut=(agent || show_sync) && s->focus && s->note_ms &&
        ((s->phase==SD_VENT && s->note==SD_SOLVED) ||
         (s->phase==SD_RESULT && s->result==SD_STRIKES));
    bool map=(s->phase==SD_PLAY || show_cut) && s->mission==SD_FIREWALL &&
        (agent?s->focus==2:v->touch->tab==1);
    switch(show_cut?SD_PLAY:s->phase) {
        case SD_PAIR: pair_screen(p,v); break;
        case SD_LOBBY: case SD_ARMED: lobby(p,v); break;
        case SD_PLAY:
            if(agent) {
                casing(p,&s->puzzle,v->lost);
                hud(p,s);
                if(map) fw_field(p,v);
                else if(s->mission==SD_TACTILE && s->focus) tp_field(p,v);
                else if(s->focus && s->focus==sd_rune_slot(s->mission)) rune_field(p,v);
                else if(s->mission==SD_TANDEM && s->focus==2) sl_console(p,v);
                else if(s->focus) wiring(p,v); else deck(p,s);
            } else {
                header(p,v,s->mission==SD_TANDEM?"同步控制台":s->mission==SD_TACTILE?"感应手册":s->mission==SD_RUNES?"符文手册":s->mission==SD_FIREWALL?"协作支援":"接线手册");
                manual(p,v);
            }
            break;
        case SD_VENT: header(p,v,"磁吸放电"); vent(p,v); break;
        case SD_RESULT:
            if(s->result==SD_CLEAR && s->note_ms) {
                header(p,v,"磁吸放电");
                vent(p,v);
            } else {
                header(p,v,"行动结束");
                result(p,v);
            }
            break;
    }
    const char *notice=NULL;
    if(v->lost) notice="连接中断，等待搭档";
    else if(s->note==SD_WRONG_WIRE && !agent) notice="接线错误，请重新核对";
    else if(s->note==SD_WRONG_RUNE && !agent) notice="符文顺序错误，请核对后继续";
    else if(s->note==SD_OVERLOAD && !agent && !v->touch->tab) notice="碰到红区，请切到同步锁";
    else if(s->note==SD_TACTILE_MISS && !agent) notice=s->focus==1?"按钮操作失误，请重新核对":"频段不符，请核对三拍和两项加成";
    else if(s->note==SD_EARLY) notice="还有模块未完成，请分开";
    if(notice && !map && !(sd_in_map(s) && !agent && !v->lost)) {
        /* Use the footer, leaving all wire rows and the expert's table readable. */
        bool footer=s->phase==SD_PLAY || show_cut || s->phase==SD_VENT;
        int y=footer?418:379;
        int h=footer?41:74;
        box(p,25,y-2,430,h+5,10,p->dark);
        rim(p,29,y,422,h,12,2,RED,0x401d2b);
        center(p,240,y+h/2,19,IVORY,notice);
    }
}

/* Test the non-clock parts before choosing a partial HUD update. */
static bool same_scene(const sd_view_t *v,const sd_view_t *old)
{
    const sd_state_t *a=v->s,*b=old->s;
    return v->device==old->device && v->lost==old->lost &&
        a->phase==b->phase && a->agent==b->agent && a->round==b->round &&
        a->seed==b->seed && a->mission==b->mission && a->solved==b->solved && a->vents==b->vents &&
        a->strikes==b->strikes && a->focus==b->focus && a->note==b->note &&
        a->last_wire==b->last_wire && a->cut[0]==b->cut[0] && a->cut[1]==b->cut[1] &&
        a->rune_step==b->rune_step && a->rune_wrong==b->rune_wrong &&
        (a->mission!=SD_TANDEM || sl_same_view(a,b)) &&
        (a->mission!=SD_TACTILE || a->agent!=v->device ||
         (a->tp.roll==b->tp.roll && a->tp.pitch==b->tp.pitch && a->tp.pressed==b->tp.pressed &&
          a->tp.tilt_unavailable==b->tp.tilt_unavailable &&
          a->tp.hold_ms==b->tp.hold_ms && a->tp.band==b->tp.band && a->tp.error==b->tp.error &&
          !!a->tp.play_ms==!!b->tp.play_ms && a->tp.playback==b->tp.playback)) &&
        a->retry_dock==b->retry_dock && a->can_snap==b->can_snap && a->docked==b->docked &&
        memcmp(v->touch,old->touch,sizeof *v->touch)==0 && fw_same_view(v,old);
}

sd_draw_t sd_render_update(uint16_t *fb,size_t stride,const sd_view_t *v,const sd_view_t *previous)
{
    const sd_state_t *s=v->s;
    if(previous && (s->phase==SD_PLAY || s->phase==SD_VENT) && same_scene(v,previous)) {
        if(s->phase==SD_PLAY && s->agent!=v->device) return SD_DRAW_NONE;
        if((s->phase==SD_PLAY && s->note!=SD_SOLVED && s->note!=SD_WRONG_WIRE) ||
           (s->phase==SD_VENT && s->can_snap && s->note!=SD_SOLVED)) {
            uint32_t ms=s->phase==SD_VENT?vent_ms(v):s->remaining;
            uint32_t old=s->phase==SD_VENT?vent_ms(previous):previous->s->remaining;
            if((ms+99)/100==(old+99)/100) return SD_DRAW_NONE;
            panel_t panel={.fb=fb,.pitch=(int)stride};
            block(&panel,SD_CLOCK_X,SD_CLOCK_Y,SD_CLOCK_W,SD_CLOCK_H,0x080f16);
            hud_clock(&panel,s,ms);
            return SD_DRAW_CLOCK;
        }
    }
    sd_render_view(fb,stride,v);
    return SD_DRAW_FULL;
}

static bool inside(int x,int y,int x0,int y0,int w,int h)
{
    return x>=x0 && x<x0+w && y>=y0 && y<y0+h;
}

enum { CUT_TRAVEL=36, CUT_START_BAND=28, CUT_HOLD_BAND=30 };

/* Only geometry belongs here. Let the game resolve hidden walls, gates and lasers. */
static int map_direction(int from,int to)
{
    int dx=to%FW_SIDE-from%FW_SIDE,dy=to/FW_SIDE-from/FW_SIDE;
    if(abs(dx)+abs(dy)!=1) return -1;
    if(dx) return dx>0?FW_RIGHT:FW_LEFT;
    return dy>0?FW_DOWN:FW_UP;
}

static uint8_t rows_at(unsigned module,int y,int band)
{
    uint8_t mask=0;
    for(int i=0;i<(int)module+2;i++)
        if(abs(y-wire_y(module,i))<=band) mask|=(uint8_t)(1u<<i);
    return mask;
}

int sd_gesture(sd_touch_t *t,const sd_state_t *s,bool agent,int x,int y,bool down,uint8_t *value)
{
    t->x=x; t->y=y;
    unsigned panel=s->phase==SD_PLAY && agent?sd_wire_panel(s,s->focus):0;
    bool map=s->phase==SD_PLAY && s->mission==SD_FIREWALL && (agent?s->focus==2:t->tab==1);
    bool press=down && !t->down;
    if(press) {
        t->start_x=x;
        t->start_y=y;
        t->down_phase=s->phase;
        t->down_focus=s->focus;
        t->start_pos=s->fw.pos;
        t->start_strikes=s->strikes;
        t->cancelled=false;
        t->armed=false;
        t->rows=0;
        if(panel && inside(x,y,80,198,320,215) && s->note!=SD_SOLVED)
            t->rows=rows_at(panel,y,CUT_START_BAND);
    }
    bool release=t->down && !down;
    t->down=down;
    int dx=abs(x-t->start_x),dy=abs(y-t->start_y);
    if(t->down_phase!=s->phase || (agent && t->down_focus!=s->focus) ||
       !inside(x,y,0,0,480,480)) t->cancelled=true;
    if(t->held) {
        if(!down || !map || !sd_in_map(s) || t->cancelled || fw_button_at(x,y)!=t->held) {
            t->held=0;
            t->cancelled=true;
            *value=FW_SHUT;
            return SD_GATE;
        }
        return -1;
    }
    if(map && !agent && press && sd_in_map(s)) {
        unsigned gate=fw_button_at(x,y);
        if(gate && !s->fw.gate && !s->fw.cool_ms[gate-1]) {
            *value=t->held=(uint8_t)gate;
            return SD_GATE;
        }
    }
    if(s->phase==SD_PLAY && s->mission==SD_TACTILE) {
        int op;
        if(tp_gesture(t,s,agent,press,release,&op,value)) return op;
    }
    if(s->phase==SD_PLAY && s->mission==SD_TANDEM && (agent?s->focus==2:t->tab==1)) {
        int op;
        if(sl_gesture(t,s,agent,press,release,&op,value)) return op;
    }
    unsigned rune_slot=sd_rune_slot(s->mission);
    if(s->phase==SD_PLAY && rune_slot && (agent?s->focus:t->tab+1)==rune_slot) {
        int target=rune_target(agent,t->start_x,t->start_y);
        if(target>=0) {
            if(rune_target(agent,x,y)!=target || (agent && (s->note==SD_WRONG_RUNE || s->note==SD_SOLVED)))
                t->cancelled=true;
            if(!release || t->cancelled) return -1;
            if(!agent) {
                unsigned glyph=rune_at(target/RUNE_ROWS,target%RUNE_ROWS);
                t->rune_marks=rune_toggle(t->rune_marks,glyph);
                return -1;
            }
            *value=(uint8_t)target;
            return SD_RUNE;
        }
    }
    unsigned start=map?fw_cell_at(agent,t->start_x,t->start_y):FW_NO_CELL;
    if(start!=FW_NO_CELL) {
        unsigned cell=fw_cell_at(agent,x,y);
        if(cell==FW_NO_CELL || (agent && cell!=start)) t->cancelled=true;
        if(!agent) {
            if(release && !t->cancelled) t->pin=t->pin==cell+1?0:(uint8_t)(cell+1);
            return -1;
        }
        int direction=map_direction(t->start_pos,start);
        t->armed=!t->cancelled && direction>=0 && sd_in_map(s) &&
                 t->start_pos==s->fw.pos && t->start_strikes==s->strikes;
        if(!release || !t->armed) return -1;
        *value=(uint8_t)direction;
        return SD_MOVE;
    }
    if(panel && t->rows) {
        /* A boundary start may settle into either row, never switch rows.
           A swipe may leave the wire horizontally but not hit its neighbour. */
        t->rows&=rows_at(panel,y,CUT_HOLD_BAND);
        if(!t->rows) t->cancelled=true;
        bool single=t->rows && !(t->rows&(t->rows-1));
        if(single && (s->cut[s->focus-1]&t->rows)) t->cancelled=true;
        t->armed=!t->cancelled && single && dx>=CUT_TRAVEL && dx>=2*dy;
        if(!release || !t->armed) return -1;
        for(unsigned i=0;i<panel+2;i++) if(t->rows==(1u<<i)) {
            *value=(uint8_t)(i+1);
            return SD_SWIPE;
        }
        return -1;
    }
    if(dy>=26) t->cancelled=true;
    if(!release || t->cancelled) return -1;
    if(dx>24 || dy>24) return -1;
    switch(s->phase) {
        case SD_LOBBY:
            if(inside(x,y,40,381,164,64)) return SD_SWAP;
            if(inside(x,y,216,381,224,64)) {
                *value=!(s->ready&(1u<<(agent?s->agent:1-s->agent)));
                return SD_READY;
            }
            if(agent && (inside(x,y,44,137,72,74)||inside(x,y,364,137,72,74))) {
                *value=x<240;
                return SD_MISSION;
            }
            break;
        case SD_ARMED:
            if(inside(x,y,128,383,224,59)) { *value=0;return SD_READY; }
            break;
        case SD_PLAY:
            if(agent) {
                if(s->focus && inside(x,y,29,141,108,52)) return SD_BACK;
                if(!s->focus) for(int i=0;i<2;i++) {
                    if(inside(x,y,29+i*217,200,205,185)) { *value=i+1;return SD_OPEN; }
                }
            } else {
                for(int i=0;i<2;i++) if(inside(x,y,28+216*i,54,208,53)) t->tab=i;
                if(s->mission==SD_TACTILE || s->mission==SD_TANDEM) break;
                bool mixed=sd_wire_panel(s,2)==0;
                if(mixed && t->tab) break;
                unsigned rules_tab=mixed?1:t->tab;
                for(int i=0;i<rule_count(rules_tab);i++) {
                    if(!inside(x,y,26,rule_top(rules_tab,i),428,rule_height(rules_tab))) continue;
                    unsigned *mark=&t->bookmark[t->tab];
                    *mark=*mark==(unsigned)i+1?0:(unsigned)i+1;
                }
            }
            break;
        case SD_VENT: break; /* Both tables are read-only. */
        case SD_RESULT:
            if(s->note_ms || !s->docked) return -1;
            if(inside(x,y,39,387,167,58)) return SD_HOME;
            if(inside(x,y,218,387,223,58)) return SD_RETRY;
            break;
    }
    return -1;
}
