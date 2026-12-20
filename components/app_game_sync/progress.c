// SPDX-License-Identifier: Apache-2.0
#include "include/progress.h"
#include <string.h>

static uint32_t get32(const uint8_t *p)
{
    return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}

static void put32(uint8_t *p,uint32_t n)
{
    for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(n>>(8*i));
}

void sd_progress_observe(sd_progress_t *p,const sd_state_t *s,const snap_link_t links[2],
                         unsigned side,bool online,uint32_t boot,uint32_t peer_boot)
{
    /* Freeze the local pre-round time before a result packet can arrive. */
    if (sd_record(&p->book,s)) p->dirty=true;
    sd_exchange_t *x=&p->exchange;
    unsigned stage=s->phase==SD_ARMED?SD_LOBBY:s->phase;
    const snap_link_t *l=&links[side];
    uint32_t session=s->manual?l->manual_session:l->docked_session;
    sd_pose_t pose=sd_observe(links,true);
    bool verified=s->manual?pose.manual:
        pose.confirmed && links[0].calibration==SNAP_CAL_READY && links[1].calibration==SNAP_CAL_READY;
    if ((stage!=SD_LOBBY && stage!=SD_RESULT) || !online || !s->docked ||
        !boot || !peer_boot || !l->partner_id || !session || !verified) {
        if (x->session) *x=(sd_exchange_t){0};
        return;
    }
    if (l->partner_id!=x->partner || x->session!=session ||
        x->local_boot!=boot || x->peer_boot!=peer_boot || x->round!=s->round || x->stage!=stage)
        *x=(sd_exchange_t){.partner=l->partner_id,.session=session,
            .local_boot=boot,.peer_boot=peer_boot,.round=s->round,.stage=(uint8_t)stage};
}

size_t sd_progress_send(sd_progress_t *p,uint8_t out[SD_PROGRESS_BYTES],uint32_t now)
{
    sd_exchange_t *x=&p->exchange;
    /* Keep initial recovery fast. A silent or older partner must not
       cause a sustained burst of profile requests while in the lobby. */
    unsigned delay=x->unanswered<3?SD_PROGRESS_RETRY_MS:SD_STATE_MS;
    if (!x->session || (!x->reply && (x->matched ||
        (x->sent && now-x->last_tx<delay)))) return 0;
    out[0]='K'; out[1]='G'; out[2]=1; out[3]=SD_PROGRESS_TYPE;
    put32(out+4,x->peer_boot);
    put32(out+8,x->session);
    put32(out+12,x->round);
    out[16]=x->stage;
    out[17]=(uint8_t)x->reply;
    sd_save_t blob;
    sd_encode(&p->book.profile,&blob);
    memcpy(out+SD_PROGRESS_HEADER,&blob,sizeof blob);
    if (!x->reply && x->unanswered<3) ++x->unanswered;
    x->reply=false;
    x->sent=true;
    x->last_tx=now;
    return SD_PROGRESS_BYTES;
}

bool sd_progress_receive(sd_progress_t *p,uint64_t src,uint32_t boot,uint32_t sequence,
                         const uint8_t *data,size_t length)
{
    sd_exchange_t *x=&p->exchange;
    if (!x->session || x->partner!=src || x->peer_boot!=boot ||
        (x->received && (int32_t)(sequence-x->rx_seq)<=0) ||
        !data || length!=SD_PROGRESS_BYTES || data[0]!='K' || data[1]!='G' ||
        data[2]!=1 || data[3]!=SD_PROGRESS_TYPE || get32(data+4)!=x->local_boot ||
        get32(data+8)!=x->session || get32(data+12)!=x->round ||
        data[16]!=x->stage || data[17]>1) return false;
    sd_save_t blob;
    sd_profile_t remote;
    memcpy(&blob,data+SD_PROGRESS_HEADER,sizeof blob);
    if (!sd_decode(&remote,&blob)) return false;
    x->received=true;
    x->unanswered=0;
    x->rx_seq=sequence;
    bool changed=sd_merge(&p->book.profile,&remote);
    if (changed) p->dirty=true;
    /* Equality after the join proves that the sender already has our bests.
       Reply to every request, even after convergence, to recover a lost reply.
       If a reply improved our book, immediately echo the union so the
       sender can finish even when its first reply was lost. */
    x->matched=!sd_merge(&remote,&p->book.profile);
    if (!data[17] || !x->matched || changed) x->reply=true;
    return true;
}
