// SPDX-License-Identifier: Apache-2.0
#include "sd_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"progress failed at %d: %s\n",__LINE__,#x); exit(1); } } while(0)
enum { A,B,C };
static sd_radio_t radio[3];
static snap_link_t link[3];
static uint32_t now=50000,seq[3];
static unsigned partner=B,frames,dropped;
static uint8_t old_b[SD_PROGRESS_BYTES];
static sd_profile_t *profile(unsigned i) { return &radio[i].progress.book.profile; }

static void dock(uint32_t session)
{
    snap_link_on_attached(&link[A],link[partner].self_id,session,SNAP_EDGE_RIGHT,SNAP_EDGE_LEFT,0,now);
    snap_link_on_attached(&link[partner],link[A].self_id,session,SNAP_EDGE_LEFT,SNAP_EDGE_RIGHT,0,now);
    link[A].detected_edges=SNAP_EDGE_MASK_RIGHT;
    link[partner].detected_edges=SNAP_EDGE_MASK_LEFT;
}

static void pull(void)
{
    snap_link_on_detached(&link[A],link[partner].self_id,link[A].docked_session,now);
    snap_link_on_detached(&link[partner],link[A].self_id,link[partner].docked_session,now);
    link[A].detected_edges=link[partner].detected_edges=0;
}

/* Same 10 ms service period as app_link. Both radios decide what to
   transmit before either receives the peer's packet. No propagation delay. */
static void run(unsigned ms,bool lose_reply)
{
    for (unsigned t=0;t<ms;t+=10) {
        uint8_t buf[2][SD_AIR_BYTES];
        size_t len[2];
        now+=10;
        for (unsigned n=0;n<2;++n) {
            unsigned i=n?partner:A;
            sd_radio_step(&radio[i],&link[i],now);
            len[n]=sd_radio_transmit(&radio[i],buf[n],now);
        }
        for (unsigned n=0;n<2;++n) {
            if (!len[n]) continue;
            unsigned i=n?partner:A,j=n?A:partner;
            uint8_t *p=buf[n];
            CHECK(len[n]<=100);
            ++seq[i];
            sd_radio_t *r=&radio[j];
            uint32_t watermark=r->rx_seq,heartbeat=r->last_rx;
            bool progress=p[3]==SD_PROGRESS_TYPE;
            if (progress) {
                ++frames;
                CHECK(len[n]==SD_PROGRESS_BYTES);
                if (i==B) memcpy(old_b,p,sizeof old_b);
                if (lose_reply && !dropped && p[17]) { ++dropped; continue; }
            }
            sd_radio_receive(r,link[i].self_id,radio[i].boot,seq[i],p,len[n],now);
            if (progress) {
                CHECK(!sd_radio_receive(r,link[i].self_id,radio[i].boot,seq[i],p,len[n],now));
                CHECK(r->rx_seq==watermark && r->last_rx==heartbeat);
            }
        }
    }
}

static unsigned converge(unsigned limit,bool loss)
{
    unsigned start=now;
    do {
        run(10,loss);
        if (radio[A].progress.exchange.matched && radio[partner].progress.exchange.matched)
            return now-start;
    } while (now-start<limit);
    CHECK(0);
    return 0;
}

static void check_best(unsigned i,unsigned cs,unsigned bits)
{
    CHECK(profile(i)->time_cs[0]==cs && profile(i)->stars[0]==3);
    CHECK(sd_cleared(profile(i))==bits);
}

static void reject_invalid(void)
{
    sd_radio_t *r=&radio[A];
    uint64_t src=link[B].self_id;
    uint32_t boot=radio[B].boot,valid=r->progress.exchange.rx_seq;
    uint32_t future=valid+1000;
    unsigned corrupt[]={0,2,4,8,12,16,17,SD_PROGRESS_HEADER+4,SD_PROGRESS_BYTES-1};
    CHECK(old_b[3]==SD_PROGRESS_TYPE);
    CHECK(!sd_radio_receive(r,src,boot,valid-1,old_b,sizeof old_b,now));
    CHECK(!sd_radio_receive(r,src,boot+1,future,old_b,sizeof old_b,now));
    CHECK(!sd_radio_receive(r,src,boot,future,old_b,sizeof old_b-1,now));
    for (unsigned i=0;i<sizeof corrupt/sizeof corrupt[0];i++) {
        old_b[corrupt[i]]^=0x40;
        CHECK(!sd_radio_receive(r,src,boot,future,old_b,sizeof old_b,now));
        old_b[corrupt[i]]^=0x40;
    }
    CHECK(r->progress.exchange.rx_seq==valid && !r->progress.dirty);
    CHECK(sd_radio_receive(r,src,boot,++seq[B],old_b,sizeof old_b,now));
    CHECK(!r->progress.dirty);
}

