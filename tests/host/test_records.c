// SPDX-License-Identifier: Apache-2.0
#include "../../components/app_game/include/records.h"
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(test) do { if(!(test)) { fprintf(stderr,"failed at %d: %s\n",__LINE__,#test); exit(1); } } while(0)

static void grading(void)
{
    sd_state_t s={.phase=SD_RESULT,.result=SD_CLEAR,.mission=SD_TRAINING,.round=1};
    for (unsigned m=0;m<SD_MISSIONS;++m) {
        s.mission=(uint8_t)m;
        s.remaining=sd_limit_ms(&s)*3/10;
        s.strikes=0;
        CHECK(sd_stars(&s)==3);
        s.remaining--;
        CHECK(sd_stars(&s)==2);
        s.remaining++;
        s.strikes=1;
        CHECK(sd_stars(&s)==2);
        s.strikes=2;
        CHECK(sd_stars(&s)==1);
    }
    s.result=SD_TIMEOUT;
    CHECK(!sd_stars(&s));
    s.result=SD_CLEAR;
    s.maze.practice=true;
    CHECK(!sd_stars(&s));
}

static void records(void)
{
    sd_book_t book={0};
    sd_state_t s={.phase=SD_RESULT,.result=SD_CLEAR,.round=1,.elapsed=84239,.remaining=35761};
    CHECK(sd_record(&book,&s));
    sd_score_t v=sd_score(&book,&s);
    CHECK(v.best_cs==8423 && v.best_stars==2 && v.new_time && !v.previous_cs);
    CHECK(!sd_record(&book,&s) && sd_score(&book,&s).new_time);
    s.round++;
    s.elapsed=62111;
    s.remaining=57889;
    CHECK(sd_record(&book,&s));
    v=sd_score(&book,&s);
    CHECK(v.new_time && v.previous_cs-v.best_cs==2212 && v.best_stars==3);
    ++s.round;
    s.elapsed=62110;
    CHECK(!sd_record(&book,&s) && !sd_score(&book,&s).new_time);
    ++s.round;
    s.elapsed=50000;
    s.strikes=1;
    CHECK(sd_record(&book,&s));
    v=sd_score(&book,&s);
    CHECK(v.best_stars==3 && v.best_cs==5000 && sd_stars(&s)==2);
    ++s.round;
    s.elapsed=59000;
    s.result=SD_STRIKES;
    CHECK(!sd_record(&book,&s) && !sd_score(&book,&s).new_time);
    s.mission=SD_RUSH;
    CHECK(!sd_score(&book,&s).best_cs);
    s.result=SD_CLEAR;
    s.elapsed=61000; /* Includes time spent in the emergency discharge buffer. */
    s.remaining=200;
    CHECK(sd_record(&book,&s) && sd_score(&book,&s).best_cs==6100);
    s.mission=SD_FINAL;
    s.maze.practice=true;
    CHECK(!sd_record(&book,&s) && !sd_score(&book,&s).best_cs);
    sd_save_t blob;
    sd_encode(&book.profile,&blob);
    sd_profile_t restored={0};
    CHECK(sd_decode(&restored,&blob) && restored.time_cs[SD_TRAINING]==5000 &&
          restored.stars[SD_TRAINING]==3 && restored.time_cs[SD_RUSH]==6100);
    for(unsigned i=0;i<sizeof blob.bytes;i++) {
        blob.bytes[i]^=1;
        CHECK(!sd_decode(&restored,&blob) && restored.time_cs[SD_TRAINING]==5000);
        blob.bytes[i]^=1;
    }
    sd_profile_t fast={0};
    fast.time_cs[SD_TRAINING]=4750;
    fast.stars[SD_TRAINING]=1;
    CHECK(sd_merge(&restored,&fast) && !sd_merge(&restored,&fast));
    CHECK(restored.time_cs[SD_TRAINING]==4750 && restored.stars[SD_TRAINING]==3);
    CHECK(sd_merge(&fast,&book.profile) && fast.time_cs[SD_RUSH]==6100);
    CHECK(!sd_merge(&fast,&restored) && !sd_merge(&restored,&fast));
}

static void advance(void)
{
    static const uint8_t campaign[]={SD_TRAINING,SD_RUNES,SD_TACTILE,SD_FIREWALL,SD_TANDEM,
        SD_HYBRID,SD_RELAY,SD_CRISIS,SD_CRITICAL,SD_FINAL};
    sd_peer_t host={0},other={0};
    sd_state_t *s=&host.game.state;
    sd_init_seeded(&host.game,40);
    sd_init_seeded(&other.game,40);
    host.game.maze_enabled=other.game.maze_enabled=true;
    host.game.tactile_enabled=other.game.tactile_enabled=true;
    other.game.state.agent=1;
    for(unsigned i=0;i<sizeof campaign-1;i++) {
        s->phase=SD_RESULT; s->result=SD_CLEAR; s->agent=1; s->docked=true; s->note_ms=0;
        CHECK(s->mission==campaign[i] && sd_next_mission(s)==campaign[i+1]);
        uint32_t round=s->round,seed=s->seed;
        sd_command_t cmd;
        sd_pack_command((sd_input_t){round,1,0,SD_NEXT,0},0,&cmd);
        CHECK(sd_handle_command(&host,0,&cmd) && !sd_handle_command(&host,0,&cmd));
        CHECK(s->round==round+1 && s->mission==campaign[i+1] && s->agent==1 && s->seed!=seed);
        CHECK(s->phase==SD_ARMED && s->ready==3 && !s->elapsed && !s->strikes);
        sd_packet_t state;
        sd_publish(&host,&state);
        CHECK(sd_receive(&other,1,&state) && other.game.state.mission==s->mission);
        sd_pose_t apart={.online=true,.apart=true};
        sd_step(&host.game,apart,SD_SEPARATE_MS-1);
        CHECK(s->phase==SD_ARMED);
        sd_step(&host.game,apart,1);
        CHECK(s->phase==SD_PLAY && s->remaining==sd_limit_ms(s));
    }
    s->phase=SD_RESULT; s->result=SD_CLEAR; s->docked=true;
    CHECK(sd_next_mission(s)==SD_MISSIONS);
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,1,0,SD_NEXT,0}));
    s->mission=SD_RUSH;
    CHECK(sd_next_mission(s)==SD_MISSIONS);
    s->mission=SD_CRITICAL;
    host.game.maze_enabled=false;
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,2,0,SD_NEXT,0}));
    s->mission=SD_RUNES;
    host.game.tactile_enabled=false;
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,3,0,SD_NEXT,0}));
    s->mission=SD_TRAINING;
    s->docked=false;
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,4,0,SD_NEXT,0}));
    s->docked=true; s->result=SD_TIMEOUT;
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,5,0,SD_NEXT,0}));
    CHECK(sd_apply(&host.game,(sd_input_t){s->round,6,0,SD_RETRY,0}) && s->phase==SD_ARMED);
}

int main(void)
{
    grading();
    records();
    advance();
    puts("records, grading, persisted scores, campaign advance passed");
    return 0;
}
