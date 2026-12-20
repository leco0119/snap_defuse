// SPDX-License-Identifier: Apache-2.0
#include "tactile_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static const ink_t caps[]={SD_OBJ_RED,SD_OBJ_BLUE,SD_OBJ_YELLOW,SD_OBJ_WHITE};
static const ink_t lights[]={SD_OBJ_BLUE,SD_OBJ_YELLOW,GREEN,SD_OBJ_WHITE};
static const char *const colors[]={"红色","蓝色","黄色","白色"};
static const char *const words[]={"引爆","按住","中止","排气"};
static const char *const strips[]={"蓝灯带","黄灯带","绿灯带","白灯带"};
static const char *const poses[]={"左倾","右倾","前倾","放平"};
static const char *const errors[]={"","这次应短按","这次应长按","姿态不符","松手时机不对","频段不符"};

enum { KEY_X=134, KEY_Y=298, KEY_R=81, SLIDER_X=65, SPACING=50 };

static bool hit(int x,int y,int left,int top,int width,int height)
{
    return x>=left && y>=top && x<left+width && y<top+height;
}

static bool on_cap(int x,int y,int r)
{
    return hit(x,y,KEY_X-r,KEY_Y-r,2*r+1,2*r+1) &&
        (x-KEY_X)*(x-KEY_X)+(y-KEY_Y)*(y-KEY_Y)<=r*r;
}

static int slider_at(int x,int y)
{
    if (!hit(x,y,34,277,412,68)) return 0;
    return 1+lo(TP_BANDS-1,hi(0,(x-SLIDER_X+SPACING/2)/SPACING));
}

static int mark_at(sd_module_t kind,int x,int y)
{
    if (kind==MOD_GRAVITY) return hit(x,y,30,253,420,164)?1+(y-253)/41:0;
    return hit(x,y,30,149,420,168)?1+(y-149)/42+4*(x>=240):0;
}

bool tp_gesture(sd_touch_t *t,const sd_state_t *s,bool agent,bool press,bool release,int *op,uint8_t *value)
{
    int x=t->x,y=t->y,ax=t->start_x,ay=t->start_y;
    *op=-1;
    sd_module_t kind=sd_module(sd_deck(s),agent?s->focus:t->tab+1);
    if (!agent) {
        int i=mark_at(kind,ax,ay);
        if (!i) return false;
        if (i!=mark_at(kind,x,y)) t->cancelled=true;
        if (release && !t->cancelled) {
            unsigned *mark=&t->bookmark[t->tab];
            *mark=*mark==(unsigned)i?0:(unsigned)i;
        }
        return true;
    }
    if (!s->focus) return false;
    if (s->note==SD_SOLVED || s->note==SD_TACTILE_MISS) t->cancelled=true;
    if (kind==MOD_GRAVITY && on_cap(ax,ay,KEY_R)) {
        if (!on_cap(x,y,KEY_R+16)) t->cancelled=true;
        if (press && !t->cancelled) { *op=SD_BUTTON; *value=TP_DOWN; }
        else if (s->tp.pressed && (release || t->cancelled)) {
            *op=SD_BUTTON;
            *value=t->cancelled?TP_CANCEL:TP_RELEASE;
        }
        return true;
    }
    if (kind!=MOD_PULSE) return false;
    if (slider_at(ax,ay)) {
        int band=slider_at(x,y);
        if (!band) t->cancelled=true;
        if (release && !t->cancelled) { *op=SD_TUNE; *value=(uint8_t)band; }
        return true;
    }
    bool listen=hit(ax,ay,39,203,402,67);
    if (!listen && !hit(ax,ay,225,354,216,56)) return false;
    if (!(listen?hit(x,y,39,203,402,67):hit(x,y,225,354,216,56)) ||
        s->tp.play_ms || (!listen && !s->tp.band)) t->cancelled=true;
    if (release && !t->cancelled) *op=listen?SD_LISTEN:SD_LOCK;
    return true;
}

