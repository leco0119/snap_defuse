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
    if (p[0]!='K'||p[1]!='I'||p[2]!=2||p[3]!=source||source>1||p[4]>SD_GATE) return false;
    if ((p[4]==SD_GATE || p[4]==SD_MOVE) && get16(p+14)!=host->game.state.fw.epoch) return false;
    sd_input_t input={get32(p+6),get32(p+10),source,p[4],p[5]};
    return sd_apply(&host->game,input);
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
    put32(p+28,s->remaining);
    put32(p+32,s->elapsed);
    put32(p+36,s->split[0]);
    put32(p+40,s->split[1]);
    put32(p+44,s->apart_ms);
    put32(p+48,s->note_ms);
    put32(p+52,src->game.seen[0]);
    put32(p+56,src->game.seen[1]);
    put32(p+60,src->game.last_session);
    p[64]=s->cut[0]; p[65]=s->cut[1]; p[66]=s->retry_dock;
    const fw_state_t *f=&s->fw;
    p[67]=f->pos; p[68]=f->safe; p[69]=f->gate;
    put16(p+70,f->left_ms);
    put16(p+72,f->cool_ms[0]);
    put16(p+74,f->cool_ms[1]);
    put16(p+76,f->epoch);
    p[78]=f->last_hit; p[79]=f->goal;
}

bool sd_receive(sd_peer_t *dest, uint8_t source, const sd_packet_t *packet)
{
    const uint8_t *p = packet->bytes;
    sd_game_t *g = &dest->game;
    bool firewall=p[6]==SD_FIREWALL;
    if (p[0]!='K' || p[1]!='D' || p[2]!=4 || source!=g->state.agent ||
        p[3]>SD_RESULT || p[4]>1 || p[5]>3 || p[6]>=SD_MISSIONS || p[7]>3 ||
        p[8]>3 || p[9]>2 || p[10]>SD_VENTS || p[11]>SD_STRIKES || p[12]>SD_PUSHED ||
        (p[10] && (p[3]<SD_VENT || p[8]!=3)) ||
        ((p[10]==SD_VENTS)!=(p[11]==SD_CLEAR)) || ((p[3]==SD_RESULT)!=(p[11]!=SD_NONE)) ||
        (p[14] && p[3]!=SD_VENT) ||
        p[13]>1 || p[14]>1 || p[15]>4 || (!firewall && p[9]==1 && p[15]>3) ||
        p[64]>(firewall?15:7) || p[65]>(firewall?0:15) || p[66]>1 ||
        p[67]>=FW_CELLS || !fw_safe(p[68]) || p[69]>FW_B || !fw_safe(p[79]) ||
        get16(p+70)>FW_OPEN_MS || (!!p[69]!=!!get16(p+70)) ||
        get16(p+72)>FW_COOL_MS || get16(p+74)>FW_COOL_MS || p[78]>SD_HIT_LASER ||
        (p[69] && (!firewall || p[3]!=SD_PLAY || p[9]!=2 || p[12]==SD_SOLVED)) ||
        (p[67]==FW_A_CELL && p[69]!=FW_A) || (p[67]==FW_B_CELL && p[69]!=FW_B) ||
        get32(p+16)<=dest->revision || get32(p+20)<g->state.round) return false;
    const uint32_t seed = get32(p+24);
    sd_puzzle_t puzzle = !dest->revision || seed != g->state.seed ? sd_deal(seed) : g->state.puzzle;
    dest->revision = get32(p+16);
    g->state = (sd_state_t){
        .phase=p[3],.agent=p[4],.ready=p[5],.mission=p[6],.strikes=p[7],.solved=p[8],
        .focus=p[9],.vents=p[10],.result=p[11],.note=p[12],.docked=p[13],.can_snap=p[14],
        .fw={.pos=p[67],.safe=p[68],.gate=p[69],.left_ms=get16(p+70),
             .cool_ms={get16(p+72),get16(p+74)},.epoch=get16(p+76),.last_hit=p[78],.goal=p[79]},
        .cut={p[64],p[65]},.retry_dock=p[66],.last_wire=p[15],.puzzle=puzzle,.round=get32(p+20),.seed=seed,.remaining=get32(p+28),.elapsed=get32(p+32),
        .split={get32(p+36),get32(p+40)},.apart_ms=get32(p+44),.note_ms=get32(p+48)};
    g->seen[0]=get32(p+52);
    g->seen[1]=get32(p+56);
    g->last_session=get32(p+60);
    return true;
}

sd_pose_t sd_observe(const snap_link_t links[2], bool online)
{
    const snap_link_t *a = links, *b = links+1;
    bool paired = a->partner_id == b->self_id && b->partner_id == a->self_id;
    bool confirmed = paired && a->docked && b->docked && a->docked_session == b->docked_session &&
        a->local_edge == b->peer_edge && a->peer_edge == b->local_edge && a->rotation == b->rotation;
    return (sd_pose_t){.online=online && paired, .confirmed=confirmed, .session=a->docked_session,
        .edge={a->local_edge,b->local_edge}, .rotation=a->rotation,
        .apart=paired && !a->docked && !b->docked && !a->detected_edges && !b->detected_edges};
}
