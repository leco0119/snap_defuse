// SPDX-License-Identifier: Apache-2.0
#include "paint.h"
#include <math.h>
#include <stdlib.h>

const sd_role_t sd_role_field={
    .accent=AMBER,.shade=0xb4561e,.panel=0x111824,.raised=0x1a2331,.soft=0xa9b7c8,.line=0x3a4658,
    .dark=0x0b111b,.ground=0x0e141e,.fall=0x090e17,.dot=0x1e2734,.grid=0
};
const sd_role_t sd_role_expert={
    .accent=MINT,.shade=0x138184,.panel=0x0a2436,.raised=0x0e3047,.soft=0xa9c1cf,.line=0x2b5a73,
    .dark=0x05131f,.ground=0x081d31,.fall=0x06182a,.dot=0x174560,.grid=0x0b2638
};

int lo(int a,int b) {return a<b?a:b;}
int hi(int a,int b) {return a>b?a:b;}

static uint16_t rgb(ink_t c) {return ((c>>8)&0xf800u)|((c>>5)&0x07e0u)|((c>>3)&31u);}
static ink_t expand(uint16_t c) {return ((c&0xf800u)<<8)|((c&0x07e0u)<<5)|((c&31u)<<3);}
ink_t mix(ink_t a,ink_t b,int t)
{
    unsigned u=(unsigned)hi(0,lo(256,t));
    return (((a&0xff00ff)*(256-u)+(b&0xff00ff)*u)>>8 & 0xff00ff) |
           (((a&0xff00)*(256-u)+(b&0xff00)*u)>>8 & 0xff00);
}

static void pixel(panel_t *p,int x,int y,ink_t c,int opacity)
{
    if ((unsigned)x>=SD_WIDTH || (unsigned)y>=SD_HEIGHT || opacity<=0) return;
    uint16_t *d=p->fb+y*p->pitch+x;
    *d=rgb(opacity>=254?c:mix(expand(*d)+0x040204,c,opacity));
}
static void row(panel_t *p,int x,int y,int len,ink_t c)
{
    if ((unsigned)y>=SD_HEIGHT) return;
    int stop=lo(SD_WIDTH,x+len);
    uint16_t *d=p->fb+y*p->pitch,v=rgb(c);
    for(int j=hi(0,x);j<stop;j++) d[j]=v;
}
void block(panel_t *p,int x,int y,int w,int h,ink_t c)
{
    int end=lo(SD_HEIGHT,y+h);
    if(w==1 && (unsigned)x<SD_WIDTH) {
        uint16_t v=rgb(c);
        for(int i=hi(0,y);i<end;i++) p->fb[i*p->pitch+x]=v;
        return;
    }
    for(int i=hi(0,y);i<end;i++) row(p,x,i,w,c);
}
void box(panel_t *p,int x,int y,int w,int h,int r,ink_t c)
{
    r=lo(r,lo(w,h)/2);
    if (r<=0) { block(p,x,y,w,h,c); return; }
    block(p,x,y+r,w,h-2*r,c);
    for(int i=0;i<r;i++) {
        float yy=r-i-0.5f;
        float cut=r-sqrtf(r*r-yy*yy);
        int d=(int)cut;
        int aa=(int)((d+1-cut)*255);
        for(int j=0;j<2;j++){
            int v=y+(j?h-i-1:i);
            row(p,x+d+1,v,w-2*d-2,c);
            pixel(p,x+d,v,c,aa);
            pixel(p,x+w-d-1,v,c,aa);
        }
    }
}
void rim(panel_t *p,int x,int y,int w,int h,int r,int b,ink_t border,ink_t c)
{
    box(p,x,y,w,h,r,border);
    box(p,x+b,y+b,w-2*b,h-2*b,hi(0,r-b),c);
}
void disk(panel_t *p,int x,int y,int r,ink_t c) { box(p,x-r,y-r,2*r+1,2*r+1,r,c); }
void ellipse(panel_t *p,int x,int y,int rx,int ry,ink_t c)
{
    for(int i=-ry;i<=ry;i++) {
        int dx=(int)(rx*sqrtf(1.f-(float)(i*i)/(ry*ry+0.1f)));
        row(p,x-dx,y+i,dx*2+1,c);
    }
}
void line(panel_t *p,int x,int y,int u,int v,int width,ink_t c)
{
    int r=width/2;
    if(y==v) {box(p,lo(x,u)-r,y-r,abs(u-x)+width,width,r,c);return;}
    if(x==u) {box(p,x-r,lo(y,v)-r,width,abs(v-y)+width,r,c);return;}
    float dx=u-x,dy=v-y,inv=1.f/(dx*dx+dy*dy);
    for(int j=hi(0,lo(y,v)-r-1);j<=hi(y,v)+r;j++){
        for(int i=hi(0,lo(x,u)-r-1);i<=hi(x,u)+r;i++){
            float t=((i-x)*dx+(j-y)*dy)*inv;
            t=t<0?0:t>1?1:t;
            float a=i-x-t*dx,b=j-y-t*dy;
            float sq=a*a+b*b;
            if(sq<=(r+1)*(r+1)) pixel(p,i,j,c,(int)((width*.5f+.5f-sqrtf(sq))*255));
        }
    }
}
void tri(panel_t *p,int ax,int ay,int bx,int by,int cx,int cy,ink_t color)
{
    for(int j=lo(lo(ay,by),cy);j<=hi(hi(ay,by),cy);j++) {
        for(int i=lo(lo(ax,bx),cx);i<=hi(hi(ax,bx),cx);i++) {
            int a=(bx-ax)*(j-ay)-(by-ay)*(i-ax),b=(cx-bx)*(j-by)-(cy-by)*(i-bx);
            int d=(ax-cx)*(j-cy)-(ay-cy)*(i-cx);
            if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0)) pixel(p,i,j,color,255);
        }
    }
}
void glow(panel_t *p,int x,int y,int r,ink_t c,unsigned intensity)
{
    float inv=1.f/(r*r);
    for(int j=hi(0,y-r);j<=lo(479,y+r);j++) for(int i=hi(0,x-r);i<=lo(479,x+r);i++){
        float t=1-((i-x)*(i-x)+(j-y)*(j-y))*inv;
        if(t>0) pixel(p,i,j,c,(int)(intensity*t*t*t));
    }
}

