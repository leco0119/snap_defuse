// SPDX-License-Identifier: Apache-2.0
#include "include/app_game_sync.h"

static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i=0; i<4; ++i) p[i] = (uint8_t)(value >> (8*i));
}

static uint32_t get32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void put16(uint8_t *p, uint16_t n)
{
    p[0]=(uint8_t)n;
    p[1]=(uint8_t)(n>>8);
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1]<<8);
}

void sd_pack_command(sd_input_t input, uint16_t epoch, sd_command_t *wire)
{
    *wire=(sd_command_t){{'K','I',2,input.source,input.op,input.value}};
    put32(wire->bytes+6,input.round);
    put32(wire->bytes+10,input.sequence);
    put16(wire->bytes+14,epoch);
}

bool sd_handle_command(sd_peer_t *host, uint8_t source, const sd_command_t *wire)
{
    const uint8_t *p=wire->bytes;
    if (p[0]!='K'||p[1]!='I'||p[2]!=2||p[3]!=source||source>1||p[4]>=SD_OP_END) return false;
    if ((p[4]==SD_GATE || p[4]==SD_MOVE || p[4]==SD_CHART) && get16(p+14)!=host->game.state.fw.epoch) return false;
    if ((p[4]==SD_AXIS || p[4]==SD_TRIGGER) && get16(p+14)!=host->game.state.sl.epoch) return false;
    sd_input_t input={get32(p+6),get32(p+10),source,p[4],p[5]};
    return sd_apply(&host->game,input);
}

/* Four time splits and state from all module families fit in 80 bytes.
   The campaign deal is derived from the seed and stable mission ID. */
enum { KD_PAIR=4, KD_DRILL=6, KD_FREE=7, KD_CAMPAIGN=9 };

static unsigned format(const sd_state_t *s)
{
    if (s->maze.practice) return KD_DRILL;
    if (s->mission==SD_FREE) return KD_FREE;
    return s->mission>=SD_HYBRID?KD_CAMPAIGN:KD_PAIR;
}

static void put24(uint8_t *p, uint32_t n)
{
    put16(p,(uint16_t)n);
    p[2]=(uint8_t)(n>>16);
}

static uint32_t get24(const uint8_t *p)
{
    return get16(p) | (uint32_t)p[2]<<16;
}

/* The map and lock stay live until the last card opens. At that point
   their completed states can be recovered and the maze owns these bytes. */
static bool maze_payload(const sd_state_t *s)
{
    return s->maze.practice || sd_module(sd_deck(s),s->focus)==MOD_MAZE || sd_done(s,MOD_MAZE);
}

/* A mixed deck has at most one panel. A medium five-wire card may
   follow the easy rune card, so its cut mask can live in slot two. */
static unsigned wire_index(const sd_state_t *s)
{
    return sd_wire_panel(s,2)?1:0;
}

static void publish_master(uint8_t *p,const sd_state_t *s)
{
    p[2]=(uint8_t)format(s);
    p[13]=(uint8_t)(s->docked | s->can_snap<<1 | s->retry_dock<<2 | s->tp.band<<3 |
                    (s->rune_wrong&4)<<5);
    p[14]=(uint8_t)(s->cut[wire_index(s)] | s->last_wire<<5);
    p[15]=(uint8_t)(s->tp.error | s->rune_step<<3 | (s->rune_wrong&3)<<6);
    put24(p+28,s->remaining);
    put24(p+31,s->elapsed);
    for (unsigned i=0;i<4;i++) put24(p+34+3*i,s->split[i]);
    put16(p+46,(uint16_t)s->apart_ms);
    put16(p+48,(uint16_t)s->note_ms);
    put16(p+50,s->sl.epoch);
    put24(p+64,s->sl.first?s->sl.pressed_at:s->sl.delta_ms);
    if (maze_payload(s)) {
        const mz_state_t *m=&s->maze;
        p[67]=(uint8_t)(s->rune_step | s->rune_wrong<<4);
        p[68]=(uint8_t)(s->sl.first | m->phase<<2 | m->hit<<5);
        put16(p+69,m->x); put16(p+71,m->y);
        put16(p+73,m->clock); put16(p+75,m->hold);
        p[77]=(uint8_t)(m->horizontal+MZ_LIMIT);
        p[78]=(uint8_t)(m->vertical+MZ_LIMIT);
        p[79]=(uint8_t)(m->relay | m->practice<<1 | m->map<<2);
        return;
    }
    p[69]=(uint8_t)(s->fw.gate | s->sl.first<<2 | s->fw.last_hit<<4);
    p[78]=s->sl.x; p[79]=s->sl.y;
}

