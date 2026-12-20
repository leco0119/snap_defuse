// SPDX-License-Identifier: Apache-2.0
#include "rune_view.h"
#include <stdio.h>

enum {
    PANEL_X=29, PANEL_Y=199, PAD_W=205, PAD_H=102, PITCH_X=217, PITCH_Y=112,
    GRID_X=25, GRID_Y=147, CELL_W=86, CELL_H=45
};

int rune_target(bool field,int x,int y)
{
    if (field) {
        x-=PANEL_X; y-=PANEL_Y;
        if (x<0 || y<0 || x>=2*PITCH_X || y>=2*PITCH_Y ||
            x%PITCH_X>=PAD_W || y%PITCH_Y>=PAD_H) return -1;
        return (y/PITCH_Y)*2+x/PITCH_X;
    }
    x-=GRID_X; y-=GRID_Y;
    if (x<0 || y<0 || x>=RUNE_COLS*CELL_W || y>=RUNE_ROWS*CELL_H ||
        x%CELL_W<2 || x%CELL_W>=CELL_W-2 || y%CELL_H>=CELL_H-2) return -1;
    return x/CELL_W*RUNE_ROWS+y/CELL_H;
}

/* All glyphs use the same 24-unit drawing grid on the keypad and in the book.
   Counters are cut with the actual button face, even while pressed. */
static void glyph(panel_t *p,unsigned id,int x,int y,int r,ink_t ink,ink_t face)
{
    int w=hi(2,(r+2)/4);
#define U(n) ((n)*r/12)
#define L(a,b,c,d) line(p,x+U(a),y+U(b),x+U(c),y+U(d),w,ink)
#define DOT(a,b,s) disk(p,x+U(a),y+U(b),U(s),ink)
#define RING(a,b,s) do { DOT(a,b,s); disk(p,x+U(a),y+U(b),U(s)-w,face); } while(0)
    switch (id) {
    case 0: /* eye */
        L(-12,0,0,-9); L(0,-9,12,0); L(12,0,0,9); L(0,9,-12,0); DOT(0,0,3);
        break;
    case 1: /* moon and star */
        DOT(-2,0,11); disk(p,x+U(3),y-U(3),U(10),face);
        L(7,-8,7,0); L(3,-4,11,-4);
        break;
    case 2: /* trident */
        L(0,-11,0,11); L(-9,-8,-9,1); L(9,-8,9,1);
        L(-9,1,0,5); L(9,1,0,5); L(-4,11,4,11);
        break;
    case 3: /* hourglass */
        L(-9,-10,9,-10); L(-9,10,9,10); L(-8,-10,8,10); L(8,-10,-8,10);
        break;
    case 4: /* twin peaks */
        L(-12,8,-4,-9); L(-4,-9,5,8); L(1,0,6,-7); L(6,-7,12,8); L(-12,8,12,8);
        break;
    case 5: /* ring on a pedestal */
        RING(0,-4,8); L(0,4,0,11); L(-7,11,7,11);
        break;
    case 6: /* compass star */
        for (int d=-1;d<=1;d+=2) {
            L(0,11*d,-4,4*d); L(0,11*d,4,4*d);
            L(11*d,0,4*d,-4); L(11*d,0,4*d,4);
        }
        break;
    case 7: /* anchor */
        RING(0,-8,4); L(0,-4,0,11); L(-7,-1,7,-1);
        L(-10,5,0,11); L(10,5,0,11); L(-10,5,-10,2); L(10,5,10,2);
        break;
    case 8: /* lightning */
        L(4,-11,-8,1); L(-8,1,6,1); L(6,1,-4,11);
        break;
    case 9: /* crown */
        L(-11,-7,-8,8); L(-8,8,8,8); L(8,8,11,-7);
        L(-11,-7,-5,0); L(-5,0,0,-10); L(0,-10,5,0); L(5,0,11,-7);
        break;
    case 10: /* beacon */
        L(-11,9,0,-11); L(0,-11,11,9); L(11,9,-11,9); DOT(0,2,2);
        break;
    case 11: /* pine */
        L(0,-11,0,11); L(0,-11,-8,-3); L(0,-11,8,-3);
        L(0,-2,-10,7); L(0,-2,10,7);
        break;
    case 12: /* square spiral */
        L(0,0,0,-4); L(0,-4,5,-4); L(5,-4,5,5); L(5,5,-7,5);
        L(-7,5,-7,-10); L(-7,-10,11,-10); L(11,-10,11,11); L(11,11,-10,11);
        break;
    case 13: /* linked beads */
        RING(-5,-5,7); RING(5,5,7);
        break;
    case 14: /* butterfly */
        L(-10,-8,-10,8); L(10,-8,10,8); L(-10,-8,10,8); L(-10,8,10,-8);
        L(0,0,0,11); DOT(0,-9,2);
        break;
    case 15: /* key */
        RING(-5,-5,7); L(0,0,10,10); L(4,4,8,0); L(9,9,12,6);
        break;
    case 16: /* gate */
        L(-11,-6,0,-10); L(0,-10,11,-6); L(-10,-1,10,-1);
        L(-6,-6,-6,10); L(6,-6,6,10);
        break;
    case 17: /* orbit */
        RING(0,0,9); L(-12,6,12,-6); DOT(9,9,2);
        break;
    }
#undef RING
#undef DOT
#undef L
#undef U
}