static void unconfirmed(void)
{
    sd_progress_t p={0};
    sd_state_t s={.round=7,.phase=SD_LOBBY,.docked=true};
    uint8_t buf[SD_PROGRESS_BYTES];
    sd_progress_observe(&p,&s,link,A,false,22,33);
    CHECK(!sd_progress_send(&p,buf,now));
    link[B].calibration=SNAP_CAL_FAILED;
    sd_progress_observe(&p,&s,link,A,true,22,33);
    CHECK(!sd_progress_send(&p,buf,now));
    link[B].calibration=SNAP_CAL_READY;
    link[B].docked=false;
    sd_progress_observe(&p,&s,link,A,true,22,33);
    CHECK(!sd_progress_send(&p,buf,now));
    link[B].docked=true;
    sd_progress_observe(&p,&s,link,A,true,22,33);
    CHECK(sd_progress_send(&p,buf,now));
    CHECK(!sd_progress_send(&p,buf,now+39));
    CHECK(sd_progress_send(&p,buf,now+40));
    CHECK(sd_progress_send(&p,buf,now+80));
    CHECK(!sd_progress_send(&p,buf,now+120));
    CHECK(sd_progress_send(&p,buf,now+280));
}

static void results(void)
{
    /* Exercise the result boundary independently of an earlier lobby merge. */
    sd_state_t s={.round=8,.phase=SD_RESULT,.result=SD_CLEAR,.docked=true,
                  .elapsed=30000,.remaining=90000,.strikes=1};
    sd_progress_t x={0},y={0};
    y.book.profile.time_cs[0]=2900;
    y.book.profile.stars[0]=1;
    x.book.profile.time_cs[1]=4800;
    x.book.profile.stars[1]=3;
    uint8_t buf[SD_PROGRESS_BYTES];
    sd_progress_observe(&x,&s,link,0,true,22,33);
    sd_progress_observe(&y,&s,link,1,true,33,22);
    CHECK(x.dirty && y.dirty && sd_score(&x.book,&s).new_time);
    x.dirty=y.dirty=false;
    CHECK(sd_progress_send(&y,buf,now)==sizeof buf);
    CHECK(sd_progress_receive(&x,link[B].self_id,33,1,buf,sizeof buf));
    CHECK(x.dirty && !sd_score(&x.book,&s).new_time && x.book.profile.time_cs[0]==2900);
    CHECK(sd_progress_send(&x,buf,now)==sizeof buf);
    CHECK(sd_progress_receive(&y,link[A].self_id,22,1,buf,sizeof buf));
    CHECK(y.dirty && y.book.profile.time_cs[1]==4800 && y.book.profile.stars[0]==2);
    s.phase=SD_PLAY;
    sd_progress_observe(&y,&s,link,1,true,33,22);
    CHECK(!sd_progress_receive(&y,link[A].self_id,22,2,buf,sizeof buf));
    CHECK(!sd_progress_send(&y,buf,now+200));
}

int main(void)
{
    for (unsigned i=0;i<3;i++) {
        snap_link_init(&link[i],i==C?5:11+i); /* A changes radio side when C arrives. */
        link[i].calibration=SNAP_CAL_READY;
        sd_radio_init(&radio[i],301+i,714+i,now);
    }
    *profile(A)=(sd_profile_t){.time_cs={2850,4525},.stars={2,2}};
    *profile(B)=(sd_profile_t){.time_cs={3450,0,0,5700},.stars={3,0,0,3}};
    *profile(C)=(sd_profile_t){.time_cs={2525,0,9000},.stars={1,0,2}};
    run(50,false);
    CHECK(!frames);
    dock(100);
    unsigned clean=converge(100,false);
    CHECK(radio[A].side==0 && radio[A].progress.dirty && radio[B].progress.dirty);
    check_best(A,2850,11);
    check_best(B,2850,11);
    radio[A].progress.dirty=radio[B].progress.dirty=false;
    run(100,false);
    unsigned quiet=frames;
    CHECK(sd_radio_input(&radio[A],radio[A].peer.game.state.round,SD_SWAP,0,now));
    run(500,false);
    CHECK(radio[A].peer.game.state.agent==1 && radio[B].peer.game.state.agent==1);
    CHECK(frames==quiet && !radio[A].progress.dirty && !radio[B].progress.dirty);
    reject_invalid();
    unconfirmed();
    results();
    pull();
    run(800,false);
    CHECK(!radio[A].progress.exchange.session);
    partner=C;
    dock(101);
    unsigned retry=converge(100,true);
    CHECK(dropped==1 && radio[A].side==1);
    CHECK(!sd_radio_receive(&radio[A],link[B].self_id,radio[B].boot,9999,old_b,sizeof old_b,now));
    check_best(A,2525,15);
    check_best(C,2525,15);
    check_best(B,2850,11);
    run(200,false);
    quiet=frames;
    run(1000,false);
    CHECK(frames==quiet);
    printf("progress: clean %u ms, one lost reply %u ms, %u bytes, %u frames\n",
           clean,retry,(unsigned)SD_PROGRESS_BYTES,frames);
    return 0;
}
