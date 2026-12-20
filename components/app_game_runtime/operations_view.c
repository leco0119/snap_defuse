// SPDX-License-Identifier: Apache-2.0
#include "operations_view.h"
#include <stdio.h>

static bool within(int x,int y,int a,int b,int w,int h)
{
    return x>=a && x<a+w && y>=b && y<b+h;
}

/* The same tile geometry is used for both rendering and hit testing. */
static void tile(panel_t *p,const sd_touch_t *t,int x,int y,int w,int h,
                 const char *text,bool active,bool enabled)
{
    bool down=enabled && t->down && !t->cancelled && within(t->start_x,t->start_y,x,y,w,h) &&
              within(t->x,t->y,x,y,w,h);
    ink_t c=active?p->accent:down?WHITE:p->line;
    ink_t surface=active?mix(p->dark,p->accent,46):p->panel;
    rim(p,x,y+(down?2:0),w,h,11,2,c,down?p->shade:surface);
    center(p,x+w/2,y+h/2+(down?2:0),w<100?18:20,!enabled?STEEL:active?p->accent:IVORY,text);
}

void ops_shortcuts(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    if(p->agent) {
        char locked[20];
        snprintf(locked,sizeof locked,"%02u 解锁",sd_level(SD_TANDEM));
        tile(p,v->touch,40,67,86,52,s->unlocked?"自由":locked,s->unlocked,s->unlocked);
    }
    tile(p,v->touch,354,67,86,52,"设置",false,true);
}

static void settings(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sd_touch_t *t=v->touch;
    unsigned level=sd_volume(s->options);
    bool clock=s->options&SD_SHOW_TIME,motor=!(s->options&SD_NO_MOTOR);
    rim(p,30,64,420,93,16,2,p->line,p->panel);
    label(p,51,94,22,IVORY,"专家倒计时");
    label(p,51,129,16,p->soft,"仅影响手册，失误数仍隐藏");
    tile(p,t,310,82,118,56,clock?"显示":"隐藏",clock,true);
    rim(p,30,167,420,117,16,2,p->line,p->panel);
    label(p,51,194,20,IVORY,"游戏音量");
    for(int i=0;i<4;i++) {
        static const char *const levels[]={"静音","33%","66%","100%"};
        tile(p,t,43+i*100,216,94,54,levels[i],(unsigned)i==level,true);
    }
    rim(p,30,294,420,92,16,2,p->line,p->panel);
    label(p,51,323,21,IVORY,"振动反馈");
    label(p,51,357,16,p->soft,motor?"触觉脉冲由马达提示":"触觉脉冲改用灯光闪烁");
    tile(p,t,310,311,118,56,motor?"已开启":"已关闭",motor,true);
    if(s->manual) tile(p,t,45,400,174,53,"退出无线组队",false,true);
    else label(p,51,426,16,p->soft,"两端同步  ·  自动保存");
    tile(p,t,268,400,159,53,"完成",true,true);
}

static void editor(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    const sd_touch_t *t=v->touch;
    char code[5],count[26],a[24],b[24];
    sd_format_code(code,s->draft,4);
    unsigned n=0;
    for(unsigned i=0;i<7;i++) if(s->draft&(1u<<i)) ++n;
    bool valid=sd_code_valid(s->draft);
    label(p,40,83,17,p->soft,"挑战码");
    label(p,108,82,32,LEMON,valid?code:"----");
    snprintf(count,sizeof count,"已选 %u / 4 项",n);
    right(p,440,83,18,p->accent,count);
    for(int i=0;i<8;i++) {
        static const char *const titles[]={"五线","符文","重力","脉冲","防火墙","同步锁","迷宫","换题"};
        bool active=i!=7 && (s->draft&(1u<<i));
        tile(p,t,34+104*(i%4),116+67*(i/4),98,60,titles[i],active,i==7 || n<4 || active);
    }
    snprintf(a,sizeof a,"%u 秒",sd_duration(s->draft));
    snprintf(b,sizeof b,"%u 次失误",sd_faults(s->draft));
    label(p,39,271,15,p->soft,"时限");
    label(p,180,271,15,p->soft,"失败条件");
    label(p,321,271,15,p->soft,"放电方向");
    tile(p,t,34,287,130,55,a,false,true);
    tile(p,t,175,287,130,55,b,false,true);
    bool reverse=(s->draft&SD_REVERSE_BIT)!=0;
    tile(p,t,316,287,130,55,reverse?"可倒转":"正向",reverse,true);
    center(p,240,368,16,!valid?LEMON:p->soft,!p->agent?"由现场端组题，两端共享挑战码":
           n<2?"至少选择两项":n>=4?"已选满，先取消一项再替换":
           s->draft&64?"迷宫最后开启，通关不写入战役":"选择两到四项，通关不写入战役");
    if(p->agent) {
        tile(p,t,41,395,105,56,"返回",false,true);
        tile(p,t,155,395,139,56,"输入代码",false,true);
        tile(p,t,303,395,136,56,"使用此题",valid,valid);
    } else center(p,240,422,20,p->accent,"等待现场端确认");
}