/* Equal-height playback envelope. The rhythm is exclusively in the actuator. */
static void wave(panel_t *p,int x,int y,int scale,ink_t color)
{
    static const int peaks[]={2,4,8,3,6,11,5,2,6,4,2};
    for (int i=0;i<11;i++) {
        int h=peaks[i]*scale;
        box(p,x+(i-5)*scale*4-scale,y-h,2*scale+1,2*h+1,scale,color);
    }
}

static void keycap(panel_t *p,int x,int y,int radius,ink_t face,ink_t ring,bool pressed)
{
    int step=radius/10;
    disk(p,x,y+3,radius+4,INK);
    disk(p,x,y,radius+1,0x5a6574);
    disk(p,x,y,radius,0x131d28);
    disk(p,x,y,radius-step/2,ring);
    disk(p,x,y,radius-step-2,COAL);
    int r=radius-step*2-1;
    disk(p,x,y+step/2,r,mix(face,INK,159));
    int z=y-(pressed?0:step);
    disk(p,x,z,r,mix(face,WHITE,124));
    disk(p,x,z+2,r-1,face);
    disk(p,x,z+2,r-step/2,mix(face,INK,36));
    disk(p,x,z+2,r-step/2-2,face);
    for (int j=0;j<r/2;j++) {
        int w=(int)sqrtf((float)((r-step)*(r-step)-(r-step-j)*(r-step-j)));
        block(p,x-w,z-r+step+j,2*w+1,1,mix(face,WHITE,82-140*j/r));
    }
}

void tp_thumbnail(panel_t *p,int x,int y,bool resonator)
{
    if (resonator) {
        rim(p,x-65,y-39,130,78,13,3,STEEL,INK);
        wave(p,x,y,2,p->accent);
        for (int i=-1;i<=1;i+=2) for (int j=0;j<2;j++)
            box(p,x+i*(75+j*8)-2,y-15+4*j,4,30-8*j,2,p->accent);
    } else {
        for (int i=-1;i<=1;i+=2)
            for (int j=0;j<3;j++) box(p,x+i*(51+8*j)-2,y-19+4*j,4,38-8*j,2,p->line);
        keycap(p,x,y,42,SD_OBJ_RED,p->accent,false);
        bolt(p,x,y-3,18,INK);
    }
}

/* Only measured angles reach the instrument. The expert owns the target. */
static void inclinometer(panel_t *p,int roll,int pitch,bool available)
{
    const int x=343,y=294;
    const ink_t face=0x0a1520;
    disk(p,x,y,83,INK);
    disk(p,x,y,80,0x526477);
    disk(p,x,y,77,face);
    for (int i=0;i<36;i++) {
        float a=i*0.17453293f;
        float dx=cosf(a),dy=sinf(a);
        int r=i%3?71:66;
        line(p,x+(int)lroundf(r*dx),y+(int)lroundf(r*dy),
             x+(int)lroundf(74*dx),y+(int)lroundf(74*dy),i%3?1:2,i%3?0x536578:STEEL);
    }
    for (int r=54;r>0;r-=27) {
        disk(p,x,y,r,0x25394a);
        disk(p,x,y,r-1,face);
    }
    line(p,x-62,y,x+62,y,1,0x405466);
    line(p,x,y-62,x,y+62,1,0x405466);
    if (!available) {
        center(p,x,394,18,p->soft,"姿态未就绪");
        return;
    }

    /* Project the gravity vector back onto the screen, independent of the rules. */
    int u=x+(int)lroundf(57*sinf(roll*0.017453293f));
    int v=y-(int)lroundf(57*sinf(pitch*0.017453293f));
    line(p,x,y,u,v,2,0x3891ac);
    disk(p,x,y,3,CYAN);
    disk(p,u,v+2,14,INK);
    disk(p,u,v,13,0xbeedff);
    disk(p,u,v,11,0x4486a8);
    disk(p,u-2,v-3,8,0x98ddf8);
    disk(p,u-4,v-5,4,WHITE);

    char text[48];
    const char *side=roll<0?"左倾":"右倾",*forward=pitch>0?"前倾":"后倾";
    if (roll && pitch) snprintf(text,sizeof text,"%s %d°  %s %d°",side,abs(roll),forward,abs(pitch));
    else if (roll) snprintf(text,sizeof text,"%s %d°",side,abs(roll));
    else if (pitch) snprintf(text,sizeof text,"%s %d°",forward,abs(pitch));
    else snprintf(text,sizeof text,"水平 0°");
    center(p,x,394,roll && pitch?17:20,CYAN,text);
}