static bool read_maze(sd_state_t *s,const uint8_t *p)
{
    mz_state_t *m=&s->maze;
    m->phase=(p[68]>>2)&7;
    m->hit=p[68]>>5;
    m->x=get16(p+69); m->y=get16(p+71);
    m->clock=get16(p+73); m->hold=get16(p+75);
    m->horizontal=(int8_t)(p[77]-MZ_LIMIT);
    m->vertical=(int8_t)(p[78]-MZ_LIMIT);
    m->relay=(p[79]&1)!=0; m->practice=(p[79]&2)!=0;
    m->map=p[79]>>2;
    if (m->map>=MZ_MAPS || (!m->practice && m->map!=sd_maze_map(s->mission,s->seed))) return false;
    if (m->practice!=(p[2]==KD_DRILL)) return false;
    s->sl.first=p[68]&3;
    s->sl.epoch=get16(p+50);
    if (s->sl.first) s->sl.pressed_at=get24(p+64);
    else s->sl.delta_ms=get24(p+64);
    if (p[77]>2*MZ_LIMIT || p[78]>2*MZ_LIMIT || m->phase>MZ_DONE ||
        m->hit>MZ_SWEEP || (m->phase==MZ_HIT)!=(m->hit!=0) || m->clock>=mz_period(m->map) ||
        m->hold>=(m->phase==MZ_HIT?MZ_RETRY:MZ_HOLD) || m->x>MZ_W*MZ_UNIT || m->y>MZ_H*MZ_UNIT ||
        s->sl.first>SL_EXPERT || s->sl.pressed_at>s->elapsed || s->sl.delta_ms>s->elapsed ||
        (s->sl.first && (m->phase!=MZ_DOCKED || !sd_in_maze(s))) ||
        (m->phase>=MZ_DOCKED && !m->relay)) return false;
    if (m->practice) {
        if (s->mission!=SD_FINAL || s->solved || s->strikes || s->remaining || s->vents ||
            (s->note && s->note!=SD_LATE)) return false;
        if (s->phase<SD_PLAY) return !s->elapsed && !m->x && !m->y && !m->phase &&
            !m->clock && !m->hold && !m->relay && !m->horizontal && !m->vertical && !s->sl.epoch;
        return sd_in_maze(s);
    }
    unsigned slot=sd_slot(sd_deck(s),MOD_MAZE);
    if (!slot || (m->phase==MZ_DONE)!=sd_done(s,MOD_MAZE) ||
        (m->hit && s->result!=SD_STRIKES && !(sd_max_strikes(s)>1 && s->strikes &&
         (s->phase==SD_PLAY || s->result==SD_TIMEOUT)))) return false;
    unsigned prior=(1u<<(slot-1))-1;
    if (s->focus==slot || sd_done(s,MOD_MAZE)) return (s->solved&prior)==prior;
    return !m->x && !m->y && !m->phase && !m->relay;
}

