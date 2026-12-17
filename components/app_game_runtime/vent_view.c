// SPDX-License-Identifier: Apache-2.0
#include "vent_view.h"
#include <stdio.h>

static const char *const names[SD_CORES]={"红色","琥珀","紫色"};
static const ink_t colors[SD_CORES]={RED,0xffb531,0xbe91ff};

uint32_t vent_ms(const sd_view_t *v)
{
    uint32_t ms=v->s->remaining;
    if(v->lost || v->s->phase!=SD_VENT || v->s->agent==v->device) return ms;
    return ms>v->snapshot_age ? ms-v->snapshot_age : 0;
}

static void progress(panel_t *p,const sd_view_t *v)
{
    unsigned done=v->s->vents;
    rim(p,28,57,424,75,14,2,p->line,0x080f16);
    timer(p,46,73,vent_ms(v),23,RED);
    label(p,211,94,15,STEEL,"剩余时间");
    block(p,282,71,1,48,p->line);
    label(p,302,81,16,p->soft,"已放电");
    right(p,432,81,22,done?MINT:WHITE,done==SD_VENTS?"100%":done?"50%":"0%");
    for(unsigned i=0;i<SD_VENTS;i++)
        rim(p,302+68*i,102,62,10,5,1,i<done?IVORY:p->line,i<done?MINT:0x202937);
}

static void turn(panel_t *p,const sd_state_t *s)
{
    bool first_done=s->vents && !s->can_snap && !s->retry_dock;
    bool speak=p->agent==(s->vents==0);
    const char *caption=speak?"我先报色":"我来回应";
    if(!s->can_snap) caption=first_done?"已完成":s->retry_dock?"等待重试":"等待分开";
    label(p,35,156,17,IVORY,s->vents && !first_done?"第 2 / 2 次":"第 1 / 2 次");
    block(p,127,147,1,18,p->line);
    label(p,147,156,17,p->accent,caption);
    char count[32];
    snprintf(count,sizeof count,"失误 %u 次",s->strikes);
    right(p,328,156,16,s->strikes?RED:p->soft,count);
    for(int i=0;i<sd_max_strikes(s);i++) {
        int x=360+i*30;
        bool hit=i<s->strikes;
        disk(p,x,156,10,hit?RED:p->line);
        disk(p,x,156,8,hit?0xb71f33:p->dark);
        if(hit) {
            line(p,x-3,153,x+3,159,2,WHITE);
            line(p,x-3,159,x+3,153,2,WHITE);
        }
    }
}

static void badge(panel_t *p,int x,int y,int r,ink_t c,bool done)
{
    glow(p,x,y,r+r/2,c,74);
    disk(p,x,y,r,c);
    disk(p,x,y,r-2,INK);
    disk(p,x,y,r-5,0x172333);
    for(int d=-1;d<=1;d+=2) {
        block(p,x-2,y+d*r-3,4,7,c);
        block(p,x+d*r-3,y-2,7,4,c);
        block(p,x-1,y+d*(r-8)-2,2,5,c);
        block(p,x+d*(r-8)-2,y-1,5,2,c);
    }
    disk(p,x,y,r*2/3,INK);
    disk(p,x,y,r*3/5+1,IVORY);
    disk(p,x,y,r*3/5,c);
    glow(p,x,y-r/3,r/2,WHITE,76);
    if(done) tick(p,x,y,r/3,INK);
    else bolt(p,x,y,r/2,INK);
}

static const char *edge_name(snap_edge_t edge)
{
    switch(edge) {
    case SNAP_EDGE_LEFT: return "左边";
    case SNAP_EDGE_RIGHT: return "右边";
    case SNAP_EDGE_TOP: return "顶边";
    case SNAP_EDGE_BOTTOM: return "底边";
    default: return "";
    }
}

static void direction(panel_t *p,int cx,int y,snap_edge_t edge)
{
    int x=cx-26;
    if(edge==SNAP_EDGE_TOP || edge==SNAP_EDGE_BOTTOM) {
        int d=edge==SNAP_EDGE_TOP?-1:1;
        line(p,x-7,y-d*4,x,y+d*3,3,p->accent);
        line(p,x,y+d*3,x+7,y-d*4,3,p->accent);
    } else chevron(p,x,y,edge==SNAP_EDGE_LEFT?-1:1,7,3,p->accent);
    center(p,cx+10,y,20,WHITE,edge_name(edge));
}

/* Every cell is styled alike. The owner of the other board supplies the row
   verbally. No touch, suggested answer or automatic selection is involved. */
