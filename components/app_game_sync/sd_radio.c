// SPDX-License-Identifier: Apache-2.0
#include "include/sd_radio.h"
#include <string.h>

enum { POSE=0, STATE, INPUT };
_Static_assert(SD_PROGRESS_BYTES<=sizeof(uint8_t[SD_AIR_BYTES]),"progress exceeds KG buffer");

static void progress_step(sd_radio_t *r,uint32_t now)
{
    sd_progress_observe(&r->progress,&r->peer.game.state,r->links,r->side,
                        r->online && now-r->last_rx<SD_STALE_MS,r->boot,r->partner_boot);
}

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static void write32(uint8_t *p, uint32_t n)
{
    for (unsigned i=0; i<4; ++i) p[i]=(uint8_t)(n>>(8*i));
}

void sd_radio_init(sd_radio_t *r, uint32_t boot, uint32_t seed, uint32_t now)
{
    memset(r,0,sizeof *r);
    sd_init_seeded(&r->peer.game,seed);
    r->peer.game.tactile_enabled=true;
    r->peer.game.maze_enabled=true;
    r->last_step=now;
    r->boot=boot;
    r->urgent=true;
}

static void bind_peer(sd_radio_t *r, const snap_link_t *local, uint32_t now)
{
    uint32_t seed=r->peer.game.state.seed;
    if (r->partner_boot) seed=sd_next_seed(seed);
    /* Rebind only the game session. A new partner must never erase our book. */
    sd_profile_t local_scores=r->progress.book.profile;
    bool dirty=r->progress.dirty;
    uint8_t options=r->peer.game.state.options;
    sd_radio_init(r,r->boot,seed,now);
    r->progress.book.profile=local_scores;
    r->progress.dirty=dirty;
    r->peer.game.state.options=options;
    r->side=local->partner_id && local->self_id>local->partner_id;
    snap_link_init(&r->links[1-r->side],local->partner_id);
    r->links[1-r->side].partner_id=local->self_id;
    r->links[r->side]=*local;
}

/* The previous owner repeats ONE frozen revision until it receives a later
   snapshot from the new owner. Revisions cannot race ahead of that reply. */
static void after_mutation(sd_radio_t *r)
{
    r->urgent=true;
    if (r->peer.game.state.agent!=r->side) {
        r->handing=true;
        sd_publish(&r->peer,&r->handoff);
    }
}

static bool holding(const sd_radio_t *r)
{
    return r->pending && r->command.bytes[4]==SD_GATE && r->command.bytes[5]!=FW_SHUT;
}

void sd_radio_step(sd_radio_t *r, const snap_link_t *local, uint32_t now)
{
    const snap_link_t *prev=&r->links[r->side];
    if (prev->self_id!=local->self_id || prev->partner_id!=local->partner_id || prev->manual_session!=local->manual_session)
        bind_peer(r,local,now);
    if (prev->docked!=local->docked || prev->detected_edges!=local->detected_edges ||
        prev->docked_session!=local->docked_session) r->urgent=true;
    r->links[r->side]=*local;
    uint32_t dt=now-r->last_step;
    r->last_step=now;
    sd_state_t *s=&r->peer.game.state;
    r->online=r->mutual && now-r->last_rx<SD_STALE_MS &&
        (s->agent==r->side || now-r->last_state<SD_STALE_MS || r->handing);
    if (r->pending && (!r->online || (!holding(r) && now-r->pending_since>=SD_STALE_MS)))
        r->pending=r->trigger_after_axis=false;
    if (s->agent!=r->side) return;
    if (r->progress.book.profile.stars[SD_TANDEM] && !s->unlocked) {
        s->unlocked=true;
        r->urgent=true;
    }
    bool active=r->online && (local->manual_session ||
        (local->calibration==SNAP_CAL_READY && r->links[1-r->side].calibration==SNAP_CAL_READY));
    sd_pose_t pose=sd_observe(r->links,active);
    /* A single "apart" beacon cannot start a round after a radio outage.
       Require fresh evidence throughout the 600 ms release window. */
    if (now-r->last_rx>=3*SD_BEACON_MS) {
        pose.apart=false;
        if (pose.manual && s->phase==SD_ARMED) pose.online=false;
    }
    uint8_t phase=s->phase, note=s->note, gate=s->fw.gate, vents=s->vents;
    bool cool_a=s->fw.cool_ms[0]!=0, cool_b=s->fw.cool_ms[1]!=0;
    bool docked=s->docked, can_snap=s->can_snap;
    uint8_t maze=s->maze.phase;
    bool relay=s->maze.relay;
    sd_step(&r->peer.game,pose,dt);
    if (phase!=s->phase || note!=s->note || docked!=s->docked || can_snap!=s->can_snap || vents!=s->vents ||
        maze!=s->maze.phase || relay!=s->maze.relay || gate!=s->fw.gate || (cool_a && !s->fw.cool_ms[0]) || (cool_b && !s->fw.cool_ms[1]))
        after_mutation(r);
}

