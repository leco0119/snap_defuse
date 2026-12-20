// SPDX-License-Identifier: Apache-2.0
#include "include/app_game.h"
#include "deal_rng.h"

/* Twenty bits travel as four base-32 characters. Even the rules and the
   module set travel with the challenge, independent of local preferences. */
enum { TIME_SHIFT=7, FAULT_SHIFT=10, DEAL_SHIFT=13 };
static const char digits[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
_Static_assert(sizeof digits==33,"challenge alphabet");

unsigned sd_volume(uint8_t options) { return 3u-((options&SD_VOLUME_BITS)>>2); }

unsigned sd_duration(uint32_t code)
{
    static const uint16_t durations[]={60,90,120,150,180,210,240,300};
    return durations[(code>>TIME_SHIFT)&7];
}

unsigned sd_faults(uint32_t code) { return 1+((code>>FAULT_SHIFT)&3); }

bool sd_advanced(const sd_state_t *s)
{
    return s->mission==SD_FREE?(s->seed&SD_REVERSE_BIT)!=0:s->mission>=SD_CRISIS;
}

static unsigned chosen(uint32_t code)
{
    unsigned n=0;
    for (unsigned mask=code&SD_POOL_MASK;mask;mask&=mask-1) ++n;
    return n;
}

bool sd_code_valid(uint32_t code)
{
    unsigned n=chosen(code);
    return code<=SD_CODE_MASK && n>=2 && n<=SD_MAX_SLOTS && sd_faults(code)<=3;
}

char sd_character(unsigned digit) { return digits[digit&31]; }

void sd_format_code(char text[5],uint32_t code,unsigned length)
{
    for (unsigned i=0;i<4;i++)
        text[i]=i<length?sd_character(code>>(5*(length-1-i))):'_';
    text[4]=0;
}

/* Tier order doubles as display order. Within a tier a two-card draw
   takes two distinct entries and the maze always opens last. */
static const sd_module_t groups[3][3]={
    {MOD_THREE,MOD_FOUR,MOD_RUNES},
    {MOD_FIVE,MOD_GRAVITY,MOD_PULSE},
    {MOD_FIREWALL,MOD_SYNC,MOD_MAZE}
};

typedef struct { uint8_t easy,medium,hard; } recipe_t;
static const recipe_t recipes[]={
    {2,1,0}, {1,2,0}, {1,2,1}, {1,1,2}, {0,2,2}
};

bool sd_random_mission(unsigned mission)
{
    return mission>=SD_HYBRID && mission<=SD_FINAL;
}

sd_difficulty_t sd_difficulty(sd_module_t kind)
{
    for(unsigned tier=0;tier<3;tier++)
        for(unsigned i=0;i<3;i++)
            if(groups[tier][i]==kind) return (sd_difficulty_t)tier;
    return SD_EASY;
}

sd_difficulty_t sd_tier(unsigned mission,unsigned slot)
{
    if (!sd_random_mission(mission)) return sd_difficulty(sd_module(mission,slot));
    recipe_t r=recipes[mission-SD_HYBRID];
    return slot<=r.easy?SD_EASY:slot<=(unsigned)r.easy+r.medium?SD_MEDIUM:SD_HARD;
}

/* Each row selects zero, one or two of a group's three entries. */
static const uint8_t subsets[3][3]={{0},{1,2,4},{3,5,6}};

static unsigned prefixes(recipe_t r,uint8_t options[9])
{
    unsigned n=0;
    for(unsigned i=0;i<(r.easy?3u:1u);i++) {
        unsigned e=subsets[r.easy][i];
        if ((e&3)==3) continue; /* Three and four wires are alternatives. */
        for(unsigned j=0;j<3;j++) {
            unsigned m=subsets[r.medium][j];
            if ((e&3) && (m&1)) continue; /* At most one wire panel. */
            options[n++]=(uint8_t)(e | (m<<3));
        }
    }
    return n;
}

/* A local deck packs four module IDs in display order. The radio still
   transmits one seed, and the seven free-mode code bits keep their order. */
unsigned sd_layout(unsigned mission,uint32_t seed)
{
    unsigned deck=SD_POOL,shift=0;
    if (mission==SD_FREE) {
        for(unsigned i=0;i<7;i++) if(seed&(1u<<i)) {
            deck|=(MOD_FIVE+i)<<shift;
            shift+=4;
        }
        return deck;
    }
    if (!sd_random_mission(mission)) return mission;
    recipe_t r=recipes[mission-SD_HYBRID];
    uint8_t options[9];
    unsigned count=prefixes(r,options),suffixes=r.hard?3:1;
    uint32_t stream=(seed&0x7fffffffu) ^ (0x9e3779b9u*mission) ^ 0x44496b7au;
    unsigned index=(draw(&stream) ^ (seed>>31))%(count*suffixes);
    unsigned mask=options[index/suffixes] | (subsets[r.hard][index%suffixes]<<6);
    for(unsigned i=0;i<9;i++) if(mask&(1u<<i)) {
        deck|=(unsigned)groups[i/3][i%3]<<shift;
        shift+=4;
    }
    return deck;
}

unsigned sd_deck(const sd_state_t *s)
{
    if (s->maze.practice) return SD_POOL | (MOD_MAZE<<12);
    if (s->phase<SD_PLAY && sd_random_mission(s->mission)) return s->mission;
    return sd_layout(s->mission,s->seed);
}

uint32_t sd_redeal_seed(unsigned mission,uint32_t previous,uint32_t nonce)
{
    uint32_t stream=previous ^ (nonce*0x9e3779b9u);
    uint32_t next=draw(&stream);
    /* The top bit toggles the draw's low bit, changing its rank for
       every available pool size without an unbounded retry loop. */
    if (sd_layout(mission,next)==sd_layout(mission,previous)) next^=0x80000000u;
    return next;
}

static uint32_t shuffle(uint32_t previous)
{
    unsigned next=(previous>>DEAL_SHIFT)+1;
    return (previous&((1u<<DEAL_SHIFT)-1))|((next&127)<<DEAL_SHIFT);
}

static bool configure(sd_state_t *s,unsigned value)
{
    uint32_t code=s->draft;
    if (value<7) {
        unsigned bit=1u<<value;
        if (!(code&bit) && chosen(code)>=SD_MAX_SLOTS) return false;
        s->draft^=bit;
    } else if (value==SD_SHUFFLE) s->draft=shuffle(code);
    else if (value==SD_DURATION) {
        unsigned mask=7u<<TIME_SHIFT;
        s->draft=(code&~mask)|((code+(1u<<TIME_SHIFT))&mask);
    } else if (value==SD_FAULTS)
        s->draft=(code&~(3u<<FAULT_SHIFT))|((sd_faults(code)%3)<<FAULT_SHIFT);
    else if (value==SD_INVERT) s->draft^=SD_REVERSE_BIT;
    else if (value==SD_ACCEPT && sd_code_valid(code)) {
        s->mission=SD_FREE;
        s->maze=(mz_state_t){0};
        s->seed=code;
        s->puzzle=sd_mission_puzzle(code,SD_FREE);
        s->menu=SD_MAIN;
        s->draft=0;
    } else return false;
    return true;
}

bool sd_menu_input(sd_state_t *s,bool field,unsigned op,unsigned value)
{
    if (s->phase!=SD_LOBBY || !s->docked) return false;
    if (op==SD_MENU) {
        if (value==SD_MAIN) {
            if (s->menu==SD_MAIN || (!field && s->menu!=SD_SETUP)) return false;
            s->letters=0;
            s->draft=0;
        } else if (value==SD_SETUP) {
            if (s->menu!=SD_MAIN) return false;
        } else if (!field || !s->unlocked) return false;
        else if (value==SD_POOL_EDIT && s->menu==SD_MAIN) {
            s->draft=s->mission==SD_FREE?s->seed:
                ((s->seed&127)<<DEAL_SHIFT)|(2u<<FAULT_SHIFT)|(3u<<TIME_SHIFT)|3u;
        } else if (value==SD_CODE_ENTRY && s->menu==SD_POOL_EDIT) {
            s->draft=0;
            s->letters=0;
        } else return false;
        s->menu=(uint8_t)value;
        s->ready=0;
        return true;
    }
    if (op==SD_PREFERENCE && s->menu==SD_SETUP) {
        unsigned mask=value>>4,bits=value&SD_OPTIONS;
        if ((mask!=SD_SHOW_TIME && mask!=SD_NO_MOTOR && mask!=SD_VOLUME_BITS) || (bits&~mask))
            return false;
        s->options=(uint8_t)((s->options&~mask)|bits);
        return true;
    }
    if (!field || !s->unlocked) return false;
    if (op==SD_CUSTOMIZE && s->menu==SD_POOL_EDIT) return configure(s,value);
    if (op==SD_LETTER && s->menu==SD_CODE_ENTRY) {
        if (value==SD_ERASE && s->letters) {
            s->draft>>=5;
            s->letters--;
        } else if (value<32 && s->letters<4) {
            s->draft=(s->draft<<5)|value;
            if (++s->letters==4 && sd_code_valid(s->draft)) {
                s->menu=SD_POOL_EDIT;
                s->letters=0;
            }
        } else return false;
        return true;
    }
    return false;
}