static void gravity(panel_t *p,const sd_view_t *v,bool done,bool fail)
{
    const sd_state_t *s=v->s;
    const tp_state_t *t=&s->tp;
    tp_deal_t q=tp_deal(s->seed);
    bool held=t->pressed && t->hold_ms>=TP_HOLD_MS;
    ink_t light=done?GREEN:fail?SD_DANGER:held?lights[q.strip]:p->line;
    if (!done && !fail) {
        disk(p,360,166,5,held?light:STEEL);
        right(p,436,166,18,held?light:p->soft,held?strips[q.strip]:"待操作");
    }
    if (held) glow(p,KEY_X,KEY_Y,104,light,130);
    keycap(p,KEY_X,KEY_Y,KEY_R,caps[q.color],light,t->pressed);
    center(p,KEY_X,KEY_Y-(t->pressed?0:8),28,INK,words[q.label]);
    char text[40];
    snprintf(text,sizeof text,"%s  ·  %s",colors[q.color],words[q.label]);
    center(p,KEY_X,394,18,caps[q.color],text);
    inclinometer(p,t->roll,t->pitch,!t->tilt_unavailable);
    if (v->lost || s->note==SD_EARLY || done || fail) return;
    if (t->tilt_unavailable) {
        center(p,240,439,18,LEMON,"请将屏幕朝上，等姿态稳定再操作");
        return;
    }
    center(p,240,439,18,held?LEMON:p->soft,
           held?"报出灯带颜色，听专家口令再松手":"先报按钮颜色、文字和顶部的电池数");
}

static void resonator(panel_t *p,const sd_view_t *v,bool done,bool fail)
{
    const tp_state_t *t=&v->s->tp;
    const sd_touch_t *touch=v->touch;
    bool playing=t->play_ms>0;
    bool pressed=touch->down && !touch->cancelled;
    bool listen=pressed && hit(touch->start_x,touch->start_y,39,203,402,67);
    bool tuning=pressed && slider_at(touch->start_x,touch->start_y);
    int band=tuning?slider_at(touch->x,touch->y):t->band;
    if (!done && !fail) right(p,435,166,18,playing?LEMON:p->soft,playing?"播放中":"可重播");
    int y=236+(listen?3:0);
    rim(p,39,y-32,402,64,13,2,playing?LEMON:AMBER,playing||listen?0x583621:0x36291e);
    ink_t signal=playing?LEMON:AMBER;
    bool light=(v->s->options&SD_NO_MOTOR) || (!v->hardware && !sd_volume(v->s->options));
    if(light) {
        bool on=playing && tp_active_beat(tp_deal(v->s->seed).pattern,TP_PLAY_MS-t->play_ms);
        if(on) box(p,42,y-29,396,58,11,LEMON);
        for(int d=-1;d<=1;d+=2) {
            int x=240+d*135;
            disk(p,x,y,14,on?INK:STEEL);
            disk(p,x,y,11,on?IVORY:p->dark);
        }
        center(p,240,y,22,on?INK:IVORY,playing?"看灯光长短":t->playback?"再看一次":"播放灯光");
    } else {
        wave(p,104,y,2,signal);
        center(p,240,y,22,IVORY,playing?"感受三拍":t->playback?(v->hardware?"再次感受":"再听一次"):"感受脉冲");
        wave(p,376,y,2,signal);
    }
    block(p,SLIDER_X,322,7*SPACING,5,INK);
    if (band>1) block(p,SLIDER_X,322,(band-1)*SPACING,5,AMBER);
    for (int i=1;i<=TP_BANDS;i++) {
        int x=SLIDER_X+(i-1)*SPACING;
        char id[]={(char)('0'+i),0};
        center(p,x,294,18,band==i?LEMON:IVORY,id);
        disk(p,x,324,6,i<=band?AMBER:STEEL);
        if (band==i) {
            disk(p,x,324,15,INK);
            disk(p,x,324,13,LEMON);
            disk(p,x,324,9,AMBER);
            block(p,x-1,317,3,14,INK);
        }
    }
    label(p,55,381,18,p->soft,"频段");
    char number[]={'0',(char)('0'+band),0};
    center(p,153,379,28,band?LEMON:STEEL,band?number:"--");
    bool enabled=band && !playing && !done && !fail;
    int top=354+(pressed && hit(touch->start_x,touch->start_y,225,354,216,56)?3:0);
    rim(p,225,top,216,53,12,2,enabled?LEMON:p->line,done?GREEN:enabled?AMBER:p->dark);
    center(p,333,top+26,22,enabled||done?INK:STEEL,done?"已锁定":"锁定频段");
    if (!v->lost && !done && !fail && v->s->note!=SD_EARLY)
        center(p,240,439,18,p->soft,band?"核对顶部的编号和 FRK 灯，再锁定":"报出三拍长短，点按或滑动选择频段");
}