bool sd_radio_input(sd_radio_t *r, uint32_t round, uint8_t op, uint8_t value, uint32_t now)
{
    const sd_state_t *s=&r->peer.game.state;
    if (round!=s->round || !r->online || r->handing || op>=SD_OP_END) return false;
    if (op>=SD_BUTTON && op<=SD_LOCK && ((!sd_slot(sd_deck(s),MOD_GRAVITY) && !sd_slot(sd_deck(s),MOD_PULSE)) || s->agent!=r->side)) return false;
    bool sync=op==SD_AXIS || op==SD_TRIGGER;
    bool maze=sd_in_maze(s);
    if (sync && maze) {
        if (op==SD_AXIS && (s->maze.phase>=MZ_DOCKED || value>2*MZ_LIMIT)) return false;
        if (op==SD_TRIGGER && (s->maze.phase!=MZ_DOCKED || value)) return false;
    } else if (sync && (!sd_in_sync(s) || s->note==SD_OVERLOAD || value>(op==SD_AXIS?SL_MAX:0))) return false;
    /* A fast expert may tap before the last slider ACK. Sending the tap
       instead of X could judge the old position after a dropped packet. */
    if (r->pending && r->command.bytes[4]==SD_AXIS && op==SD_TRIGGER) {
        r->trigger_after_axis=true;
        return true;
    }
    /* A release supersedes a press even if its acknowledgement got lost. */
    if (r->pending && !(op==r->command.bytes[4] && (op==SD_GATE || op==SD_AXIS))) return false;
    if (op==SD_GATE && (!sd_in_map(s) || r->side==s->agent || !fw_matched(&s->fw) || value>FW_B)) return false;
    if (op==SD_CHART && (!sd_in_map(s) || r->side==s->agent || fw_matched(&s->fw) ||
        s->note==SD_BAD_MAP || !value || value>FW_MAPS)) return false;
    sd_input_t input={round,++r->input_seq,r->side,op,value};
    if (r->side==s->agent) {
        if (!sd_apply(&r->peer.game,input)) return false;
        if (!maze || op!=SD_AXIS) after_mutation(r);
    } else {
        sd_pack_command(input,sync?s->sl.epoch:s->fw.epoch,&r->command);
        r->trigger_after_axis=false;
        r->pending_since=now;
        r->pending=true;
        r->urgent=true;
    }
    return true;
}

