// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "include/sd_view.h"
typedef uint32_t ink_t;
typedef struct {
    uint16_t *fb;
    int pitch;
    ink_t accent, shade, panel, soft, line, dark;
    unsigned now;
    bool agent;
} panel_t;

enum {
    IVORY=0xfff6dc, WHITE=0xf4f7ff, COAL=0x090e17, INK=0x060c13, STEEL=0xa0b0c3,
    AMBER=0xffa43e, LEMON=0xffd269, FLAME=0xe15927, RED=0xff6465,
    MINT=0x46efcf, TEAL=0x127f86, CYAN=0x59d9ff, GREEN=0xa0f88b, GRAY=0x758096,
    BLACK_WIRE=0x0b0b12
};
int lo(int a,int b);
int hi(int a,int b);
ink_t mix(ink_t a,ink_t b,int opacity);
void block(panel_t *p,int x,int y,int w,int h,ink_t c);
void box(panel_t *p,int x,int y,int w,int h,int r,ink_t c);
void rim(panel_t *p,int x,int y,int w,int h,int r,int b,ink_t border,ink_t c);
void disk(panel_t *p,int x,int y,int r,ink_t color);
void ellipse(panel_t *p,int x,int y,int rx,int ry,ink_t c);
void line(panel_t *p,int x,int y,int u,int v,int width,ink_t c);
void tri(panel_t *p,int ax,int ay,int bx,int by,int cx,int cy,ink_t color);
void glow(panel_t *p,int x,int y,int rad,ink_t c,unsigned intensity);
int measure(const char *s,int size);
void label(panel_t *p,int x,int y,int size,ink_t c,const char *s);
void center(panel_t *p,int x,int y,int size,ink_t c,const char *s);
void right(panel_t *p,int x,int y,int size,ink_t c,const char *s);
void logo(panel_t *p);
void backdrop(panel_t *p,int cy);
void robot(panel_t *p,int x,int y,bool mirror,bool happy);
void spark(panel_t *p,int x,int y,int r,ink_t c);
void chevron(panel_t *p,int x,int y,int d,int r,int w,ink_t c);
void bolt(panel_t *p,int x,int y,int r,ink_t c);
void tick(panel_t *p,int x,int y,int r,ink_t c);
void screw(panel_t *p,int x,int y);
void slits(panel_t *p,int x,int y,int n,int h,ink_t c);
void core(panel_t *p,int x,int y,ink_t c);
void wire(panel_t *p,int x,int y,int w,int sag,int width,ink_t c);
void cable(panel_t *p,int x,int y,int w,int sag,int width,ink_t c,int gap,int spring);
void book(panel_t *p,int x,int y);
void timer(panel_t *p,int x,int y,uint32_t ms,int size,ink_t color);
void timer_mmss(panel_t *p,int x,int y,uint32_t ms,int size,ink_t color);
