// SPDX-License-Identifier: Apache-2.0
#include "paint.h"
#include "operations_view.h"
#include "../snap_link/include/snap_wireless.h"
#include "firewall_view.h"
#include "rune_view.h"
#include "tactile_view.h"
#include "sync_view.h"
#include "maze_view.h"
#include "vent_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool calibrated(const sd_view_t *v)
{
    return v->hardware?v->calibration==SNAP_CAL_READY:v->calibration!=SNAP_CAL_FAILED && v->now>=SD_CAL_MS;
}

/* A single lamp is a puzzle clue. Keep link status a distinct silhouette. */
static void signal_bars(panel_t *p,int x,int y,bool lost)
{
    for(int i=0;i<3;i++) box(p,x+i*7,y+2-i*5,5,6+5*i,2,lost?SD_DANGER:MINT);
}

static uint32_t manual_clock_ms(const sd_view_t *v)
{
    uint32_t age=v->lost?0:v->snapshot_age;
    return v->s->remaining>age?v->s->remaining-age:0;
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
        label(p,84,y,18,c,p->agent?"现场端":"专家端");
        line(p,156,y-8,156,y+8,2,p->line);
        if(!p->agent && s->phase==SD_PLAY && !sd_in_maze(s) && (s->options&SD_SHOW_TIME)) {
            uint32_t ms=manual_clock_ms(v);
            timer_mmss(p,181,18,ms,14,timer_ink(ms));
        } else label(p,169,y,18,WHITE,text);
    }
    if(s->phase==SD_PAIR) {
        ink_t link=v->lost || (!calibrated(v) && v->wireless_ms)?SD_DANGER:c;
        right(p,429,y,15,link,calibrated(v)?"校准完成":v->wireless_ms?"校准异常":"校准中");
        int x=calibrated(v) || v->wireless_ms?349:365;
        disk(p,x,y,4,link); glow(p,x,y,11,link,65);
    } else {
        const char *state=v->lost?"断线":s->manual?"无线":s->docked?"已吸合":"在线";
        right(p,398,y,15,v->lost?SD_DANGER:p->soft,state);
        signal_bars(p,406,y,v->lost);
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
    box(p,x,y+2,w,h,13,primary?p->shade:SD_KEY_REST);
    rim(p,x,top,w,h-3,12,2,primary?mix(p->accent,IVORY,92):p->line,face);
    center(p,x+w/2,top+h/2-2,w<166?20:23,primary?INK:WHITE,copy);
}

