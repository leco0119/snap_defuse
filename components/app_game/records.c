// SPDX-License-Identifier: Apache-2.0
#include "include/records.h"

uint8_t sd_stars(const sd_state_t *s)
{
    if (s->mission>SD_FREE || s->maze.practice || s->phase!=SD_RESULT ||
        s->result!=SD_CLEAR) return 0;
    if (!s->strikes && s->remaining>=sd_limit_ms(s)*3/10) return 3;
    return s->strikes<=1?2:1;
}

static bool improve(sd_profile_t *p,unsigned m,uint16_t time_cs,uint8_t stars)
{
    if (!time_cs || !stars) return false;
    bool faster=!p->time_cs[m] || time_cs<p->time_cs[m];
    bool higher=stars>p->stars[m];
    if (faster) p->time_cs[m]=time_cs;
    if (higher) p->stars[m]=stars;
    return faster || higher;
}

uint16_t sd_cleared(const sd_profile_t *p)
{
    uint16_t bits=0;
    for (unsigned i=0;i<SD_MISSIONS;i++)
        if (p->stars[i]) bits|=(uint16_t)(1u<<i);
    return bits;
}

bool sd_merge(sd_profile_t *dest,const sd_profile_t *source)
{
    bool changed=false;
    for (unsigned i=0;i<SD_MISSIONS;++i)
        changed|=improve(dest,i,source->time_cs[i],source->stars[i]);
    return changed;
}

static bool same(const sd_book_t *b,const sd_state_t *s)
{
    return b->settled && b->round==s->round && b->seed==s->seed && b->mission==s->mission;
}

bool sd_record(sd_book_t *b,const sd_state_t *s)
{
    uint8_t stars=sd_stars(s);
    if (!stars || s->mission==SD_FREE) {
        b->settled=false;
        return false;
    }
    if (same(b,s) || s->elapsed<10 || s->elapsed>sd_limit_ms(s)+SD_BUFFER_MS) return false;
    b->previous_cs=b->profile.time_cs[s->mission];
    b->mission=s->mission;
    b->round=s->round;
    b->seed=s->seed;
    b->settled=true;
    return improve(&b->profile,s->mission,(uint16_t)(s->elapsed/10),stars);
}

sd_score_t sd_score(const sd_book_t *b,const sd_state_t *s)
{
    if (s->mission>=SD_MISSIONS || s->maze.practice) return (sd_score_t){0};
    sd_score_t v={.best_cs=b->profile.time_cs[s->mission],.best_stars=b->profile.stars[s->mission]};
    if (same(b,s) && sd_stars(s)) {
        v.previous_cs=b->previous_cs;
        v.new_time=s->elapsed/10==v.best_cs && (!v.previous_cs || v.best_cs<v.previous_cs);
    }
    return v;
}

/* CRC-16/CCITT-FALSE over header and entries. */
static uint16_t checksum(const sd_save_t *save)
{
    uint16_t crc=0xffff;
    for (unsigned i=0;i<sizeof save->bytes-2;i++) {
        crc^=(uint16_t)(save->bytes[i]<<8);
        for (int bit=0;bit<8;bit++)
            crc=(uint16_t)((crc<<1)^((crc&0x8000)?0x1021:0));
    }
    return crc;
}

void sd_encode(const sd_profile_t *p,sd_save_t *out)
{
    uint8_t *b=out->bytes;
    *b++='S'; *b++='D'; *b++=1; *b++=SD_MISSIONS;
    for (unsigned i=0;i<SD_MISSIONS;i++) {
        *b++=(uint8_t)p->time_cs[i];
        *b++=(uint8_t)(p->time_cs[i]>>8);
        *b++=p->stars[i];
    }
    uint16_t crc=checksum(out);
    *b++=(uint8_t)crc;
    *b=(uint8_t)(crc>>8);
}

bool sd_decode(sd_profile_t *p,const sd_save_t *in)
{
    const uint8_t *b=in->bytes;
    if (b[0]!='S' || b[1]!='D' || b[2]!=1 || b[3]!=SD_MISSIONS) return false;
    b+=4;
    sd_profile_t tmp={0};
    for (unsigned i=0;i<SD_MISSIONS;i++,b+=3) {
        tmp.time_cs[i]=(uint16_t)(b[0]|b[1]<<8);
        tmp.stars[i]=b[2];
        if (tmp.stars[i]>3 || (!tmp.stars[i])!=(!tmp.time_cs[i])) return false;
    }
    if ((b[0]|b[1]<<8)!=checksum(in)) return false;
    *p=tmp;
    return true;
}