static bool read_master(sd_state_t *s,const uint8_t *p)
{
    s->docked=(p[13]&1)!=0;
    s->can_snap=(p[13]&2)!=0;
    s->retry_dock=(p[13]&4)!=0;
    s->tp.band=(p[13]>>3)&15;
    s->tp.error=p[15]&7;
    s->remaining=get24(p+28);
    s->elapsed=get24(p+31);
    s->apart_ms=get16(p+46);
    s->note_ms=get16(p+48);
    uint32_t assigned=0;
    for (unsigned i=0;i<4;i++) {
        s->split[i]=get24(p+34+3*i);
        assigned+=s->split[i];
    }
    if (maze_payload(s) && !read_maze(s,p)) return false;
    unsigned deck=sd_deck(s);
    for (unsigned i=sd_slots(deck);i<4;++i) if (s->split[i]) return false;
    if (assigned>s->elapsed || s->remaining>sd_limit_ms(s) || s->apart_ms>SD_SEPARATE_MS ||
        (!s->maze.practice && s->elapsed+s->remaining>sd_limit_ms(s)+SD_BUFFER_MS) ||
        s->strikes>sd_max_strikes(s) ||
        (s->result==SD_STRIKES)!=(s->strikes==sd_max_strikes(s)) ||
        (s->phase==SD_PLAY && sd_complete(s)) || s->tp.error>TP_BAND ||
        s->tp.band>TP_BANDS || (!sd_slot(deck,MOD_PULSE) && s->tp.band)) return false;
    unsigned index=wire_index(s),panel=sd_wire_panel(s,index+1);
    s->cut[index]=p[14]&31;
    s->last_wire=p[14]>>5;
    if ((!panel && p[14]) || s->cut[index]>=(1u<<(panel+2)) ||
        (s->last_wire && !(s->cut[index]&(1u<<(s->last_wire-1))))) return false;
    s->rune_step=(p[15]>>3)&7;
    s->rune_wrong=(p[15]>>6)|((p[13]&128)>>5);
    if ((!sd_rune_slot(deck) && (s->rune_step || s->rune_wrong)) ||
        s->rune_step>RUNE_KEYS || s->rune_wrong>RUNE_KEYS ||
        ((s->rune_step==RUNE_KEYS)!=sd_done(s,MOD_RUNES)) ||
        (s->phase<SD_PLAY && (s->rune_step || s->rune_wrong)) ||
        (s->rune_wrong && (s->focus!=sd_rune_slot(deck) || s->rune_step==RUNE_KEYS ||
         (s->note!=SD_WRONG_RUNE && s->result!=SD_STRIKES)))) return false;
    if (maze_payload(s)) {
        if (p[67]!=(s->rune_step | s->rune_wrong<<4)) return false;
        if (sd_done(s,MOD_FIREWALL)) {
            s->fw=fw_deal(s->seed);
            s->fw.chart=s->fw.layout+1;
            s->fw.safe=s->fw.pos=s->fw.goal;
        }
        return true;
    }
    s->sl=(sl_state_t){.x=p[78],.y=p[79],.epoch=get16(p+50),.first=(p[69]>>2)&3};
    if (s->sl.first) s->sl.pressed_at=get24(p+64);
    else s->sl.delta_ms=get24(p+64);
    s->fw.gate=p[69]&3;
    s->fw.last_hit=p[69]>>4;
    s->fw.goal=s->phase>=SD_PLAY && sd_slot(sd_deck(s),MOD_FIREWALL)?fw_deal(s->seed).goal:0;
    return true;
}

/* Snapshot carries the input watermark and stable role assignment across handover. */
void sd_publish(sd_peer_t *src, sd_packet_t *packet)
{
    const sd_state_t *s = &src->game.state;
    *packet = (sd_packet_t){{'K','D',4,s->phase,s->agent,s->ready,s->mission,s->strikes,
        s->solved,s->focus,s->vents,s->result,s->note,s->docked,s->can_snap,s->last_wire}};
    uint8_t *p = packet->bytes;
    put32(p+16,++src->revision);
    put32(p+20,s->round);
    put32(p+24,s->seed);
    put32(p+52,src->game.seen[0]);
    put32(p+56,src->game.seen[1]);
    put32(p+60,src->game.last_session);
    /* The flagged header keeps the 80-byte budget. Editor data borrows
       the unused remaining-time field only in an unarmed lobby. */
    if (s->options || s->manual || s->menu || s->unlocked || s->latch) {
        p[3]|=(uint8_t)(s->options<<3);
        p[4]|=(uint8_t)(s->unlocked<<1 | s->menu<<2 | s->letters<<4 | s->manual<<7);
        p[5]|=(uint8_t)(s->latch<<2);
    }
    if (format(s)==KD_PAIR) {
        put32(p+28,s->remaining);
        put32(p+32,s->elapsed);
        put32(p+36,s->split[0]);
        put32(p+40,s->split[1]);
        put32(p+44,s->apart_ms);
        put32(p+48,s->note_ms);
        p[64]=s->cut[0]; p[65]=s->cut[1]; p[66]=s->retry_dock;
        if (sd_rune_slot(sd_deck(s))) p[65]=(uint8_t)(s->rune_step | (s->rune_wrong<<4));
        if (s->mission==SD_TACTILE) { p[64]=s->tp.band; p[65]=s->tp.error; }
    }
    if (s->mission==SD_TANDEM) {
        const sl_state_t *t=&s->sl;
        p[67]=t->x; p[68]=t->y; p[69]=t->first;
        put32(p+70,t->pressed_at);
        put32(p+74,t->delta_ms);
        put16(p+78,t->epoch);
        goto header;
    }
    const fw_state_t *f=&s->fw;
    p[67]=f->pos; p[68]=f->safe; p[69]=f->gate;
    /* Cells occupy five bits. Distinguish atlas snapshots from the old
       fixed map and bind the expert's selection to this round's layout. */
    if (sd_slot(sd_deck(s),MOD_FIREWALL) && s->phase>=SD_PLAY) {
        p[67]|=(uint8_t)((f->layout+1)<<5);
        p[68]|=(uint8_t)(f->chart<<5);
    }
    put16(p+70,f->left_ms);
    put16(p+72,f->cool_ms[0]);
    put16(p+74,f->cool_ms[1]);
    put16(p+76,f->epoch);
    p[78]=f->last_hit; p[79]=f->goal;
    if (format(s)!=KD_PAIR) publish_master(p,s);
header:
    if (s->options || s->manual || s->menu || s->unlocked || s->latch) p[2]|=128;
    if (s->menu>=SD_POOL_EDIT) put24(p+28,s->draft);
}