void rune_thumbnail(panel_t *p,int x,int y)
{
    static const uint8_t icons[]={1,10,7,3};
    rim(p,x-61,y-46,122,92,12,3,INK,0x131b27);
    for (int i=0;i<4;i++) {
        int cx=x+(i%2?28:-28),cy=y+(i/2?21:-21);
        rim(p,cx-26,cy-19,52,38,7,1,0x657080,0x303a48);
        glyph(p,icons[i],cx,cy,12,LEMON,0x303a48);
    }
}

static bool touched(const sd_touch_t *t,bool field,int k)
{
    return t->down && !t->cancelled && rune_target(field,t->start_x,t->start_y)==k;
}

static void badge(panel_t *p,int x,int y,unsigned n,ink_t color,int r)
{
    char digit[]={(char)('0'+n),0};
    disk(p,x,y,r,color);
    center(p,x,y,r+5,INK,digit);
}

void rune_field(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    rune_deal_t q=rune_deal(s->seed);
    bool done=s->rune_step==RUNE_KEYS, wrong=s->rune_wrong!=0;
    if (!done && s->phase==SD_PLAY) {
        box(p,29,141,108,52,10,p->panel);
        chevron(p,48,167,-1,7,3,p->accent);
        label(p,66,167,18,WHITE,"返回");
    }
    center(p,240,166,22,IVORY,"古代符文");
    for (int i=0;i<RUNE_KEYS;i++)
        box(p,355+23*i,161,18,10,4,i<s->rune_step?GREEN:wrong && i==s->rune_step?SD_DANGER:p->line);
    for (int i=0;i<RUNE_KEYS;i++) {
        int x=PANEL_X+(i%2)*PITCH_X,y=PANEL_Y+(i/2)*PITCH_Y;
        unsigned rank=0;
        for (unsigned n=0;n<s->rune_step;n++) if (q.order[n]==i) rank=n+1;
        bool miss=s->rune_wrong==i+1,hot=!rank && !wrong && touched(v->touch,true,i);
        ink_t c=rank?GREEN:miss?SD_DANGER:hot?IVORY:LEMON;
        ink_t face=rank?0x193d35:miss?0x55212b:hot?0x604126:0x2c3746;
        box(p,x,y+3,PAD_W,PAD_H,15,INK);
        box(p,x,y+1,PAD_W,PAD_H,15,rank?0x0c2526:0x171e2a);
        if (hot || rank) y+=4;
        rim(p,x,y,PAD_W,PAD_H-4,14,2,rank||miss||hot?c:0x566276,face);
        glyph(p,q.key[i],x+102,y+48,30,c,face);
        if (rank) badge(p,x+24,y+24,rank,GREEN,14);
        if (miss) { line(p,x+16,y+16,x+31,y+31,4,SD_DANGER); line(p,x+16,y+31,x+31,y+16,4,SD_DANGER); }
    }
    center(p,240,439,18,done?GREEN:wrong?SD_DANGER:p->soft,
           done?(sd_complete(s)?"符文正确，准备磁吸":"符文正确，模块已完成"):
           wrong?(s->phase==SD_RESULT?"顺序错误，失误已满":"顺序错误  ·  失误 +1，保留已按对的符文"):
           s->rune_step?"按搭档报出的顺序，继续点按":"描述四个图形，按搭档报的顺序点按");
}

