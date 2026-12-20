// SPDX-License-Identifier: Apache-2.0
#include "include/sync_lock.h"
#include "deal_rng.h"

static sl_box_t orient(sl_box_t b,unsigned flags)
{
    if (flags&1) {
        uint8_t tmp=b.left;
        b.left=(uint8_t)(SL_MAX-b.right);
        b.right=(uint8_t)(SL_MAX-tmp);
    }
    if (flags&2) {
        uint8_t tmp=b.top;
        b.top=(uint8_t)(SL_MAX-b.bottom);
        b.bottom=(uint8_t)(SL_MAX-tmp);
    }
    return flags&4?(sl_box_t){b.top,b.left,b.bottom,b.right}:b;
}

sl_deal_t sl_deal(uint32_t seed)
{
    uint32_t stream=seed^0x53594e43u;
    unsigned flags=draw(&stream)&7u;
    sl_deal_t q={0};
    /* Before rotation, safe turning lanes at x=8, 37, 63, 92 connect
       the three alternating gaps. The entire target stays in the last lane. */
    sl_box_t start=orient((sl_box_t){8,50,8,50},flags);
    q.start_x=start.left;
    q.start_y=start.top;
    unsigned y=15+draw(&stream)%71;
    q.goal=orient((sl_box_t){86,(uint8_t)(y-8),98,(uint8_t)(y+8)},flags);
    for (unsigned i=0;i<SL_HAZARDS;i++) {
        unsigned x=24+25*i+draw(&stream)%3;
        unsigned span=53+draw(&stream)%18;
        sl_box_t bar={(uint8_t)(x-5),0,(uint8_t)(x+5),(uint8_t)span};
        if (i==1) bar=orient(bar,2);
        q.hazard[i]=orient(bar,flags);
    }
    return q;
}

bool sl_contains(sl_box_t b,unsigned x,unsigned y)
{
    return x>=b.left && x<=b.right && y>=b.top && y<=b.bottom;
}

void sl_cancel(sl_state_t *s)
{
    s->first=0;
    s->pressed_at=0;
    ++s->epoch;
}

bool sl_move(sl_state_t *s,const sl_deal_t *q,bool field,uint8_t position)
{
    uint8_t *axis=field?&s->y:&s->x;
    if (*axis==position) return true;
    s->first=0;
    s->pressed_at=s->delta_ms=0;
    /* A skipped drag sample must not teleport through a hazard. */
    int step=position>*axis?1:-1;
    while (*axis!=position) {
        *axis=(uint8_t)(*axis+step);
        for (int i=0;i<SL_HAZARDS;i++) {
            if (!sl_contains(q->hazard[i],s->x,s->y)) continue;
            /* Leave room for the reticle. Adjacent bars have >=12 free positions. */
            *axis=(uint8_t)(*axis-7*step);
            sl_cancel(s);
            return false;
        }
    }
    return true;
}

sl_result_t sl_pair(sl_state_t *s,bool field,uint32_t elapsed)
{
    unsigned role=field?SL_FIELD:SL_EXPERT;
    if (!s->first || s->first==role) {
        if (!s->first || elapsed-s->pressed_at>SL_WINDOW_MS) {
            s->first=(uint8_t)role;
            s->pressed_at=elapsed;
            s->delta_ms=0;
        }
        return SL_WAIT;
    }
    s->delta_ms=elapsed-s->pressed_at;
    sl_cancel(s);
    return s->delta_ms>SL_WINDOW_MS?SL_LATE:SL_MATCH;
}

sl_result_t sl_press(sl_state_t *s,const sl_deal_t *q,bool field,uint32_t elapsed)
{
    sl_result_t result=sl_pair(s,field,elapsed);
    if (result!=SL_MATCH) return result;
    return sl_contains(q->goal,s->x,s->y)?SL_MATCH:SL_OUTSIDE;
}