static void pair_screen(panel_t *p,const sd_view_t *v)
{
    header(p,v,"");
    logo(p);
    robot(p,240,242,v->device!=0,false);
    if(v->wireless_ms) {
        bool searching=v->wireless_ms>SW_HOLD;
        center(p,240,355,19,calibrated(v)?IVORY:LEMON,searching?"请搭档也长按无线组队":
               calibrated(v)?"吸合组队，或两人分别长按":"分开放平，点机器人重新校准");
        rim(p,71,384,338,65,13,2,p->accent,p->panel);
        center(p,240,412,20,p->accent,searching?"正在寻找搭档":"无线组队   ·   长按 1.5 秒");
        int w=298*lo(SW_HOLD,(int)v->wireless_ms)/SW_HOLD;
        box(p,91,433,298,5,2,p->line);
        if(w) box(p,91,433,w,5,2,p->accent);
        return;
    }
    if(!calibrated(v)) {
        if(v->hardware && v->calibration!=SNAP_CAL_CALIBRATING) {
            center(p,240,393,18,SD_DANGER,"校准异常，请分开后点按重试");
            return;
        }
        center(p,240,388,22,IVORY,"请将两台设备分开放平");
        box(p,122,421,236,7,3,p->line);
        box(p,122,421,v->hardware?hi(10,(int)(p->now%1200)*236/1200):236*(int)p->now/SD_CAL_MS,7,3,p->accent);
        return;
    }
    center(p,240,383,28,IVORY,"靠近搭档，吸合组队");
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

typedef struct {
    const char *category,*mission,*desk,*brief;
} lobby_card_t;

static const lobby_card_t lobby_cards[SD_FREE+1]={
    [SD_TRAINING]={"新手任务","接线初训","接线手册","接线初训   ·   三线与四线规则"},
    [SD_RUSH]={"限时挑战","极速接线","接线手册","极速接线   ·   三线与四线规则"},
    [SD_FIREWALL]={"双人协作","防火墙突围","协作支援","防火墙突围   ·   四线规则与地图"},
    [SD_RUNES]={"图形传讯","符文密语","符文手册","符文密语   ·   四线规则与符文表"},
    [SD_TACTILE]={"感应训练","触觉脉冲","感应手册","触觉脉冲   ·   重力按钮与脉冲解码"},
    [SD_TANDEM]={"同步行动","双轴同步锁","同步控制台","古代符文   ·   双轴同步锁"},
    [SD_HYBRID]={"感应协作","混合行动","混合支援",""},
    [SD_RELAY]={"联合挑战","极限协同","协同控制台",""},
    [SD_CRISIS]={"全面行动","全盘危机","联合控制台",""},
    [SD_CRITICAL]={"极限协作","临界质量","联合控制台",""},
    [SD_FINAL]={"零失误终关","零失误传奇","终关控制台",""},
    [SD_FREE]={"自由模式","自由挑战","挑战手册",""}
};

static void module_icon(panel_t *p,sd_module_t kind,int x,int y,ink_t c)
{
    if(kind==MOD_RUNES) spark(p,x,y,13,c);
    else if(kind==MOD_FOUR || kind==MOD_FIVE) for(int j=-1;j<=1;j++) wire(p,x-13,y+j*9,26,j*2,4,c);
    else if(kind==MOD_GRAVITY) {
        disk(p,x,y,13,c);
        disk(p,x,y,9,p->dark);
        disk(p,x+3,y-3,4,IVORY);
    } else if(kind==MOD_PULSE) for(int j=-2;j<=2;j++) {
        int h=j==0?13:(j&1)?8:4;
        box(p,x+6*j-2,y-h,4,h*2,2,c);
    } else if(kind==MOD_FIREWALL) {
        for(int j=-1;j<=1;j++) line(p,x-12,y+8*j+4,x+12,y+8*j-4,3,c);
    } else if(kind==MOD_MAZE) {
        line(p,x-15,y-2,x+5,y-14,3,SD_OBJ_RED);
        line(p,x-5,y+14,x+15,y+2,3,SD_OBJ_RED);
        disk(p,x,y,5,IVORY);
    } else {
        disk(p,x,y,11,c);
        disk(p,x,y,8,p->dark);
        for(int d=-1;d<=1;d+=2) {
            block(p,x+d*12-4,y-1,9,3,c);
            block(p,x-1,y+d*12-4,3,9,c);
        }
    }
}

static void grid_emblem(panel_t *p,unsigned deck)
{
    int n=(int)sd_slots(deck);
    for(int i=0;i<n;i++) {
        int x=n==3 && i==2?240:215+50*(i%2),y=n==2?172:147+50*(i/2);
        rim(p,x-22,y-22,44,44,9,2,p->line,p->dark);
        module_icon(p,sd_module(deck,i+1),x,y,i==0?LEMON:i==1?CYAN:i==2?SD_OBJ_RED:MINT);
    }
}

/* Five-point medals remain legible at the small lobby size. */
static void medal(panel_t *p,int x,int y,int radius,ink_t color)
{
    static const int8_t tip[10][2]={{0,-100},{28,-37},{96,-31},{44,13},{59,81},
                                     {0,48},{-59,81},{-44,13},{-96,-31},{-28,-37}};
    for(int i=0;i<10;i++) {
        int j=(i+1)%10;
        tri(p,x,y,x+radius*tip[i][0]/100,y+radius*tip[i][1]/100,
            x+radius*tip[j][0]/100,y+radius*tip[j][1]/100,color);
    }
}

static void rating(panel_t *p,int x,int y,int radius,unsigned stars)
{
    for(unsigned i=0;i<3;i++,x+=2*radius+5) {
        bool lit=i<stars;
        if(lit && radius>10) glow(p,x,y,21,LEMON,58);
        medal(p,x,y+(lit?1:0),radius+1,lit?AMBER:mix(p->line,p->soft,105));
        medal(p,x,y,lit?radius:radius-3,lit?LEMON:p->dark);
    }
}

static void time_string(char *buf,size_t len,uint32_t ms);

static void lobby_scores(panel_t *p,const sd_view_t *v,bool other)
{
    const char *status=other?"搭档已就绪":"等待搭档准备";
    ink_t c=other?GREEN:p->soft;
    if(v->s->maze.practice || v->s->mission==SD_FREE) {
        disk(p,156,346,5,c);
        label(p,173,346,18,c,status);
        return;
    }
    const sd_score_t *score=&v->score;
    rating(p,52,346,10,score->best_stars);
    if(score->best_cs) {
        char time[20];
        time_string(time,sizeof time,score->best_cs*10u);
        label(p,124,346,16,p->soft,"最佳");
        label(p,165,346,18,IVORY,time);
    } else {
        label(p,126,346,17,p->soft,"暂无纪录");
    }
    block(p,276,335,1,22,p->line);
    disk(p,301,346,5,c);
    label(p,317,346,18,c,status);
}

static const char *const short_tab[]={
    "", "三线", "四线", "五线", "符文", "重力", "脉冲", "防火墙", "同步锁", "迷宫"
};

static const char *const tier_name[]={"简单","中等","困难"};
static const ink_t tier_color[]={SD_TIER_EASY,SD_TIER_MEDIUM,SD_TIER_HARD};

static void lineup(panel_t *p,unsigned mission)
{
    int n=(int)sd_slots(mission);
    int step=n==4?66:n==3?84:104;
    for(int i=0;i<n;i++) {
        sd_difficulty_t tier=sd_tier(mission,i+1);
        ink_t c=tier_color[tier];
        int x=240+(2*i+1-n)*step/2;
        rim(p,x-step/2+3,125,step-6,98,12,2,mix(p->line,c,100),mix(p->dark,c,17));
        /* One, two or three chevrons show only the tier, including in grayscale. */
        for(int j=0;j<=(int)tier;j++) {
            int y=151-5*(int)tier+10*j;
            line(p,x-13,y+7,x,y,5,c);
            line(p,x,y,x+13,y+7,5,c);
        }
        center(p,x,198,SD_TYPE_BODY,c,tier_name[tier]);
    }
}

static void briefing(char *out,size_t size,const sd_state_t *s)
{
    unsigned layout=sd_deck(s);
    size_t used=0;
    for(unsigned i=1;i<=sd_slots(layout);i++) {
        int n=snprintf(out+used,size-used,"%s%s",i==1?"":"  ·  ",short_tab[sd_module(layout,i)]);
        if(n<0 || (size_t)n>=size-used) return;
        used+=(size_t)n;
    }
}

static void lobby(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool ready=s->ready&(1u<<v->device),other=s->ready&(1u<<(1-v->device));
    bool armed=s->phase==SD_ARMED;
    unsigned level=s->maze.practice?0:sd_level(s->mission);
    bool random=level && sd_random_mission(s->mission);
    if(s->menu) {
        header(p,v,s->menu==SD_SETUP?"双机设置":s->menu==SD_POOL_EDIT?"自由组题":"输入挑战码");
        ops_draw(p,v);
        return;
    }
    header(p,v,armed?"双人就绪":"任务大厅");
    if(armed) {
        if(s->manual) {
            center(p,240,131,38,IVORY,"无线组队成功");
            center(p,240,223,23,p->accent,"双方就绪，自动开局");
            center(p,240,316,18,p->soft,"最后向屏幕边缘滑动放电");
            return;
        }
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
        if(s->maze.practice) center(p,240,334,22,p->accent,"分开后放平，再吸合回大厅");
        else if(level) center(p,240,334,20,p->accent,random?"确认分离后抽取模块并开始计时":"确认分离后显示模块并开始计时");
        else {
            char task[64];
            snprintf(task,sizeof task,"%s  ·  分开后开始计时",lobby_cards[s->mission].mission);
            center(p,240,334,20,p->accent,task);
        }
        if(s->docked) button(p,v,128,383,224,59,"取消准备",false);
        else box(p,100,405,lo(280,(int)s->apart_ms*280/SD_SEPARATE_MS),8,4,p->accent);
        return;
    }
    rim(p,31,64,418,249,22,2,p->line,p->panel);
    ops_shortcuts(p,v);
    const lobby_card_t *card=&lobby_cards[s->mission];
    char summary[80];
    if(level) snprintf(summary,sizeof summary,"%02u  /  %s",level,random?"随机组合":"教学任务");
    else snprintf(summary,sizeof summary,"加练  /  限时挑战");
    if(s->mission==SD_FREE) {
        char code[5];
        sd_format_code(code,s->seed,4);
        snprintf(summary,sizeof summary,"挑战码   %s",code);
    }
    center(p,240,92,18,p->accent,s->maze.practice?"红外迷宫练习":summary);
    if(s->maze.practice) mz_selection(p,s->maze.map);
    if(p->agent) {
        if(level) lineup(p,s->mission);
        else if(s->mission==SD_FREE) grid_emblem(p,sd_deck(s));
        else if(!s->maze.practice) {
            rim(p,153,124,174,97,15,4,INK,0x38414c);
            rim(p,162,132,156,80,9,2,0x5e6a76,0x151d27);
            for(int i=0;i<3;i++) wire(p,181,148+24*i,118,i==1?-4:5,9,i==0?SD_OBJ_RED:i==1?CYAN:LEMON);
        }
        for(int d=-1;d<=1;d+=2) {
            box(p,240+d*160-24,141,48,62,12,p->dark);
            chevron(p,240+d*160,172,d,9,4,p->accent);
        }
    } else if(level) {
        lineup(p,s->mission);
    } else if(!s->maze.practice) {
        for(int i=-1;i<=1;i+=2) {
            for(int j=0;j<3;j++) block(p,240+i*123-14,154+16*j,28,2,p->line);
            spark(p,240+i*96,155+i*21,7,p->accent);
        }
        book(p,240,171);
    }
    const char *title=level?(random?card->mission:"双人训练"):p->agent?card->mission:card->desk;
    if(!s->maze.practice) center(p,240,249,28,IVORY,title);
    snprintf(summary,sizeof summary,"%u 秒    /    %u 个模块    /    %u 次失误",
             (unsigned)(sd_limit_ms(s)/1000),sd_slots(sd_deck(s)),(unsigned)sd_max_strikes(s));
    if(!p->agent && s->mission==SD_FREE) briefing(summary,sizeof summary,s);
    if(!p->agent && level) snprintf(summary,sizeof summary,"%s",
        s->manual?(random?"双方就绪后随机抽取模块":"双方就绪后显示模块"):
        random?"双方就绪，拉开后随机抽取模块":"双方就绪，拉开后显示模块");
    if(!s->maze.practice)
        center(p,240,287,18,p->soft,(p->agent || level || s->mission==SD_FREE)?summary:card->brief);
    lobby_scores(p,v,other);
    button(p,v,40,381,164,64,"交换角色",false);
    button(p,v,216,381,224,64,ready?"取消准备":"准备就绪",!ready);
}

static void hud_clock(panel_t *p,const sd_state_t *s,uint32_t ms)
{
    if(sd_module(sd_deck(s),s->focus)==MOD_GRAVITY && s->phase!=SD_VENT)
        timer_mmss(p,61,73,ms,23,timer_ink(ms));
    else timer(p,46,73,ms,23,timer_ink(ms));
}

static void hud(panel_t *p,const sd_state_t *s)
{
    rim(p,28,57,424,75,14,2,p->line,SD_WELL);
    hud_clock(p,s,s->remaining);
    label(p,211,94,15,STEEL,"剩余时间");
    block(p,282,71,1,48,p->line);
    label(p,302,94,15,STEEL,"失误");
    for(int i=0;i<sd_max_strikes(s);i++) {
        int x=360+i*29;
        disk(p,x,94,10,i<s->strikes?SD_STRIKE:p->line);
        disk(p,x,94,7,i<s->strikes?SD_STRIKE_CORE:SD_STRIKE_HOLE);
        if(i<s->strikes) { line(p,x-3,91,x+3,97,2,WHITE);line(p,x-3,97,x+3,91,2,WHITE); }
    }
}
static const ink_t insulation[SD_COLORS]={SD_OBJ_RED,SD_OBJ_BLUE,SD_OBJ_YELLOW,SD_OBJ_WHITE,SD_OBJ_BLACK};
static const char *const color_names[SD_COLORS]={"红","蓝","黄","白","黑"};

/* A readout chip: a quiet key and a value the player reads aloud. */
static void chip(panel_t *p,int x,int w,const char *key)
{
    rim(p,x,18,w,28,SD_RADIUS_S,1,p->line,sd_role(p->agent)->raised);
    if(key) label(p,x+9,32,SD_TYPE_CAPTION,p->soft,key);
}

static void casing(panel_t *p,const sd_puzzle_t *q,bool lost)
{
    bolt(p,52,32,11,p->accent);
    label(p,68,32,18,p->accent,"现场端");
    /* Values start a fixed gap after their measured key, so nothing touches. */
    int key=18+measure("编号",SD_TYPE_CAPTION);
    enum { SERIAL_X=130, BATTERY_X=273, FRK_X=361 };
    chip(p,SERIAL_X,137,"编号");
    label(p,SERIAL_X+key,32,SD_TYPE_BODY,SD_TEXT,q->serial);
    char count[8];
    snprintf(count,sizeof count,"×%u",(unsigned)q->batteries);
    chip(p,BATTERY_X,82,"电池");
    label(p,BATTERY_X+key,32,SD_TYPE_BODY,SD_TEXT,count);
    chip(p,FRK_X,66,NULL);
    label(p,FRK_X+8,32,SD_TYPE_BODY,SD_TEXT,"FRK");
    int dot=FRK_X+8+measure("FRK",SD_TYPE_BODY)+10;
    disk(p,dot,32,6,q->frk?MINT:p->line);
    if(q->frk) glow(p,dot,32,14,MINT,65);
    else disk(p,dot,32,4,p->dark);
    signal_bars(p,434,32,lost);
}

static const char *const module_name[]={
    "", "三线面板", "四线面板", "五线面板", "古代符文", "重力按钮", "触觉脉冲", "激光防火墙", "双轴同步锁", "红外迷宫"
};
static const char *const tab_name[]={
    "", "三线规则", "四线规则", "五线规则", "符文表", "重力按钮", "脉冲解码", "防火墙", "同步锁", "迷宫"
};

/* Use the same geometry for card rendering and hit testing. */
static int card_x(int i) { return 29+217*(i%2); }
static int card_y(int i,bool compact) { return compact?148+151*(i/2):200; }
static int card_height(bool compact) { return compact?139:185; }

static void thumbnail(panel_t *p,const sd_state_t *s,int i,int x,int y)
{
    sd_module_t kind=sd_module(sd_deck(s),i+1);
    if(kind==MOD_GRAVITY || kind==MOD_PULSE) tp_thumbnail(p,x,y,kind==MOD_PULSE);
    else if(kind==MOD_RUNES) rune_thumbnail(p,x,y);
    else if(kind==MOD_MAZE) mz_thumbnail(p,x,y);
    else if(kind==MOD_SYNC) sl_thumbnail(p,x,y);
    else if(kind==MOD_FIREWALL) fw_thumbnail(p,x,y);
    else {
        int m=(int)sd_wire_panel(s,i+1);
        for(int j=0;j<m+2;j++) {
            bool cut=(s->cut[i]&(1u<<j))!=0;
            int dy=m==3?(j-2)*18:-(m==2?32:24)+j*22;
            cable(p,x-63,y+dy,126,cut?0:j%2?4:-4,8,
                  insulation[s->puzzle.wires[m-1][j]],cut?40:0,cut?4:0);
        }
    }
}

/* The fourth quadrant is a readout. Docking starts automatically. */
static void progress(panel_t *p,const sd_state_t *s)
{
    int x=card_x(3),y=card_y(3,true),done=0;
    rim(p,x,y,205,139,17,1,p->line,SD_WELL);
    for(int i=0;i<3;i++) {
        bool ok=(s->solved&(1u<<i))!=0;
        if(ok) ++done;
        box(p,x+22+i*56,y+62,49,8,4,ok?GREEN:p->line);
    }
    char count[40];
    snprintf(count,sizeof count,"已完成   %d / 3",done);
    center(p,x+102,y+35,22,done?GREEN:IVORY,count);
    center(p,x+102,y+102,18,p->soft,s->manual?"完成后滑动放电":"全部完成后磁吸");
}

static void deck(panel_t *p,const sd_state_t *s)
{
    int n=(int)sd_slots(sd_deck(s));
    bool compact=n>=3,mixed=sd_wire_panel(s,2)==0;
    if(n==3) progress(p,s);
    else if(n==2) center(p,240,167,18,IVORY,mixed?(s->solved?"继续完成另一项任务":"选择拆弹模块"):
                s->solved?"继续完成另一块面板":"选择接线模块");
    for(int i=0;i<n;i++) {
        bool solved=(s->solved&(1u<<i))!=0;
        int x=card_x(i),y=card_y(i,compact),h=card_height(compact);
        rim(p,x,y,205,h,17,2,solved?GREEN:p->line,solved&&compact?SD_FILL_DONE:p->panel);
        int dx=compact?10:17,dy=compact?19:25;
        label(p,x+dx,y+dy,compact?15:18,solved?GREEN:p->accent,i==3?"04":i==2?"03":i?"02":"01");
        sd_module_t kind=sd_module(sd_deck(s),i+1);
        bool locked=kind==MOD_MAZE && s->solved!=(1u<<i)-1;
        if(locked) {
            rim(p,x+90,y+31,25,29,12,4,STEEL,p->panel);
            box(p,x+79,y+45,47,36,7,STEEL);
            disk(p,x+102,y+61,5,p->dark);
            block(p,x+100,y+61,5,11,p->dark);
            center(p,x+102,y+124,15,p->soft,"最后开启");
        } else {
            int light=x+(compact?188:181);
            if(solved) {
                disk(p,light,y+dy,compact?10:11,GREEN);
                tick(p,light,y+dy,compact?6:7,INK);
            } else {
                disk(p,light,y+dy,5,SD_DANGER);
                glow(p,light,y+dy,16,SD_DANGER,80);
            }
            thumbnail(p,s,i,x+102,y+(compact?57:83));
        }
        const char *title=module_name[kind];
        int cy=y+(locked?101:compact?117:154),size=compact?18:22;
        if(!solved && sd_level(s->mission)) {
            sd_difficulty_t tier=sd_difficulty(kind);
            int w=measure(title,size),left=x+102-(w+10+measure(tier_name[tier],SD_TYPE_CAPTION))/2;
            label(p,left,cy,size,IVORY,title);
            label(p,left+w+10,cy,SD_TYPE_CAPTION,tier_color[tier],tier_name[tier]);
        } else center(p,x+102,cy,size,solved?GREEN:IVORY,solved&&!compact?"已完成":title);
    }
    if(!compact && s->note==SD_IDLE)
        center(p,240,431,18,p->soft,mixed?"点开模块，和搭档一起完成两项任务":"点开面板，沿线短划即可剪断");
}

static int wire_y(unsigned module,int i)
{
    return module==1 ? 234+64*i : module==2 ? 226+53*i : 222+42*i;
}

static void wiring(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sd_touch_t *t=v->touch;
    unsigned panel=sd_wire_panel(s,s->focus);
    int n=2+panel;
    bool done=s->note==SD_SOLVED;
    bool wrong=s->note==SD_WRONG_WIRE || s->phase==SD_RESULT;
    ink_t signal=done?GREEN:wrong?SD_DANGER:p->accent;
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
    center(p,240,166,22,IVORY,module_name[panel]);
    disk(p,367,166,5,signal);
    glow(p,367,166,15,signal,60);
    right(p,433,166,18,done||wrong?signal:p->soft,done?"已完成":wrong?"剪错了":"待处理");
    rim(p,25,198,430,215,17,2,done||wrong?signal:p->line,done?SD_FILL_DONE:p->panel);
    bool dragging=false;
    for(int i=0;i<n;i++) {
        int y=wire_y(panel,i);
        bool cut=(s->cut[s->focus-1]&(1u<<i))!=0;
        bool hot=t->down && !t->cancelled && !done && !cut && t->rows==(1u<<i);
        bool chosen=(done||wrong) && s->last_wire==i+1;
        unsigned color=s->puzzle.wires[panel-1][i];
        ink_t c=insulation[color];
        if(chosen || hot)
            box(p,33,y-(n==5?20:23),414,n==5?40:46,10,hot?0x50402a:done?0x29583d:0x57212c);
        box(p,45,y-16,33,33,8,chosen?signal:hot?p->accent:p->dark);
        char id[]={(char)('1'+i),0};
        center(p,61,y,18,hot||chosen?INK:WHITE,id);
        if(cut) {
            int k=chosen?lo(240,elapsed):240;
            int gap=54+34*k/240;
            int bend=5+6*k/240+(k>70 && k<170?4:0);
            cable(p,103,y,268,i%2?2:-2,15,c,gap,bend);
            ink_t flag=chosen && done?GREEN:SD_DANGER;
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
        /* Red text means danger, so the word stays ivory and a swatch shows the hue. */
        rim(p,393,y-7,14,14,3,1,p->line,c);
        label(p,414,y,18,SD_TEXT,color_names[color]);
    }
    if(v->lost || s->note==SD_EARLY) return;
    if(done || wrong) {
        char caption[64];
        snprintf(caption,sizeof caption,"第 %u 条已剪断  ·  %s",s->last_wire,
                 done?(sd_complete(s)?(s->manual?"准备滑动":"准备磁吸"):"接线正确"):s->phase==SD_RESULT?"失误已满":"失误 +1");
        center(p,240,439,18,signal,caption);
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
    [SD_FOUR_OTHER]       = {{"以上都不符合"},"第 2 条"},
    [SD_FIVE_BLACK_ODD]   = {{"最后一条是黑线","且编号的最后一位是奇数"},"第 4 条"},
    [SD_FIVE_RED_YELLOWS] = {{"恰好 1 条红线且至少 2 条黄线"},"第 1 条"},
    [SD_FIVE_NO_BLACK]    = {{"没有黑线"},"第 2 条"},
    [SD_FIVE_OTHER]       = {{"以上都不符合"},"第 1 条"}
};
static int first_rule(unsigned tab) { return tab==2?SD_FIVE_BLACK_ODD:tab?SD_FOUR_ODD_REDS:0; }
static int rule_count(unsigned tab) { return tab==1?5:4; }
static int rule_top(unsigned tab,int i) { return 148+i*(tab==1?54:68); }
static int rule_height(unsigned tab) { return tab==1?52:63; }
static int tab_width(unsigned mission) { return sd_slots(mission)==4?100:sd_slots(mission)==3?136:208; }
static int tab_x(unsigned mission,unsigned i) { return 28+(tab_width(mission)+8)*(int)i; }

static void manual(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    unsigned selected_tab=v->touch->tab,n=sd_slots(sd_deck(s));
    bool compact=n>=3;
    int w=tab_width(sd_deck(s));
    /* In the two-panel wire tutorial the expert has to ask which panel is open. */
    bool invite=(compact || !sd_wire_panel(s,2)) && s->focus && s->focus!=selected_tab+1 &&
                s->note!=SD_SOLVED && !v->lost;
    for(unsigned i=0;i<n;i++) {
        int x=tab_x(sd_deck(s),i);
        bool active=i==selected_tab;
        bool solved=compact && (s->solved&(1u<<i));
        const char *title=(n==4?short_tab:tab_name)[sd_module(sd_deck(s),i+1)];
        rim(p,x,54,w,53,12,2,active?MINT:solved?GREEN:p->line,active?MINT:p->panel);
        center(p,x+w/2-(n==4?4:0),80,compact?18:22,active?INK:solved?GREEN:WHITE,title);
        if(solved) tick(p,x+w-15,80,6,active?INK:GREEN);
        else if(invite && s->focus==i+1) {
            int dot=x+w-(compact?15:20);
            disk(p,dot,80,5,MINT);
            glow(p,dot,80,13,MINT,100);
        }
    }
    sd_module_t kind=sd_module(sd_deck(s),selected_tab+1);
    if(kind==MOD_GRAVITY || kind==MOD_PULSE) { tp_manual(p,v); return; }
    if(kind==MOD_MAZE) { mz_manual(p,sd_max_strikes(s)>1,sd_maze_map(s->mission,s->seed)); return; }
    if(kind==MOD_SYNC) { sl_console(p,v); return; }
    if(kind==MOD_FIREWALL) { fw_blueprint(p,v); return; }
    if(kind==MOD_RUNES) { rune_manual(p,v->touch); return; }
    unsigned panel=sd_wire_panel(s,selected_tab+1);
    if(!panel) return;
    unsigned tab=panel-1;
    label(p,35,127,18,p->soft,"从上往下，选首条符合的规则");
    right(p,445,127,15,p->accent,"点按标记");
    for(int i=0;i<rule_count(tab);i++) {
        int top=rule_top(tab,i),h=rule_height(tab),y=top+h/2;
        bool selected=v->touch->bookmark[selected_tab]==(unsigned)i+1;
        rim(p,26,top,428,h,11,selected?2:1,selected?MINT:p->line,selected?SD_FILL_SELECTED:p->panel);
        disk(p,51,y,15,selected?MINT:p->line);
        if(selected) tick(p,51,y,9,INK);
        else {
            char index[]={(char)('1'+i),0};
            center(p,51,y,18,WHITE,index);
        }
        const rule_text_t *text=&rules[first_rule(tab)+i];
        if(text->condition[1]) {
            label(p,78,y-11,18,IVORY,text->condition[0]);
            label(p,78,y+10,18,LEMON,text->condition[1]);
        } else label(p,78,y,18,IVORY,text->condition[0]);
        block(p,320,y-13,1,26,selected?TEAL:p->line);
        center(p,386,y,18,MINT,text->action);
    }
    if(invite) center(p,240,442,18,MINT,sd_in_sync(s)?"搭档已进入同步锁，点「同步锁」协作":
                      sd_module(sd_deck(s),s->focus)==MOD_PULSE?"搭档已打开脉冲，点「脉冲」查频段":
                      sd_module(sd_deck(s),s->focus)==MOD_GRAVITY?"搭档已打开按钮，点「重力」查规则":
                      sd_module(sd_deck(s),s->focus)==MOD_RUNES && s->mission!=SD_RUNES?"搭档已打开符文，点「符文」查找图形":
                      s->mission==SD_RUNES?"搭档已打开符文，点「符文表」查找图形":"搭档已进地图，点「防火墙」查看图纸");
    else if(!v->lost && (v->s->note==SD_IDLE || v->s->note==SD_SOLVED))
        center(p,240,442,18,p->soft,tab?"编号在现场端顶部，请搭档报出最后一位":"请搭档从上到下报出颜色");
}

static void time_string(char *buf,size_t len,uint32_t ms)
{
    snprintf(buf,len,"%02u:%02u.%02u",(unsigned)(ms/60000),
             (unsigned)(ms/1000)%60,(unsigned)(ms/10)%100);
}

static void review(panel_t *p,const sd_state_t *s)
{
    bool failed=s->result==SD_STRIKES;
    bool at_vent=sd_complete(s);
    unsigned module=s->focus;
    if(!module || (s->solved&(1u<<(module-1)))) {
        for(module=1;module<=sd_slots(sd_deck(s));module++)
            if(!(s->solved&(1u<<(module-1)))) break;
    }
    char title[64];
    if(at_vent) {
        vent_review(p,s);
        return;
    }
    sd_module_t kind=sd_module(sd_deck(s),module);
    if(kind==MOD_GRAVITY || kind==MOD_PULSE) { tp_review(p,s,module); return; }
    if(module==sd_rune_slot(sd_deck(s))) {
        rune_review(p,s);
        return;
    }
    if(kind==MOD_MAZE) { mz_review(p,&s->maze); return; }
    if(kind==MOD_SYNC) {
        center(p,240,266,18,SD_DANGER,failed?"碰到红区":"双轴同步锁超时");
        center(p,240,307,18,IVORY,"现场端报红区，专家端指挥对准绿框");
        center(p,240,347,18,MINT,"停稳后一起倒数，在 650 毫秒内按同步");
        return;
    }
    module=sd_wire_panel(s,module);
    if(!module) {
        bool laser=s->fw.last_hit==SD_HIT_LASER;
        center(p,240,269,18,SD_DANGER,!failed?"防火墙超时":laser?"碰到激光":"撞上隐藏墙");
        center(p,240,308,18,IVORY,laser?"现场端看红光，专家端看墙":"先说清机器人和闸门的相对位置");
        center(p,240,347,18,MINT,laser?"等红光离开后再穿过巡逻区":"走出门格后再松手");
        return;
    }
    sd_choice_t choice=sd_choice(&s->puzzle,module);
    unsigned row=choice.rule-first_rule(module-1)+1;
    snprintf(title,sizeof title,"%s   /   规则 %u   /   编号 %s",module==1?"三线":module==2?"四线":"五线",
             row,s->puzzle.serial);
    center(p,240,267,18,SD_DANGER,title);
    const rule_text_t *text=&rules[choice.rule];
    snprintf(title,sizeof title,"%s%s",text->condition[0],text->condition[1]?text->condition[1]:"");
    center(p,240,307,18,IVORY,title);
    if(failed) snprintf(title,sizeof title,"选了第 %u 条，应选第 %u 条",s->last_wire,choice.number);
    else snprintf(title,sizeof title,"应选第 %u 条",choice.number);
    center(p,240,346,18,MINT,title);
}

static void award(panel_t *p,const sd_view_t *v)
{
    const sd_score_t *r=&v->score;
    char message[56],time[20];
    unsigned stars=sd_stars(v->s);
    ink_t c=r->new_time?LEMON:IVORY;
    if(v->s->mission==SD_FREE) {
        char code[5];
        sd_format_code(code,v->s->seed,4);
        snprintf(message,sizeof message,"挑战码  %s",code);
    } else if(r->new_time && r->previous_cs>r->best_cs) {
        unsigned diff=r->previous_cs-r->best_cs;
        snprintf(message,sizeof message,"新纪录   快了 %u.%02u 秒",diff/100,diff%100);
    } else if(r->new_time) {
        snprintf(message,sizeof message,"首次通关");
    } else if(r->best_cs) {
        time_string(time,sizeof time,r->best_cs*10u);
        snprintf(message,sizeof message,"最佳  %s",time);
    } else {
        snprintf(message,sizeof message,"任务完成");
    }
    int width=measure(message,19)+156;
    int x=(480-width)/2;
    int t=(int)(p->now%1800);
    int pulse=abs(900-t)/6;
    ink_t edge=r->new_time?mix(AMBER,IVORY,pulse):p->line;
    rim(p,x,285,width,47,14,2,edge,p->dark);
    rating(p,x+27,308,13,stars);
    block(p,x+112,296,1,25,p->line);
    label(p,x+132,308,19,c,message);
}

static void result(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool win=s->result==SD_CLEAR;
    ink_t c=win?GREEN:SD_DANGER;
    char time[28];
    time_string(time,sizeof time,s->elapsed);
    if(p->agent) {
        center(p,240,win?77:90,win?34:40,c,win?"拆弹成功":s->result==SD_TIMEOUT?"时间耗尽":"失误过多");
        if(win) {
            robot(p,240,204,false,true);
            for(int i=0;i<8;i++) {
                int x=48+(i*41)%98+(i%2)*277,y=141+((int)p->now/18+61*i)%173;
                line(p,x,y,x+6,y+5,4,i%3==0?SD_OBJ_RED:i%3==1?MINT:LEMON);
            }
        } else {
            core(p,240,225,SD_CORE_RED);
            disk(p,240,225,38,0x40141c);
            line(p,224,209,256,241,9,SD_DANGER);
            line(p,256,209,224,241,9,SD_DANGER);
        }
        char summary[80];
        if(win) {
            award(p,v);
            snprintf(summary,sizeof summary,"用时 %s    剩余 %u.%u 秒    失误 %u 次",
                     time,(unsigned)s->remaining/1000,(unsigned)s->remaining/100%10,s->strikes);
        } else snprintf(summary,sizeof summary,"用时 %s   /   失误 %u 次",time,s->strikes);
        center(p,240,357,18,IVORY,summary);
    } else {
        center(p,240,win?93:79,win?31:26,IVORY,win?"任务复盘":s->result==SD_TIMEOUT?"超时复盘":"失误复盘");
        int n=(int)sd_slots(sd_deck(s));
        uint32_t rest=s->elapsed,cs=s->elapsed/10;
        for(int i=0;i<=n;i++) {
            bool vent=i==n;
            int y=n==4?(win?127+i*43:103+i*28):n==3?(win?137+i*50:109+i*34):(win?145+i*61:119+i*44);
            bool done=vent?win:(s->solved&(1u<<i))!=0;
            uint32_t spent=vent?rest:s->split[i];
            const char *title=vent?(s->manual?"双人滑动":"磁吸对接"):module_name[sd_module(sd_deck(s),i+1)];
            label(p,46,y,18,WHITE,title);
            /* Assign the rounding remainder to docking, so the displayed rows add up. */
            time_string(time,sizeof time,vent?cs*10:spent);
            right(p,434,y,18,done?MINT:STEEL,done?time:"未完成");
            int bar=y+(n==4?12:n==3?15:21),h=n==4?4:n==3?6:8;
            box(p,46,bar,388,h,h/2,p->line);
            if(done) box(p,46,bar,hi(6,(int)(388*spent/hi(1,s->elapsed))),h,h/2,vent?LEMON:MINT);
            if(!vent) { rest-=spent; cs-=spent/10; }
        }
        if(win) {
            time_string(time,sizeof time,s->elapsed);
            rating(p,118,347,12,sd_stars(s));
            label(p,218,347,18,p->soft,"总用时");
            label(p,288,347,20,IVORY,time);
        }
        else review(p,s);
    }
    if(s->docked) {
        if(sd_next_mission(s)<SD_MISSIONS) {
            button(p,v,36,387,116,58,"回大厅",false);
            button(p,v,162,387,142,58,"下一关",true);
            button(p,v,314,387,130,58,"重试",false);
        } else {
            button(p,v,39,387,167,58,"回大厅",false);
            button(p,v,218,387,223,58,s->mission==SD_FREE?"同题再战":"再来一局",true);
        }
    } else {
        box(p,38,387,404,58,13,p->panel);
        center(p,240,416,18,p->accent,"重新吸合后可再来一局");
    }
}

/* Edges are the interface: while docked, the touching edge glows in the
   partner's role colour. It marks contact only and never hints at an answer. */
static void seam(panel_t *p,const sd_view_t *v)
{
    if(!v->s->docked || v->lost || v->s->manual) return;
    ink_t c=sd_role(!p->agent)->accent, soft=mix(p->dark,c,120);
    switch(v->edge) {
        case SNAP_EDGE_TOP: block(p,96,0,288,4,c); block(p,96,4,288,2,soft); break;
        case SNAP_EDGE_BOTTOM: block(p,96,476,288,4,c); block(p,96,474,288,2,soft); break;
        case SNAP_EDGE_LEFT: block(p,0,96,4,288,c); block(p,4,96,2,288,soft); break;
        case SNAP_EDGE_RIGHT: block(p,476,96,4,288,c); block(p,474,96,2,288,soft); break;
        default: break;
    }
}

static void maze_scene(panel_t *p,const sd_view_t *v)
{
    sd_maze_cache_t *c=v->maze_cache;
    const sd_state_t *s=v->s;
    size_t bytes=SD_WIDTH*SD_HEIGHT*sizeof(uint16_t);
    if (!c || !c->pixels || p->pitch!=SD_WIDTH) c=NULL;
    if (c && c->valid && c->map==s->maze.map && c->agent==p->agent && c->relay==s->maze.relay &&
        c->lost==v->lost && c->docked==s->docked) {
        memcpy(p->fb,c->pixels,bytes);
    } else {
        backdrop(p,230);
        header(p,v,mz_title(s->maze.map));
        mz_base(p,&s->maze);
        if (c) {
            memcpy(c->pixels,p->fb,bytes);
            c->agent=p->agent;
            c->relay=s->maze.relay;
            c->map=s->maze.map;
            c->lost=v->lost;
            c->docked=s->docked;
            c->valid=true;
        }
    }
    mz_console(p,v);
}

void sd_render_view(uint16_t *fb,size_t stride,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool agent=s->agent==v->device;
    const sd_role_t *role=sd_role(agent);
    panel_t panel={fb,(int)stride,role->accent,role->shade,role->panel,role->soft,role->line,
        role->dark,v->now,agent};
    panel_t *p=&panel;
    /* The final cut is still visible while the real docking window opens. */
    sd_module_t kind=sd_module(sd_deck(s),agent?s->focus:v->touch->tab+1);
    bool maze=sd_module(sd_deck(s),s->focus)==MOD_MAZE;
    bool show_sync=!agent && kind==MOD_SYNC && s->phase==SD_VENT && s->focus==v->touch->tab+1;
    bool show_cut=(agent || show_sync || maze) && s->focus && s->note_ms &&
        ((s->phase==SD_VENT && s->note==SD_SOLVED) ||
         (s->phase==SD_RESULT && s->result==SD_STRIKES));
    bool map=(s->phase==SD_PLAY || show_cut) && kind==MOD_FIREWALL;
    if(!maze || (!show_cut && s->phase!=SD_PLAY)) backdrop(p,230);
    switch(show_cut?SD_PLAY:s->phase) {
        case SD_PAIR: pair_screen(p,v); break;
        case SD_LOBBY: case SD_ARMED: lobby(p,v); break;
        case SD_PLAY:
            if(maze) {
                maze_scene(p,v);
            } else if(agent) {
                casing(p,&s->puzzle,v->lost);
                hud(p,s);
                if(map) fw_field(p,v);
                else if(kind==MOD_GRAVITY || kind==MOD_PULSE) tp_field(p,v);
                else if(s->focus && s->focus==sd_rune_slot(sd_deck(s))) rune_field(p,v);
                else if(kind==MOD_SYNC) sl_console(p,v);
                else if(s->focus) wiring(p,v); else deck(p,s);
            } else {
                header(p,v,lobby_cards[s->mission].desk);
                manual(p,v);
            }
            break;
        case SD_VENT: header(p,v,s->manual?"滑动放电":"磁吸放电"); vent(p,v); break;
        case SD_RESULT:
            if(s->result==SD_CLEAR && s->note_ms) {
                header(p,v,s->manual?"滑动放电":"磁吸放电");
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
    else if(s->note==SD_OVERLOAD && !maze && !agent && kind!=MOD_SYNC) notice="碰到红区，请切到同步锁";
    else if(s->note==SD_TACTILE_MISS && !agent) notice=sd_module(sd_deck(s),s->focus)==MOD_GRAVITY?"按钮操作失误，请重新核对":"频段不符，请核对三拍和两项加成";
    else if(s->note==SD_EARLY) notice="还有模块未完成，请分开";
    if(notice && !map && !(sd_in_map(s) && !agent && !v->lost)) {
        /* Use the footer, leaving all wire rows and the expert's table readable. */
        bool footer=s->phase==SD_PLAY || show_cut || s->phase==SD_VENT;
        int y=footer?418:379;
        int h=footer?41:74;
        box(p,25,y-2,430,h+5,10,p->dark);
        rim(p,29,y,422,h,12,2,SD_DANGER,SD_FILL_FAILED);
        center(p,240,y+h/2,18,IVORY,notice);
    }
    seam(p,v);
}

/* Test the non-clock parts before choosing a partial HUD update. */
static bool same_scene(const sd_view_t *v,const sd_view_t *old)
{
    const sd_state_t *a=v->s,*b=old->s;
    return v->device==old->device && v->lost==old->lost && v->edge==old->edge &&
        a->options==b->options && !a->latch && !b->latch && a->manual==b->manual &&
        a->phase==b->phase && a->agent==b->agent && a->round==b->round &&
        a->seed==b->seed && a->mission==b->mission && a->solved==b->solved && a->vents==b->vents &&
        a->strikes==b->strikes && a->focus==b->focus && a->note==b->note &&
        a->last_wire==b->last_wire && a->cut[0]==b->cut[0] && a->cut[1]==b->cut[1] &&
        a->rune_step==b->rune_step && a->rune_wrong==b->rune_wrong &&
        (!sd_slot(sd_deck(a),MOD_SYNC) || sl_same_view(a,b)) &&
        !sd_in_maze(a) &&
        ((!sd_slot(sd_deck(a),MOD_GRAVITY) && !sd_slot(sd_deck(a),MOD_PULSE)) || a->agent!=v->device ||
         (a->tp.roll==b->tp.roll && a->tp.pitch==b->tp.pitch && a->tp.pressed==b->tp.pressed &&
          a->tp.tilt_unavailable==b->tp.tilt_unavailable &&
          a->tp.hold_ms==b->tp.hold_ms && a->tp.band==b->tp.band && a->tp.error==b->tp.error &&
          !!a->tp.play_ms==!!b->tp.play_ms && a->tp.playback==b->tp.playback &&
          (!(a->options&SD_NO_MOTOR) && (v->hardware || sd_volume(a->options)) ? true :
           a->tp.play_ms==b->tp.play_ms))) &&
        a->retry_dock==b->retry_dock && a->can_snap==b->can_snap && a->docked==b->docked &&
        memcmp(v->touch,old->touch,sizeof *v->touch)==0 && fw_same_view(v,old);
}

sd_draw_t sd_render_update(uint16_t *fb,size_t stride,const sd_view_t *v,const sd_view_t *previous)
{
    const sd_state_t *s=v->s;
    if(previous && (s->phase==SD_PLAY || s->phase==SD_VENT) && same_scene(v,previous)) {
        if(s->phase==SD_PLAY && s->agent!=v->device) {
            if(!(s->options&SD_SHOW_TIME)) return SD_DRAW_NONE;
            uint32_t now=manual_clock_ms(v),before=manual_clock_ms(previous);
            if((now+99)/1000==(before+99)/1000 && timer_ink(now)==timer_ink(before)) return SD_DRAW_NONE;
            sd_render_view(fb,stride,v);
            return SD_DRAW_FULL;
        }
        if((s->phase==SD_PLAY && s->note!=SD_SOLVED && s->note!=SD_WRONG_WIRE) ||
           (s->phase==SD_VENT && s->can_snap && s->note!=SD_SOLVED)) {
            uint32_t ms=s->phase==SD_VENT?vent_ms(v):s->remaining;
            uint32_t old=s->phase==SD_VENT?vent_ms(previous):previous->s->remaining;
            if((ms+99)/100==(old+99)/100) return SD_DRAW_NONE;
            panel_t panel={.fb=fb,.pitch=(int)stride};
            block(&panel,SD_CLOCK_X,SD_CLOCK_Y,SD_CLOCK_W,SD_CLOCK_H,SD_WELL);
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
enum { VENT_TRAVEL=75, VENT_AXIS_RATIO=2 };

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
    if(module==3) band=band==CUT_START_BAND?21:23;
    for(int i=0;i<(int)module+2;i++)
        if(abs(y-wire_y(module,i))<=band) mask|=(uint8_t)(1u<<i);
    return mask;
}

int sd_gesture(sd_touch_t *t,const sd_state_t *s,bool agent,int x,int y,bool down,uint8_t *value)
{
    t->x=x; t->y=y;
    unsigned panel=s->phase==SD_PLAY && agent?sd_wire_panel(s,s->focus):0;
    sd_module_t kind=sd_module(sd_deck(s),agent?s->focus:t->tab+1);
    bool map=s->phase==SD_PLAY && kind==MOD_FIREWALL;
    bool press=down && !t->down;
    if(press) {
        t->start_x=x;
        t->start_y=y;
        t->down_phase=s->phase;
        t->down_menu=s->menu;
        t->down_focus=s->focus;
        t->start_pos=s->phase==SD_VENT?s->vents:s->fw.pos;
        t->start_strikes=s->strikes;
        t->cancelled=s->phase==SD_VENT && (!s->can_snap || s->note==SD_SOLVED);
        t->armed=false;
        t->rows=0;
        if(panel && inside(x,y,80,198,320,215) && s->note!=SD_SOLVED)
            t->rows=rows_at(panel,y,CUT_START_BAND);
    }
    bool release=t->down && !down;
    t->down=down;
    int dx=abs(x-t->start_x),dy=abs(y-t->start_y);
    if(t->down_phase!=s->phase || t->down_menu!=s->menu || (agent && t->down_focus!=s->focus) ||
       !inside(x,y,0,0,SD_WIDTH,SD_HEIGHT)) t->cancelled=true;
    if(s->phase==SD_VENT && s->manual) {
        /* The whole display is the pad. The bounds check above also covers
           the first down event and cancels a swipe that ever leaves it. */
        if(!release || t->cancelled || !s->can_snap || s->note==SD_SOLVED ||
           t->start_strikes!=s->strikes || t->start_pos!=s->vents) return -1;
        unsigned edge;
        if(dx>=VENT_TRAVEL && dx>=VENT_AXIS_RATIO*dy) edge=x>t->start_x?SNAP_EDGE_RIGHT:SNAP_EDGE_LEFT;
        else if(dy>=VENT_TRAVEL && dy>=VENT_AXIS_RATIO*dx) edge=y>t->start_y?SNAP_EDGE_BOTTOM:SNAP_EDGE_TOP;
        else return -1;
        *value=(uint8_t)((s->vents*3u+s->strikes)*4+edge);
        return SD_LATCH;
    }
    if(sd_in_maze(s)) {
        if(s->manual && s->maze.practice && release && !t->cancelled &&
           inside(x,y,31,48,156,52) && dx<25 && dy<25) return SD_EXIT_DRILL;
        if(press && !t->cancelled && s->maze.phase==MZ_DOCKED && inside(x,y,219,391,225,56)) {
            *value=0;
            return SD_TRIGGER;
        }
        return -1;
    }
    if(t->held) {
        if(!down || !map || !sd_in_map(s) || t->cancelled || fw_button_at(x,y)!=t->held) {
            t->held=0;
            t->cancelled=true;
            *value=FW_SHUT;
            return SD_GATE;
        }
        return -1;
    }
    if(map && !fw_matched(&s->fw) && t->start_y>=109) {
        if(!agent) {
            unsigned card=fw_chart_at(t->start_x,t->start_y);
            if(!card || card!=fw_chart_at(x,y) || s->note==SD_BAD_MAP || !sd_in_map(s) ||
               t->down_focus!=s->focus || abs(dx)>24 || abs(dy)>24) t->cancelled=true;
            if(release && !t->cancelled) {
                *value=(uint8_t)card;
                return SD_CHART;
            }
            return -1;
        }
        if(fw_cell_at(true,t->start_x,t->start_y)!=FW_NO_CELL) return -1;
    }
    if(map && !agent && press && sd_in_map(s) && fw_matched(&s->fw)) {
        unsigned gate=fw_button_at(x,y);
        if(gate && !s->fw.gate && !s->fw.cool_ms[gate-1]) {
            *value=t->held=(uint8_t)gate;
            return SD_GATE;
        }
    }
    if(s->phase==SD_PLAY && (kind==MOD_GRAVITY || kind==MOD_PULSE)) {
        int op;
        if(tp_gesture(t,s,agent,press,release,&op,value)) return op;
    }
    if(s->phase==SD_PLAY && kind==MOD_SYNC) {
        int op;
        if(sl_gesture(t,s,agent,press,release,&op,value)) return op;
    }
    if(s->phase==SD_PLAY && kind==MOD_RUNES) {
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
            if(s->menu || y<123) return ops_tap(t,s,agent,x,y,value);
            if(agent && s->maze.practice && inside(x,y,48,254,384,52)) {
                *value=(uint8_t)((x-48)/64);
                if(*value!=s->maze.map && *value<MZ_MAPS) return SD_DRILL_MAP;
                return -1;
            }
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
                bool compact=sd_slots(sd_deck(s))>=3;
                if(!s->focus) for(int i=0;i<(int)sd_slots(sd_deck(s));i++) {
                    if(inside(x,y,card_x(i),card_y(i,compact),205,card_height(compact))) {
                        *value=(uint8_t)(i+1);
                        return SD_OPEN;
                    }
                }
            } else {
                for(unsigned i=0;i<sd_slots(sd_deck(s));i++)
                    if(inside(x,y,tab_x(sd_deck(s),i),54,tab_width(sd_deck(s)),53)) t->tab=i;
                unsigned manual_panel=sd_wire_panel(s,t->tab+1);
                if(!manual_panel) break;
                unsigned rules_tab=manual_panel-1;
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
            *value=0;
            if(sd_next_mission(s)<SD_MISSIONS) {
                if(inside(x,y,36,387,116,58)) return SD_HOME;
                if(inside(x,y,162,387,142,58)) return SD_NEXT;
                if(inside(x,y,314,387,130,58)) return SD_RETRY;
                break;
            }
            if(inside(x,y,39,387,167,58)) return SD_HOME;
            if(inside(x,y,218,387,223,58)) return SD_RETRY;
            break;
    }
    return -1;
}