static bool valid_lock(const sd_state_t *s)
{
    const sl_state_t *t=&s->sl;
    if (s->note==SD_BAD_MAP && !sd_in_map(s)) return false;
    if (maze_payload(s))
        return s->note<SD_OVERLOAD || (s->note==SD_OVERLOAD && sd_in_maze(s) && sd_max_strikes(s)>1) || (s->note==SD_LATE && s->maze.phase==MZ_DOCKED &&
                t->delta_ms>SL_WINDOW_MS && !t->first && sd_in_maze(s));
    if (!sd_slot(sd_deck(s),MOD_SYNC))
        return !t->x && !t->y && !t->epoch && !t->first && !t->pressed_at && !t->delta_ms &&
               (s->note<SD_OVERLOAD || s->note==SD_BAD_MAP);
    bool active=sd_in_sync(s);
    if (t->x>SL_MAX || t->y>SL_MAX || t->first>SL_EXPERT ||
        (t->first && (!active || t->delta_ms)) || (!t->first && t->pressed_at) ||
        t->pressed_at>s->elapsed || t->delta_ms>s->elapsed ||
        (s->note>=SD_OVERLOAD && s->note<=SD_OUTSIDE && (!active || t->first)) ||
        (s->note==SD_LATE && t->delta_ms<=SL_WINDOW_MS)) return false;
    if (s->phase<SD_PLAY) return !t->x && !t->y && !t->epoch;
    sl_deal_t q=sl_deal(s->seed);
    for (unsigned i=0;i<SL_HAZARDS;i++)
        if (sl_contains(q.hazard[i],t->x,t->y)) return false;
    return !sd_done(s,MOD_SYNC) || (sl_contains(q.goal,t->x,t->y) && t->delta_ms<=SL_WINDOW_MS);
}

static bool valid_map(const sd_state_t *s)
{
    const fw_state_t *f=&s->fw;
    if (f->pos>=FW_CELLS || f->gate>FW_B || f->chart>FW_MAPS ||
        !fw_safe(f->layout,f->safe) || !fw_safe(f->layout,f->goal) ||
        f->left_ms>FW_OPEN_MS || (!!f->gate!=!!f->left_ms) ||
        f->cool_ms[0]>FW_COOL_MS || f->cool_ms[1]>FW_COOL_MS || f->last_hit>SD_HIT_LASER ||
        (f->gate && !sd_in_map(s))) return false;
    if (s->phase<SD_PLAY || !sd_slot(sd_deck(s),MOD_FIREWALL)) return true;
    fw_state_t deal=fw_deal(s->seed);
    unsigned gate=fw_gate_at(f->layout,f->pos);
    if (f->layout!=deal.layout || f->goal!=deal.goal || (gate && gate!=f->gate) ||
        sd_done(s,MOD_FIREWALL)!=(f->pos==f->goal)) return false;
    if (s->note==SD_BAD_MAP && (!f->chart || fw_matched(f) || !s->note_ms ||
        s->note_ms>FW_MISMATCH_MS)) return false;
    return fw_matched(f) || (!f->gate && f->pos==deal.pos && f->safe==deal.pos);
}

