// SPDX-License-Identifier: Apache-2.0
#include "include/runes.h"
#include "deal_rng.h"

/* Any two columns share at most two glyphs. Every four-row subset is unique. */
static const uint8_t rune_table[RUNE_COLS][RUNE_ROWS]={
    { 0,  1, 12,  2,  3,  4},
    { 5,  6,  7,  0,  8, 13},
    { 9,  4, 10,  5, 14,  1},
    { 8, 11,  2, 15,  6,  9},
    {10,  3, 16,  7, 11, 17}
};

unsigned rune_at(unsigned column, unsigned row)
{
    return column<RUNE_COLS && row<RUNE_ROWS ? rune_table[column][row] : RUNE_COUNT;
}

rune_deal_t rune_deal(uint32_t seed)
{
    uint32_t stream=seed^0x52554e45u; /* RUNE, independent of wires and vents */
    rune_deal_t q={.column=(uint8_t)(draw(&stream)%RUNE_COLS),.order={0,1,2,3}};
    for (unsigned i=RUNE_KEYS-1;i;i--) {
        unsigned j=draw(&stream)%(i+1);
        uint8_t tmp=q.order[i];
        q.order[i]=q.order[j];
        q.order[j]=tmp;
    }
    /* Sample without replacement, keeping manual row order. */
    for (unsigned row=0,n=0;row<RUNE_ROWS && n<RUNE_KEYS;row++) {
        if (draw(&stream)%(RUNE_ROWS-row)<RUNE_KEYS-n) {
            q.key[q.order[n]]=rune_table[q.column][row];
            n++;
        }
    }
    return q;
}

unsigned rune_count(uint32_t marks)
{
    unsigned n=0;
    for (;marks;marks&=marks-1) n++;
    return n;
}

unsigned rune_match(uint32_t marks)
{
    if (rune_count(marks)!=RUNE_KEYS) return RUNE_COLS;
    unsigned found=RUNE_COLS;
    for (unsigned c=0;c<RUNE_COLS;c++) {
        uint32_t set=0;
        for (unsigned r=0;r<RUNE_ROWS;r++) set|=1u<<rune_table[c][r];
        if ((set&marks)==marks) {
            if (found!=RUNE_COLS) return RUNE_COLS;
            found=c;
        }
    }
    return found;
}

uint32_t rune_toggle(uint32_t marks, unsigned glyph)
{
    if (glyph>=RUNE_COUNT) return marks;
    uint32_t bit=1u<<glyph;
    if (!(marks&bit) && rune_count(marks)>=RUNE_KEYS) return marks;
    return marks^bit;
}
