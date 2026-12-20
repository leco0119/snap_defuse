// SPDX-License-Identifier: Apache-2.0
#include "include/snap_wireless.h"

static uint32_t get(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void put(uint8_t *p,uint32_t n)
{
    for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(n>>(8*i));
}

void sw_init(snap_wireless_t *w,uint64_t id,uint32_t now)
{
    *w=(snap_wireless_t){.since=now};
    snap_link_init(&w->link,id);
}

unsigned sw_progress(const snap_wireless_t *w,uint32_t now)
{
    if (now-w->since<SW_DELAY) return 0;
    if (w->token) return SW_HOLD+1;
    if (!w->pressing) return 1;
    unsigned dt=now-w->start;
    return dt>=SW_HOLD?SW_HOLD:dt+1;
}

void sw_touch(snap_wireless_t *w,bool down,int x,int y,uint32_t now)
{
    bool inside=x>=71 && x<409 && y>=384 && y<449;
    if (down && !w->down && inside && !w->token && now-w->since>=SW_DELAY) {
        w->pressing=true;
        w->start=now;
    }
    if (!inside || !down) w->pressing=false;
    w->down=down;
}

/* Advertise only after an intentional hold. Commit only after both players
   have independently selected one another and echoed fresh attempt tokens. */
bool sw_send(snap_wireless_t *w,uint32_t now,uint32_t boot,uint64_t *target,uint8_t data[SW_BYTES])
{
    if (w->link.manual_session && now-w->paired>2500) return false;
    if (w->pressing && now-w->start>=SW_HOLD) {
        w->pressing=false;
        w->request=now;
        w->token=(boot^(uint32_t)w->link.self_id^(now*0x9e3779b9u))|1u;
        w->sent=now-SW_INTERVAL;
    }
    if (!w->token) return false;
    if (!w->link.manual_session && now-w->request>=SW_WINDOW) {
        uint32_t since=w->since;
        sw_init(w,w->link.self_id,since);
        return false;
    }
    if (now-w->sent<SW_INTERVAL) return false;
    if (w->candidate && !w->link.manual_session && now-w->heard>800) {
        w->chose=false;
        w->candidate=0;
        w->remote=0;
    }
    if (w->candidate && now-w->best_since>=SW_SCAN) w->chose=true;
    *target=w->chose?w->candidate:0;
    data[0]='K'; data[1]='J'; data[2]=1; data[3]=0;
    put(data+4,w->token);
    put(data+8,w->chose?w->remote:0);
    w->sent=now;
    return true;
}

bool sw_receive(snap_wireless_t *w,uint32_t now,uint64_t source,uint64_t target,
                int8_t rssi,const uint8_t *data,size_t length)
{
    snap_link_t *l=&w->link;
    if (!data || length!=SW_BYTES || data[0]!='K' || data[1]!='J' || data[2]!=1 || data[3] ||
        !w->token || now-w->request>=SW_WINDOW || !source || source==l->self_id ||
        (target && target!=l->self_id) || l->manual_session) return false;
    uint32_t token=get(data+4),echo=get(data+8);
    if (!token || (target?echo!=w->token:echo!=0)) return false;
    if (!w->chose && (!w->candidate || rssi>w->peak || (rssi==w->peak && source<w->candidate))) {
        if (!w->candidate) w->best_since=now;
        w->candidate=source;
        w->remote=token;
        w->peak=rssi;
    }
    if (w->candidate!=source || w->remote!=token) return false;
    w->heard=now;
    if (!target || !w->chose) return false;
    uint32_t a=l->self_id<source?w->token:token;
    uint32_t b=l->self_id<source?token:w->token;
    l->manual_session=(a*31u+b)|1u;
    l->partner_id=source;
    l->rssi=rssi;
    w->paired=now;
    return true;
}