static const char *const headers[RUNE_COLS]={"甲","乙","丙","丁","戊"};

void rune_manual(panel_t *p,const sd_touch_t *t)
{
    uint32_t marks=t->rune_marks;
    unsigned count=rune_count(marks),match=rune_match(marks);
    bool found=match<RUNE_COLS;
    for (int c=0;c<RUNE_COLS;c++) {
        int x=GRID_X+c*CELL_W,cx=x+CELL_W/2;
        bool selected=(unsigned)c==match;
        box(p,x+2,113,CELL_W-4,30,7,selected?GREEN:p->panel);
        center(p,cx,128,18,selected?INK:p->accent,headers[c]);
        if (selected) tick(p,cx+24,127,7,INK);
        unsigned rank=0;
        for (int row=0;row<RUNE_ROWS;row++) {
            int y=GRID_Y+row*CELL_H;
            unsigned id=rune_at(c,row);
            bool marked=(marks&(1u<<id))!=0,hit=marked && selected;
            bool hot=touched(t,false,c*RUNE_ROWS+row);
            ink_t face=hot?0x185766:hit?0x1d533f:marked?0x123e3b:selected?0x123444:p->panel;
            ink_t edge=hot?MINT:hit?GREEN:marked?0x4f936a:selected?TEAL:p->line;
            rim(p,x+2,y,CELL_W-4,CELL_H-2,7,hot||hit?2:1,edge,face);
            ink_t ink=marked?GREEN:found&&!selected?0x83a3b4:IVORY;
            glyph(p,id,cx+(hit?10:0),y+21,13,ink,face);
            if (hit) badge(p,x+16,y+21,++rank,GREEN,10);
        }
    }
    char caption[80];
    if (found) snprintf(caption,sizeof caption,"%s列  ·  从上到下报出亮起的四个图形",headers[match]);
    else if (count==RUNE_KEYS) snprintf(caption,sizeof caption,"四个图形不在同一列，点绿色图形取消");
    else snprintf(caption,sizeof caption,"已标 %u / 4    按描述点选图形，再点取消",count);
    center(p,240,439,18,found?GREEN:count==RUNE_KEYS?LEMON:p->soft,caption);
}

void rune_review(panel_t *p,const sd_state_t *s)
{
    rune_deal_t q=rune_deal(s->seed);
    char title[64];
    snprintf(title,sizeof title,"符文%s   /   %s列   /   正确顺序",s->rune_wrong?"按错":"超时",headers[q.column]);
    center(p,240,267,18,SD_DANGER,title);
    for (unsigned i=0;i<RUNE_KEYS;i++) {
        int x=111+86*(int)i;
        bool next=i==s->rune_step;
        ink_t face=next?0x493620:p->panel;
        rim(p,x-34,286,68,47,9,2,next?LEMON:p->line,face);
        glyph(p,q.key[q.order[i]],x,309,15,i<s->rune_step?GREEN:next?LEMON:IVORY,face);
        if (i+1<RUNE_KEYS) chevron(p,x+43,309,1,5,2,STEEL);
    }
    if (s->rune_wrong) {
        snprintf(title,sizeof title,"第 %u 步误按",s->rune_step+1);
        right(p,193,356,18,IVORY,title);
        glyph(p,q.key[s->rune_wrong-1],216,356,12,SD_DANGER,p->dark);
        label(p,248,356,18,IVORY,"应按");
        glyph(p,q.key[q.order[s->rune_step]],308,356,12,LEMON,p->dark);
    } else {
        snprintf(title,sizeof title,"第 %u 步应按黄色图形",s->rune_step+1);
        center(p,240,356,18,LEMON,title);
    }
}