static void keypad(panel_t *p,const sd_view_t *v)
{
    const sd_touch_t *t=v->touch;
    const sd_state_t *s=v->s;
    char code[5];
    sd_format_code(code,s->draft,s->letters);
    label(p,42,83,18,p->soft,"挑战码");
    center(p,235,82,32,s->letters==4?SD_DANGER:LEMON,code);
    right(p,438,83,16,p->soft,s->letters==4?"无效代码":"共四位");
    if(!p->agent) {
        book(p,240,216);
        center(p,240,338,21,p->accent,"等待现场端输入");
        return;
    }
    for(int i=0;i<16;i++) {
        char key[]={sd_character((t->page?16:0)+i),0};
        tile(p,t,34+104*(i%4),120+65*(i/4),98,56,key,false,s->letters<4);
    }
    tile(p,t,41,395,105,56,"返回",false,true);
    tile(p,t,155,395,139,56,t->page?"上一页":"下一页",true,true);
    tile(p,t,303,395,136,56,"退格",false,s->letters!=0);
}

void ops_draw(panel_t *p,const sd_view_t *v)
{
    if(v->s->menu==SD_SETUP) settings(p,v);
    else if(v->s->menu==SD_POOL_EDIT) editor(p,v);
    else keypad(p,v);
}

int ops_tap(sd_touch_t *t,const sd_state_t *s,bool field,int x,int y,uint8_t *value)
{
    *value=SD_MAIN;
    if(s->menu==SD_MAIN) {
        if(within(x,y,354,67,86,52)) { *value=SD_SETUP; return SD_MENU; }
        if(field && s->unlocked && within(x,y,40,67,86,52)) { *value=SD_POOL_EDIT; return SD_MENU; }
        return -1;
    }
    if(s->menu==SD_SETUP) {
        if(s->manual && within(x,y,45,400,174,53)) return SD_LOCAL_UNPAIR;
        if(within(x,y,268,400,159,53)) return SD_MENU;
        if(within(x,y,310,82,118,56)) *value=sd_preference(SD_SHOW_TIME,~s->options);
        else if(within(x,y,310,311,118,56)) *value=sd_preference(SD_NO_MOTOR,~s->options);
        else {
            for(int i=0;i<4;i++) if(within(x,y,43+i*100,216,94,54)) {
                *value=sd_preference(SD_VOLUME_BITS,(3-i)<<2);
                return SD_PREFERENCE;
            }
            return -1;
        }
        return SD_PREFERENCE;
    }
    if(!field) return -1;
    if(within(x,y,41,395,105,56)) return SD_MENU;
    if(s->menu==SD_CODE_ENTRY) {
        if(within(x,y,155,395,139,56)) { t->page=!t->page; return -1; }
        if(within(x,y,303,395,136,56)) { *value=SD_ERASE; return SD_LETTER; }
        for(int i=0;i<16;i++) if(within(x,y,34+104*(i%4),120+65*(i/4),98,56)) {
            *value=(uint8_t)((t->page?16:0)+i);
            return SD_LETTER;
        }
        return -1;
    }
    if(within(x,y,155,395,139,56)) { t->page=false; *value=SD_CODE_ENTRY; return SD_MENU; }
    if(within(x,y,303,395,136,56)) { *value=SD_ACCEPT; return SD_CUSTOMIZE; }
    for(int i=0;i<8;i++) if(within(x,y,34+104*(i%4),116+67*(i/4),98,60)) {
        *value=(uint8_t)i;
        return SD_CUSTOMIZE;
    }
    for(int i=0;i<3;i++) if(within(x,y,34+i*141,287,130,55)) {
        *value=(uint8_t)(SD_DURATION+i);
        return SD_CUSTOMIZE;
    }
    return -1;
}