static void table(panel_t *p,const sd_state_t *s)
{
    sd_vent_t puzzle=sd_vent_deal(s->seed,s->vents);
    unsigned mine=p->agent?puzzle.field:puzzle.expert;
    badge(p,111,208,30,colors[mine],false);
    label(p,166,208,21,IVORY,"我的核心");
    label(p,278,208,31,colors[mine],names[mine]);

    int n=sd_max_strikes(s),width=300/n;
    rim(p,29,255,422,148,12,1,p->line,p->dark);
    box(p,30,256,420,43,11,p->panel);
    block(p,30,280,420,19,p->panel);
    block(p,30,298,420,2,p->line);
    block(p,30,350,420,1,p->line);
    center(p,90,277,16,p->soft,"搭档颜色");
    for(int j=0;j<n;j++) {
        int x=150+j*width;
        block(p,x,256,1,146,p->line);
        char title[24];
        snprintf(title,sizeof title,"%d 次失误",j);
        center(p,x+width/2,277,16,p->soft,title);
    }
    int y=325;
    for(unsigned i=0;i<SD_CORES;i++) {
        if(i==mine) continue;
        disk(p,59,y,9,colors[i]);
        label(p,78,y,20,WHITE,names[i]);
        for(int j=0;j<n;j++)
            direction(p,150+j*width+width/2,y,sd_vent_edge(puzzle,p->agent,i,j));
        y+=52;
    }
    center(p,240,434,18,p->accent,"按搭档颜色和失误次数，记住本机用哪边");
}

static void release_prompt(panel_t *p,const sd_state_t *s)
{
    int y=241;
    int t=(p->now/14)%80;
    int shift=t<40?t/2:(80-t)/2;
    for(int d=-1;d<=1;d+=2) {
        int x=240+d*(53+shift);
        rim(p,x-48,y-46,96,96,22,3,INK,0x405061);
        rim(p,x-46,y-45,92,91,21,3,0x96a5b3,0x243041);
        rim(p,x-38,y-37,76,75,15,3,INK,0x0c1523);
        block(p,x-11,y-41,22,3,p->line);
        for(int k=-1;k<=1;k+=2) {
            box(p,x-d*45-3,y+k*20-8,6,17,3,d<0?AMBER:colors[2]);
            box(p,x+k*13-3,y-10,7,15,3,IVORY);
        }
        line(p,x-6,y+11,x,y+15,3,IVORY);
        line(p,x,y+15,x+6,y+11,3,IVORY);
        for(int i=0;i<2;i++) chevron(p,x+d*(67+i*14),y,d,9,4,i?p->accent:p->line);
    }
    char hint[88];
    if(s->retry_dock) {
        center(p,240,321,20,RED,"方向有误，失误 +1");
        snprintf(hint,sizeof hint,"进度保持 %u%%，请按 %u 次失误重查",s->vents*50u,s->strikes);
    } else {
        if(s->vents) center(p,240,321,20,MINT,"第一次放电完成");
        snprintf(hint,sizeof hint,"%s",s->vents?"分开后重新报色，专家端先报":"分开后互报颜色，现场端先报");
    }
    center(p,240,370,33,IVORY,s->docked?"请拉开两台设备":"保持分开，正在确认");
    center(p,240,425,18,p->soft,hint);
}

void vent(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    progress(p,v);
    if(s->vents==SD_VENTS) {
        badge(p,240,234,60,MINT,true);
        center(p,240,344,36,IVORY,"放电完成");
        center(p,240,408,19,p->accent,"两个核心都已放电，拆弹成功");
        return;
    }
    turn(p,s);
    if(s->can_snap) table(p,s);
    else release_prompt(p,s);
}

void vent_review(panel_t *p,const sd_state_t *s)
{
    bool failed=s->result==SD_STRIKES;
    unsigned errors=failed && s->strikes ? s->strikes-1 : s->strikes;
    sd_vent_t puzzle=sd_vent_deal(s->seed,s->vents);
    char line1[72],line2[72];
    snprintf(line1,sizeof line1,"第 %u 次放电   /   查 %u 次失误列",s->vents+1u,errors);
    snprintf(line2,sizeof line2,"现场端%s   /   专家端%s",
             edge_name(sd_vent_edge(puzzle,true,puzzle.expert,errors)),
             edge_name(sd_vent_edge(puzzle,false,puzzle.field,errors)));
    center(p,240,273,18,RED,failed?"终局方向错误":"终局超时");
    center(p,240,311,19,IVORY,line1);
    center(p,240,348,20,MINT,line2);
}