typedef struct { unsigned ch,off; int x,y,w,h,advance; } glyph_t;
#include "../../build-host/type.inc"

/* Glyph offsets count pixels in the original, unpadded coverage stream. */
static inline unsigned glyph_alpha(unsigned pixel_index)
{
    return glyph_blocks[glyph_block_ids[pixel_index >> 2]][pixel_index & 3u];
}

static const glyph_t *next_char(const char **s)
{
    const unsigned char *d=(const unsigned char *)*s;
    unsigned cp=*d++;
    if(cp>=192) {
        int n=cp<224?1:cp<240?2:3;
        cp&=127u>>(n+1);
        while(n-- && *d) cp=cp*64u+(*d++&63u);
    }
    *s=(const char *)d;
    int a=0,b=(int)(sizeof typeface/sizeof *typeface)-1;
    while(a<=b) {
        int mid=(a+b)/2;
        if(typeface[mid].ch==cp) return &typeface[mid];
        if(typeface[mid].ch<cp) a=mid+1; else b=mid-1;
    }
    return &typeface['?'-32];
}

int measure(const char *s,int size)
{
    int x=0;
    while(*s) x+=(next_char(&s)->advance*size+20)/40;
    return x;
}
static void string_draw(panel_t *p,int x,int y,int size,ink_t c,const char *s,int skew)
{
    while(*s) {
        const glyph_t *g=next_char(&s);
        int w=(g->w*size+20)/40,h=(g->h*size+20)/40;
        int l=x+(g->x*size)/40,top=y+g->y*size/40;
        for(int j=0;j<h;j++) {
            int v=hi(0,((2*j+1)*g->h*128)/h-128),dy=v&255;
            unsigned a=g->off+(v>>8)*g->w,b=g->off+lo((v>>8)+1,g->h-1)*g->w;
            int slant=(y-top-j)*skew/100;
            for(int i=0;i<w;i++) {
                int u=hi(0,((2*i+1)*g->w*128)/w-128),dx=u&255;
                int m=u>>8,n=lo(m+1,g->w-1);
                int r1=glyph_alpha(a+m)*(256-dx)+glyph_alpha(a+n)*dx;
                int r2=glyph_alpha(b+m)*(256-dx)+glyph_alpha(b+n)*dx;
                int opacity=(r1*(256-dy)+r2*dy)>>16;
                if(opacity) pixel(p,l+i+slant,top+j,c,opacity);
            }
        }
        x+=(g->advance*size+20)/40;
    }
}
void label(panel_t *p,int x,int y,int size,ink_t c,const char *s) { string_draw(p,x,y,size,c,s,0); }
void center(panel_t *p,int x,int y,int size,ink_t c,const char *s) { label(p,x-measure(s,size)/2,y,size,c,s); }
void right(panel_t *p,int x,int y,int size,ink_t c,const char *s) { label(p,x-measure(s,size),y,size,c,s); }

void logo(panel_t *p)
{
    const char *parts[]={"咔嗒","拆弹"};
    for(int j=0;j<2;j++) {
        int x=119+122*j;
        for(int i=7;i>=0;--i)
            string_draw(p,x-i/4,97+i,60,i==0?(j?p->accent:IVORY):i<5?(j?p->shade:0x637181):INK,parts[j],16);
    }
    slits(p,66,90,3,18,p->accent);
    slits(p,376,90,3,18,p->accent);
}

void backdrop(panel_t *p,int cy)
{
    const sd_role_t *role=sd_role(p->agent);
    ink_t base=role->ground, fall=role->fall;
    /* Bake a subtle highlight into each scanline instead of blending a
       screen-sized floating-point glow over pixels in external RAM. */
    for(int y=0;y<480;y++) {
        int d=abs(y-cy);
        ink_t bg=mix(base,fall,d*3/4);
        row(p,0,y,480,mix(bg,p->accent,hi(0,7-d/19)));
    }
    for(int i=0;i<480;i+=24) {
        if(role->grid) {
            row(p,0,i,480,role->grid);
            block(p,i,0,1,480,role->grid);
        }
        for(int j=0;j<480;j+=24) block(p,j-1,i-1,2,2,role->dot);
    }
    for (int i=0;i<2;i++) {
        int x=i?463:16;
        for(int k=0;k<12;k++) block(p,x-(i?1:0),145+16*k,(k%3==0)?5:2,1,p->line);
    }
}