bool sd_radio_receive(sd_radio_t *r, uint64_t src, uint32_t boot, uint32_t sequence,
                      const uint8_t *p, size_t len, uint32_t now)
{
    unsigned other=1-r->side;
    snap_link_t *remote=&r->links[other];
    const snap_link_t *local=&r->links[r->side];
    if (p && len>=4 && p[3]==SD_PROGRESS_TYPE) {
        progress_step(r,now);
        return sd_progress_receive(&r->progress,src,boot,sequence,p,len);
    }
    if (!p || !src || src!=local->partner_id || !boot || len<SD_AIR_HEADER ||
        p[0]!='K' || p[1]!='G' || p[2]!=1 || p[3]>INPUT ||
        len!=SD_AIR_HEADER+(p[3]==STATE?sizeof(sd_packet_t):p[3]==INPUT?sizeof(sd_command_t):0) ||
        p[12]>SNAP_EDGE_LEFT || p[13]>SNAP_EDGE_LEFT || p[14]>1 || p[15]>2 ||
        p[16]>15 || p[17]>SNAP_CAL_UNAVAILABLE) return false;
    uint32_t session=read32(p+8);
    if ((p[15]==2)!=(local->manual_session!=0) ||
        (p[15]==2 && session!=local->manual_session)) return false;
    if (r->partner_boot && r->partner_boot!=boot) {
        /* Partner reboot: only rebind on a reciprocal physical contact. */
        if (boot==r->prior_boot || !local->docked || !p[15] ||
            !session || session!=local->docked_session ||
            local->local_edge!=p[13] || local->peer_edge!=p[12]) return false;
        uint32_t prior=r->partner_boot;
        snap_link_t copy=*local;
        bind_peer(r,&copy,now);
        r->prior_boot=prior;
    }
    if (r->partner_boot && (int32_t)(sequence-r->rx_seq)<=0) return false;
    if (!r->partner_boot) r->urgent=true;
    r->partner_boot=boot;
    r->rx_seq=sequence;
    if (read32(p+4)!=r->boot) return false;
    if (!r->mutual) r->urgent=true;
    r->mutual=true;
    r->last_rx=now;
    ++r->received;
    remote->docked_session=p[15]==2?0:session;
    remote->manual_session=p[15]==2?session:0;
    remote->local_edge=(snap_edge_t)p[12];
    remote->peer_edge=(snap_edge_t)p[13];
    remote->rotation=p[14]?180:0;
    remote->docked=p[15]==1;
    remote->detected_edges=p[16];
    remote->calibration=(snap_cal_t)p[17];
    const uint8_t *body=p+SD_AIR_HEADER;
    sd_state_t *s=&r->peer.game.state;
    if (p[3]==STATE && s->agent==other) {
        sd_packet_t packet;
        memcpy(packet.bytes,body,sizeof packet.bytes);
        if (!sd_receive(&r->peer,(uint8_t)other,&packet)) return false;
        r->handing=false;
        r->last_state=now;
        if (s->agent==r->side) r->urgent=true;
        if (r->pending) {
            const uint8_t *cmd=r->command.bytes;
            bool ack=r->peer.game.seen[r->side]>=r->input_seq;
            bool stale=(cmd[4]==SD_GATE || cmd[4]==SD_CHART) && (!sd_in_map(s) || s->fw.epoch!=(cmd[14] | cmd[15]<<8));
            if (cmd[4]==SD_AXIS || cmd[4]==SD_TRIGGER)
                stale=(!sd_in_sync(s) && !sd_in_maze(s)) || s->sl.epoch!=(cmd[14] | cmd[15]<<8) ||
                      (sd_in_maze(s) && cmd[4]==SD_AXIS && s->maze.phase>=MZ_DOCKED);
            if (s->agent==r->side || stale || s->round!=read32(cmd+6)) {
                r->pending=r->trigger_after_axis=false;
            } else if (ack && (!holding(r) || s->fw.gate!=cmd[5])) {
                bool trigger=r->trigger_after_axis && cmd[4]==SD_AXIS && s->sl.x==cmd[5];
                r->pending=r->trigger_after_axis=false;
                if (trigger) sd_radio_input(r,s->round,SD_TRIGGER,0,now);
            }
        }
    } else if (p[3]==INPUT && s->agent==r->side) {
        sd_command_t command;
        memcpy(command.bytes,body,sizeof command.bytes);
        bool stream=sd_in_maze(s) && command.bytes[4]==SD_AXIS;
        if (sd_handle_command(&r->peer,(uint8_t)other,&command)) {
            if (!stream) after_mutation(r);
        } else if (!stream) r->urgent=true; /* Lost ACK: return the current watermark. */
    }
    return true;
}

size_t sd_radio_transmit(sd_radio_t *r, uint8_t p[SD_AIR_BYTES], uint32_t now)
{
    const snap_link_t *local=&r->links[r->side];
    const sd_state_t *s=&r->peer.game.state;
    unsigned publish_ms=sd_in_maze(s)?SD_MAZE_FRAME_MS:sd_in_sync(s)?SL_REFRESH_MS:s->fw.gate?FW_REFRESH_MS:SD_STATE_MS;
    unsigned beacon_ms=sd_in_maze(s)?SD_MAZE_FRAME_MS:sd_in_sync(s)?SL_REFRESH_MS:holding(r)?FW_REFRESH_MS:SD_BEACON_MS;
    bool due=s->agent==r->side && now-r->last_publish>=publish_ms;
    progress_step(r,now);
    if (!local->partner_id) return 0;
    /* Commands, handoffs, snapshots and pose beacons always go first. */
    if (!r->urgent && !due && now-r->last_tx<beacon_ms)
        return sd_progress_send(&r->progress,p,now);
    p[0]='K'; p[1]='G'; p[2]=1; p[3]=POSE;
    write32(p+4,r->partner_boot);
    write32(p+8,local->manual_session?local->manual_session:local->docked_session);
    p[12]=(uint8_t)local->local_edge;
    p[13]=(uint8_t)local->peer_edge;
    p[14]=local->rotation==180;
    p[15]=local->manual_session?2:local->docked;
    p[16]=local->detected_edges;
    p[17]=(uint8_t)local->calibration;
    uint8_t *body=p+SD_AIR_HEADER;
    size_t n=SD_AIR_HEADER;
    if (r->handing || (s->agent==r->side && (r->urgent || due))) {
        if (!r->handing) sd_publish(&r->peer,&r->handoff);
        p[3]=STATE;
        memcpy(body,r->handoff.bytes,sizeof r->handoff.bytes);
        n+=sizeof r->handoff.bytes;
        r->last_publish=now;
    } else if (r->pending) {
        p[3]=INPUT;
        memcpy(body,r->command.bytes,sizeof r->command.bytes);
        n+=sizeof r->command.bytes;
        /* Tilt is a live sample, not a latched button. Never renew a lease
           from a retransmission, or block the final tap behind an old tilt. */
        if (sd_in_maze(s) && r->command.bytes[4]==SD_AXIS) r->pending=false;
    }
    r->urgent=false;
    r->last_tx=now;
    ++r->sent;
    return n;
}