static bool read_pair(sd_state_t *s,const uint8_t *p)
{
    unsigned rune=sd_rune_slot(sd_deck(s));
    bool tactile=s->mission==SD_TACTILE;
    bool mixed=s->mission==SD_FIREWALL || rune;
    if (p[13]>1 || p[14]>1 || p[66]>1 || p[15]>4 || (!mixed && p[9]==1 && p[15]>3) ||
        p[64]>(tactile?TP_BANDS:mixed?15:7) || (!rune && p[65]>(tactile?TP_BAND:mixed?0:15))) return false;
    s->docked=p[13]!=0; s->can_snap=p[14]!=0; s->retry_dock=p[66]!=0;
    s->last_wire=p[15];
    s->remaining=get32(p+28); s->elapsed=get32(p+32);
    s->split[0]=get32(p+36); s->split[1]=get32(p+40);
    s->apart_ms=get32(p+44); s->note_ms=get32(p+48);
    if (tactile) {
        s->tp.band=p[64]; s->tp.error=p[65];
        if (s->last_wire) return false;
    } else {
        s->cut[0]=p[64];
        if (rune) {
            s->rune_step=p[65]&15; s->rune_wrong=p[65]>>4;
            if (s->rune_step>RUNE_KEYS || s->rune_wrong>RUNE_KEYS ||
                ((s->rune_step==RUNE_KEYS)!=sd_done(s,MOD_RUNES)) ||
                (s->phase<SD_PLAY && p[65]) ||
                (s->rune_wrong && (s->focus!=rune || s->rune_step==RUNE_KEYS ||
                 (s->note!=SD_WRONG_RUNE && s->result!=SD_STRIKES)))) return false;
        } else s->cut[1]=p[65];
    }
    if (s->mission==SD_TANDEM) {
        if (s->last_wire || s->cut[0]) return false;
        s->sl=(sl_state_t){.x=p[67],.y=p[68],.first=p[69],.pressed_at=get32(p+70),
                          .delta_ms=get32(p+74),.epoch=get16(p+78)};
    }
    return true;
}

