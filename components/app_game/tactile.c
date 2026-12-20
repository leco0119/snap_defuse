// SPDX-License-Identifier: Apache-2.0
#include "include/tactile.h"
#include "deal_rng.h"
#include <stdlib.h>
#include <string.h>

tp_deal_t tp_deal(uint32_t seed)
{
    /* Separate stream from the casing, wires and final contacts. */
    static const char vowels[]="AEIOU", consonants[]="BCDFGHJKLMNPRSTVWXYZ";
    uint32_t stream=seed^0x54414354u;
    tp_deal_t q={0};
    q.color=(uint8_t)(draw(&stream)%4);
    q.label=(uint8_t)(draw(&stream)%4);
    q.strip=(uint8_t)(draw(&stream)%4);
    q.pattern=(uint8_t)(draw(&stream)%TP_BANDS);
    bool vowel=(draw(&stream)&1)!=0;
    unsigned letter=draw(&stream);
    q.letter=vowel?vowels[letter%(sizeof vowels-1)]:consonants[letter%(sizeof consonants-1)];
    return q;
}

bool tp_tap(tp_deal_t q, unsigned batteries)
{
    return (batteries>=2 && q.label==TP_DETONATE) || (q.color==SD_RED && q.label==TP_HOLD);
}

static bool in_range(unsigned strip, int roll, int pitch, int margin)
{
    switch (strip) {
    case TP_BLUE:   return roll<=-TP_SIDE_DEG+margin;
    case TP_YELLOW: return roll>=TP_SIDE_DEG-margin;
    case TP_GREEN:  return pitch>=TP_FORWARD_DEG-margin;
    case TP_WHITE:  return abs(roll)<=TP_FLAT_DEG+margin && abs(pitch)<=TP_FLAT_DEG+margin;
    default: return false;
    }
}

bool tp_locked(unsigned strip, int roll, int pitch)
{
    return in_range(strip,roll,pitch,0);
}

static bool pose_ok(const tp_state_t *t, unsigned strip)
{
    if (!t->pressed || t->hold_ms<TP_HOLD_MS || t->tilt_unavailable) return false;
    return in_range(strip,t->roll,t->pitch,t->pose_locked?TP_RELEASE_MARGIN_DEG:0);
}

void tp_update_lock(tp_state_t *t, unsigned strip)
{
    t->pose_locked=pose_ok(t,strip);
}

unsigned tp_digit(unsigned strip)
{
    static const uint8_t digits[]={4,5,2,1};
    return strip<4?digits[strip]:10;
}

bool tp_digit_visible(uint32_t remaining_ms, unsigned digit)
{
    /* Match the LED display's rounding. Never count the fractional digit. */
    unsigned sec=((remaining_ms+99)/100)/10;
    return sec%10==digit || sec/10%6==digit || sec/60%10==digit || sec/600%10==digit;
}

tp_error_t tp_release(tp_deal_t q, const tp_state_t *t, unsigned batteries, uint32_t ms)
{
    bool held=t->hold_ms>=TP_HOLD_MS;
    if (tp_tap(q,batteries)) return held?TP_WANT_TAP:TP_OK;
    if (!held) return TP_WANT_HOLD;
    if (!pose_ok(t,q.strip)) return TP_POSE;
    return tp_digit_visible(ms,tp_digit(q.strip))?TP_OK:TP_CLOCK;
}

bool tp_vowel(const sd_puzzle_t *p)
{
    return strpbrk(p->serial,"AEIOU")!=NULL;
}

unsigned tp_band(unsigned pattern, const sd_puzzle_t *p)
{
    return 1+(pattern+p->frk+tp_vowel(p))%TP_BANDS;
}

unsigned tp_beat_ms(unsigned pattern, unsigned index)
{
    if (index>=TP_BEATS) return 0;
    return (pattern & (1u<<(TP_BEATS-1-index)))?TP_LONG_MS:TP_SHORT_MS;
}

unsigned tp_active_beat(unsigned pattern, unsigned elapsed_ms)
{
    for (unsigned i=0;i<TP_BEATS;i++) {
        unsigned duration=tp_beat_ms(pattern,i);
        if (elapsed_ms<duration) return i+1;
        if (elapsed_ms<duration+TP_GAP_MS) return 0;
        elapsed_ms-=duration+TP_GAP_MS;
    }
    return 0;
}

void tp_tick(tp_state_t *t, uint32_t dt)
{
    if (t->pressed)
        t->hold_ms=dt>=(uint32_t)(TP_HOLD_MS-t->hold_ms)?TP_HOLD_MS:(uint16_t)(t->hold_ms+dt);
    t->play_ms=dt>=t->play_ms?0:(uint16_t)(t->play_ms-dt);
}

void tp_cancel(tp_state_t *t)
{
    t->pressed=false;
    t->pose_locked=false;
    t->hold_ms=0;
    t->play_ms=0;
}
