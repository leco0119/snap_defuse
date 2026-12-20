// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)

static void check_deals(void)
{
    unsigned coverage=0, legal=0;
    uint32_t columns[RUNE_COLS]={0};
    for (unsigned c=0;c<RUNE_COLS;c++) {
        for (unsigned r=0;r<RUNE_ROWS;r++) {
            CHECK(rune_at(c,r)<RUNE_COUNT);
            columns[c]|=1u<<rune_at(c,r);
        }
        CHECK(rune_count(columns[c])==RUNE_ROWS);
        for (unsigned i=0;i<c;i++) CHECK(rune_count(columns[c]&columns[i])<=2);
        coverage|=columns[c];
    }
    CHECK(coverage==(1u<<RUNE_COUNT)-1);
    CHECK(rune_at(5,0)==RUNE_COUNT && rune_at(0,6)==RUNE_COUNT);
    /* All 3,060 sets of four, including physically impossible descriptions. */
    for (uint32_t m=0;m<=coverage;m++) {
        unsigned match=rune_match(m);
        if (rune_count(m)!=RUNE_KEYS) { CHECK(match==RUNE_COLS); continue; }
        unsigned found=RUNE_COLS;
        for (unsigned c=0;c<RUNE_COLS;c++) if ((m&columns[c])==m) {
            CHECK(found==RUNE_COLS);
            found=c;
        }
        CHECK(match==found);
        if (found!=RUNE_COLS) legal++;
    }
    CHECK(legal==75);
    static bool seen[RUNE_COLS][1u<<RUNE_ROWS][256];
    unsigned distinct=0;
    for (uint32_t seed=0;seed<100000;seed++) {
        rune_deal_t q=rune_deal(seed), replay=rune_deal(seed);
        CHECK(!memcmp(&q,&replay,sizeof q) && q.column<RUNE_COLS);
        unsigned row=0,rows=0,keys=0,order=0;
        uint32_t marks=0;
        for (unsigned i=0;i<RUNE_KEYS;i++) {
            unsigned k=q.order[i];
            CHECK(k<RUNE_KEYS);
            keys|=1u<<k;
            order=4*order+k;
            while (row<RUNE_ROWS && rune_at(q.column,row)!=q.key[k]) row++;
            CHECK(row<RUNE_ROWS);
            rows|=1u<<row;
            row++;
            marks=rune_toggle(marks,q.key[k]);
            CHECK(rune_count(marks)==i+1);
        }
        CHECK(keys==15 && rune_match(marks)==q.column);
        for (unsigned i=0;i<RUNE_COUNT;i++) {
            uint32_t next=rune_toggle(marks,i);
            if (marks&(1u<<i)) CHECK(rune_count(next)==3 && rune_toggle(next,i)==marks);
            else CHECK(next==marks);
        }
        if (!seen[q.column][rows][order]) { seen[q.column][rows][order]=true; distinct++; }
    }
    CHECK(distinct==75*24);
    printf("%u sets, %u distinct keypads in 100000 seeds\n",legal,distinct);
}

static void check_round(void)
{
    sd_peer_t host={0},peer={0};
    sd_game_t *g=&host.game;
    sd_init_seeded(g,40);
    sd_state_t *s=&g->state;
    sd_pose_t apart={.online=true,.apart=true};
    s->mission=SD_RUNES;
    s->phase=SD_ARMED;
    sd_step(g,apart,SD_SEPARATE_MS);
    CHECK(s->remaining==120000 && sd_max_strikes(s)==3);
    CHECK(sd_wire_panel(s,0)==0 && sd_wire_panel(s,1)==2 && sd_wire_panel(s,2)==0);
    rune_deal_t q=rune_deal(s->seed);
    CHECK(!sd_apply(g,(sd_input_t){1,1,0,SD_RUNE,q.order[0]}));
    CHECK(sd_apply(g,(sd_input_t){1,2,0,SD_OPEN,2}));
    CHECK(!sd_apply(g,(sd_input_t){1,1,1,SD_RUNE,q.order[0]}));
    CHECK(!sd_apply(g,(sd_input_t){1,3,0,SD_SWIPE,1}));
    CHECK(!sd_apply(g,(sd_input_t){1,4,0,SD_RUNE,4}));
    sd_command_t cmd;
    sd_pack_command((sd_input_t){1,5,0,SD_RUNE,q.order[0]},0,&cmd);
    CHECK(sd_handle_command(&host,0,&cmd) && !sd_handle_command(&host,0,&cmd));
    CHECK(!sd_apply(g,(sd_input_t){1,6,0,SD_RUNE,q.order[0]}));
    CHECK(sd_apply(g,(sd_input_t){1,7,0,SD_RUNE,q.order[3]}));
    CHECK(s->rune_step==1 && s->strikes==1 && s->note==SD_WRONG_RUNE);
    CHECK(!sd_apply(g,(sd_input_t){1,8,0,SD_RUNE,q.order[3]}));
    sd_packet_t packet;
    sd_publish(&host,&packet);
    CHECK(sizeof packet==80 && sd_receive(&peer,0,&packet));
    CHECK(peer.game.state.rune_step==1 && peer.game.state.rune_wrong==q.order[3]+1);
    CHECK(!peer.game.state.cut[1] && !sd_receive(&peer,0,&packet));
    sd_publish(&host,&packet);
    packet.bytes[65]=0x15;
    CHECK(!sd_receive(&peer,0,&packet));
    packet.bytes[65]=0x51;
    CHECK(!sd_receive(&peer,0,&packet));
    packet.bytes[65]=4;
    CHECK(!sd_receive(&peer,0,&packet));
    sd_step(g,apart,SD_MISTAKE_MS);
    CHECK(!s->rune_wrong && s->note==SD_IDLE);
    CHECK(sd_apply(g,(sd_input_t){1,9,0,SD_BACK,0}));
    CHECK(sd_apply(g,(sd_input_t){1,10,0,SD_OPEN,2}));
    sd_step(g,(sd_pose_t){0},50);
    CHECK(!sd_apply(g,(sd_input_t){1,11,0,SD_RUNE,q.order[1]}));
    sd_step(g,apart,100);
    CHECK(s->rune_step==1);
    for (unsigned i=1;i<RUNE_KEYS;i++)
        CHECK(sd_apply(g,(sd_input_t){1,11+i,0,SD_RUNE,q.order[i]}));
    CHECK(s->solved==2 && s->rune_step==4 && s->strikes==1);
    sd_publish(&host,&packet);
    CHECK(sd_receive(&peer,0,&packet) && peer.game.state.rune_step==4);
    sd_step(g,apart,SD_FLASH_MS);
    CHECK(!sd_apply(g,(sd_input_t){1,15,0,SD_OPEN,2}));
    CHECK(sd_apply(g,(sd_input_t){1,16,0,SD_OPEN,1}));
    CHECK(sd_apply(g,(sd_input_t){1,17,0,SD_SWIPE,sd_choice(&s->puzzle,2).number}));
    CHECK(s->phase==SD_VENT && s->solved==3 && s->split[0]+s->split[1]==s->elapsed);
    sd_step(g,apart,120000);
    CHECK(s->result==SD_TIMEOUT && sd_apply(g,(sd_input_t){1,18,0,SD_RETRY,0}));
    CHECK(s->round==2 && !s->rune_step && !s->rune_wrong && !s->strikes && s->seed!=40);
}

int main(void)
{
    check_deals();
    check_round();
    return 0;
}