bool sd_receive(sd_peer_t *dest, uint8_t source, const sd_packet_t *packet)
{
    sd_packet_t copy=*packet;
    uint8_t *p=copy.bytes;
    uint8_t menu=0,options=0,letters=0,latch=0;
    bool manual=false,unlocked=false;
    uint32_t draft=0;
    if (p[2]&128) {
        p[2]&=127;
        options=p[3]>>3; p[3]&=7;
        manual=(p[4]&128)!=0; unlocked=(p[4]&2)!=0;
        menu=(p[4]>>2)&3; letters=(p[4]>>4)&7;
        p[4]&=1;
        latch=p[5]>>2; p[5]&=3;
        if (options>SD_OPTIONS || (menu && (p[3]!=SD_LOBBY || p[5])) ||
            (menu>=SD_POOL_EDIT && !unlocked) || letters>4 || (letters && menu!=SD_CODE_ENTRY) ||
            (latch && (!manual || p[3]!=SD_VENT || latch>8))) return false;
        if (menu>=SD_POOL_EDIT) {
            draft=get24(p+28);
            if (draft>SD_CODE_MASK || (menu==SD_CODE_ENTRY && (draft>>(5*letters)))) return false;
            put24(p+28,0);
        }
    }
    sd_game_t *g=&dest->game;
    if (p[0]!='K' || p[1]!='D' || source!=g->state.agent ||
        p[3]>SD_RESULT || p[4]>1 || p[5]>3 || p[6]>SD_FREE || p[7]>3 ||
        p[10]>SD_VENTS ||
        p[11]>SD_STRIKES || p[12]>SD_BAD_MAP ||
        ((p[10]==SD_VENTS)!=(p[11]==SD_CLEAR)) || ((p[3]==SD_RESULT)!=(p[11]!=SD_NONE)) ||
        get32(p+16)<=dest->revision || get32(p+20)<g->state.round) return false;

    /* Validate a candidate before replacing the replica or its watermark. */
    sd_state_t next={
        .menu=menu,.options=options,.draft=draft,.letters=letters,.manual=manual,.latch=latch,.unlocked=unlocked,
        .phase=p[3],.agent=p[4],.ready=p[5],.mission=p[6],.strikes=p[7],.solved=p[8],
        .focus=p[9],.vents=p[10],.result=p[11],.note=p[12],.round=get32(p+20),.seed=get32(p+24)};
    unsigned slots;
    if (next.mission==SD_FREE && (!unlocked || !sd_code_valid(next.seed))) return false;
    if (p[2]==KD_DRILL && next.mission==SD_FINAL && (p[79]&2)) next.maze.practice=true;
    slots=sd_slots(sd_deck(&next));
    if (p[2]!=format(&next) ||
        next.solved>sd_full_mask(sd_deck(&next)) || next.focus>slots) return false;
    if (sd_slot(sd_deck(&next),MOD_MAZE) && !g->maze_enabled) return false;
    if (next.mission!=SD_TANDEM && !maze_payload(&next))
        next.fw=(fw_state_t){.pos=p[67],.safe=p[68],.gate=p[69],.left_ms=get16(p+70),
             .cool_ms={get16(p+72),get16(p+74)},.epoch=get16(p+76),.last_hit=p[78],.goal=p[79]};
    if (!maze_payload(&next) && next.phase>=SD_PLAY && sd_slot(sd_deck(&next),MOD_FIREWALL)) {
        unsigned map_id=p[67]>>5;
        if (!map_id || map_id>FW_MAPS) return false;
        next.fw.layout=(uint8_t)(map_id-1);
        next.fw.chart=p[68]>>5;
        next.fw.pos&=31;
        next.fw.safe&=31;
    }
    if (p[2]!=KD_PAIR) {
        if (!read_master(&next,p)) return false;
    } else if (!read_pair(&next,p)) return false;
    if (latch && (!next.can_snap || !next.note_ms || next.note_ms>SD_SWIPE_WINDOW)) return false;
    sd_module_t focus=sd_module(sd_deck(&next),next.focus);
    if ((next.vents && (next.phase<SD_VENT || !sd_complete(&next))) ||
        (next.phase==SD_VENT && !sd_complete(&next)) || (next.can_snap && next.phase!=SD_VENT) ||
        (next.phase<SD_PLAY && (next.solved || next.focus || next.tp.band || next.tp.error || (p[2]!=KD_PAIR && next.cut[0]))) ||
        (next.note==SD_TACTILE_MISS && (!next.tp.error || next.phase!=SD_PLAY ||
         (focus!=MOD_GRAVITY && focus!=MOD_PULSE))) ||
        ((sd_slot(sd_deck(&next),MOD_GRAVITY) || sd_slot(sd_deck(&next),MOD_PULSE)) && !g->tactile_enabled) ||
        (next.note==SD_WRONG_RUNE && (!next.rune_wrong || next.phase!=SD_PLAY)) ||
        !valid_lock(&next) || !valid_map(&next)) return false;
    bool pending=sd_random_mission(next.mission) && (next.phase<SD_PLAY || next.maze.practice);
    if (!pending) {
        bool fresh=!dest->revision || next.seed!=g->state.seed || next.mission!=g->state.mission ||
                   (g->state.phase<SD_PLAY && next.phase>=SD_PLAY);
        next.puzzle=fresh?sd_mission_puzzle(next.seed,next.mission):g->state.puzzle;
    }
    unsigned index=wire_index(&next),panel=sd_wire_panel(&next,index+1);
    if (p[2]!=KD_PAIR && panel) {
        unsigned correct=sd_choice(&next.puzzle,panel).number;
        if (!!(next.cut[index] & (1u<<(correct-1)))!=sd_done(&next,(sd_module_t)panel)) return false;
    }
    if (p[2]!=KD_PAIR && sd_done(&next,MOD_PULSE) &&
        next.tp.band!=tp_band(tp_deal(next.seed).pattern,&next.puzzle)) return false;
    dest->revision=get32(p+16);
    g->state=next;
    g->seen[0]=get32(p+52);
    g->seen[1]=get32(p+56);
    g->last_session=get32(p+60);
    return true;
}

sd_pose_t sd_observe(const snap_link_t links[2], bool online)
{
    const snap_link_t *a = links, *b = links+1;
    bool paired = a->partner_id == b->self_id && b->partner_id == a->self_id;
    if (paired && (a->manual_session || b->manual_session)) {
        bool matched=a->manual_session && a->manual_session==b->manual_session;
        return (sd_pose_t){.manual=matched,.online=matched && online,.session=a->manual_session};
    }
    bool confirmed = paired && a->docked && b->docked && a->docked_session == b->docked_session &&
        a->local_edge == b->peer_edge && a->peer_edge == b->local_edge && a->rotation == b->rotation;
    return (sd_pose_t){.online=online && paired, .confirmed=confirmed, .session=a->docked_session,
        .edge={a->local_edge,b->local_edge}, .rotation=a->rotation,
        .apart=paired && !a->docked && !b->docked && !a->detected_edges && !b->detected_edges};
}