void tp_field(panel_t *p,const sd_view_t *v)
{
    const sd_state_t *s=v->s;
    bool done=s->note==SD_SOLVED,fail=s->note==SD_TACTILE_MISS || s->phase==SD_RESULT;
    ink_t c=done?GREEN:fail?SD_DANGER:p->line;
    if (!done && s->phase==SD_PLAY) {
        box(p,29,141,108,52,10,p->panel);
        chevron(p,48,167,-1,7,3,p->accent);
        label(p,66,167,18,WHITE,"返回");
    }
    center(p,240,166,22,IVORY,sd_module(sd_deck(s),s->focus)==MOD_GRAVITY?"重力按钮":"触觉脉冲");
    rim(p,25,197,430,217,17,2,c,done?SD_FILL_DONE:p->panel);
    if (sd_module(sd_deck(s),s->focus)==MOD_GRAVITY) gravity(p,v,done,fail); else resonator(p,v,done,fail);
    if (done || fail) {
        right(p,435,166,18,c,done?"已完成":"失误 +1");
        center(p,240,439,18,c,fail?errors[s->tp.error]:sd_complete(s)?"全部完成，准备磁吸":"解除成功，继续下一项");
    }
}

static void button_manual(panel_t *p,unsigned mark)
{
    label(p,35,129,18,MINT,"符合任一条就短按，其余一直按住");
    rim(p,29,149,422,70,11,1,p->line,p->panel);
    disk(p,51,169,5,IVORY);
    label(p,68,168,18,IVORY,"写着「引爆」，且电池至少 2 节");
    disk(p,51,199,5,SD_OBJ_RED);
    label(p,68,197,18,IVORY,"红色按钮，且写着「按住」");
    label(p,35,236,18,STEEL,"问灯带颜色");
    label(p,169,236,18,IVORY,"报方向和角度");
    label(p,320,236,18,MINT,"报松手数字");
    for (unsigned i=0;i<4;i++) {
        bool selected=mark==i+1;
        int y=272+(int)i*41;
        rim(p,29,y-19,422,39,9,selected?2:1,selected?MINT:p->line,selected?SD_FILL_SELECTED:p->panel);
        box(p,45,y-10,8,20,4,lights[i]);
        label(p,64,y,18,lights[i],strips[i]);
        char text[48];
        if (i==TP_WHITE) snprintf(text,sizeof text,"放平 ±%d°",TP_FLAT_DEG);
        else snprintf(text,sizeof text,"%s ≥%d°",poses[i],i==TP_GREEN?TP_FORWARD_DEG:TP_SIDE_DEG);
        label(p,169,y,18,IVORY,text);
        snprintf(text,sizeof text,"出现 %u",tp_digit(i));
        label(p,334,y,18,MINT,text);
        if (selected) tick(p,424,y,8,MINT);
    }
    center(p,240,439,18,IVORY,"保持姿态，倒计时的分或秒出现指定数字就松手");
}

static void pulse_manual(panel_t *p,unsigned mark)
{
    disk(p,42,129,12,MINT);
    center(p,42,129,18,INK,"1");
    label(p,63,129,18,MINT,"先按三拍查基础频段");
    right(p,446,129,15,STEEL,"点按可标记");
    for (unsigned i=0;i<TP_BANDS;i++) {
        bool selected=mark==i+1;
        int x=29+(int)(i/4)*215,y=168+(int)(i%4)*42;
        rim(p,x,y-19,207,39,9,selected?2:1,selected?MINT:p->line,selected?SD_FILL_SELECTED:p->panel);
        for (unsigned j=0;j<TP_BEATS;j++) {
            bool dash=tp_beat_ms(i,j)==TP_LONG_MS;
            int u=x+27+(int)j*43;
            center(p,u,y-4,15,dash?LEMON:WHITE,dash?"长":"短");
            box(p,u-(dash?13:4),y+9,dash?26:8,4,2,dash?LEMON:WHITE);
        }
        chevron(p,x+141,y,1,5,2,STEEL);
        disk(p,x+176,y,15,selected?MINT:0x1b4956);
        char id[]={(char)('1'+i),0};
        center(p,x+176,y,18,selected?INK:MINT,id);
    }
    disk(p,42,333,12,LEMON);
    center(p,42,333,18,INK,"2");
    label(p,63,333,18,LEMON,"再问搭档，核对加成");
    right(p,446,333,18,LEMON,"两项可累加");
    /* Keep both modifiers visible while an error replaces the footer. */
    rim(p,29,351,422,62,11,1,0x625334,0x19232c);
    block(p,45,381,390,1,0x38434a);
    label(p,46,366,18,IVORY,"FRK 灯亮");
    label(p,46,397,18,IVORY,"编号含任一元音 A E I O U");
    right(p,434,366,22,LEMON,"+1");
    right(p,434,397,22,LEMON,"+1");
    center(p,240,439,18,IVORY,"算完再报频段，超过 8 从 1 继续数");
}

void tp_manual(panel_t *p,const sd_view_t *v)
{
    unsigned tab=v->touch->tab;
    if (sd_module(sd_deck(v->s),tab+1)==MOD_PULSE) pulse_manual(p,v->touch->bookmark[tab]);
    else button_manual(p,v->touch->bookmark[tab]);
}

void tp_review(panel_t *p,const sd_state_t *s,unsigned module)
{
    tp_deal_t q=tp_deal(s->seed);
    char line1[80],line2[80];
    const char *why=s->result==SD_TIMEOUT?"时间耗尽":errors[s->tp.error];
    center(p,240,267,18,SD_DANGER,why);
    if (sd_module(sd_deck(s),module)==MOD_GRAVITY) {
        snprintf(line1,sizeof line1,"%s「%s」   /   %u 节电池",colors[q.color],words[q.label],s->puzzle.batteries);
        if (tp_tap(q,s->puzzle.batteries)) snprintf(line2,sizeof line2,"应短按，立即松手");
        else snprintf(line2,sizeof line2,"长按  ·  %s  ·  %s，出现 %u 松手",strips[q.strip],poses[q.strip],tp_digit(q.strip));
    } else {
        snprintf(line1,sizeof line1,"基础 %u   /   FRK +%u   /   元音 +%u",
                 q.pattern+1,s->puzzle.frk,tp_vowel(&s->puzzle));
        snprintf(line2,sizeof line2,"应锁定频段 %u",tp_band(q.pattern,&s->puzzle));
    }
    center(p,240,308,18,IVORY,line1);
    center(p,240,347,18,MINT,line2);
}
