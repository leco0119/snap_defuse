// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include "../../components/app_play/motion.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) {fprintf(stderr,"failure at %d: %s\n",__LINE__,#c);exit(1);} } while (0)

static void rules(void)
{
    const unsigned digit[]={4,5,2,1};
    const int rolls[]={-28,28,0,15}, pitches[]={0,0,40,-15};
    CHECK(!tp_locked(TP_BLUE,-27,0) && !tp_locked(TP_YELLOW,27,0));
    CHECK(!tp_locked(TP_GREEN,0,39) && !tp_locked(TP_WHITE,16,0) && !tp_locked(TP_WHITE,0,-16));
    CHECK(tp_digit_visible(13901,4) && !tp_digit_visible(13900,4));
    CHECK(!tp_digit_visible(33400,4) && tp_digit_visible(100000,1) && tp_digit_visible(42100,4));
    for (unsigned strip=0;strip<4;strip++) {
        CHECK(tp_digit(strip)==digit[strip]);
        CHECK(tp_locked(strip,rolls[strip],pitches[strip]));
        for (unsigned color=0;color<4;color++) for (unsigned label=0;label<4;label++) {
            for (unsigned bat=1;bat<=4;bat++) {
                tp_deal_t q={(uint8_t)color,(uint8_t)label,(uint8_t)strip,0,'A'};
                bool tap=(bat>1 && label==0) || (color==0 && label==1);
                tp_state_t t={.pressed=true,.roll=(int8_t)rolls[strip],.pitch=(int8_t)pitches[strip]};
                tp_tick(&t,TP_HOLD_MS-1);
                CHECK(tp_release(q,&t,bat,33000)==(tap?TP_OK:TP_WANT_HOLD));
                tp_tick(&t,1);
                CHECK(tp_release(q,&t,bat,33000)==(tap?TP_WANT_TAP:TP_CLOCK));
                CHECK(tp_release(q,&t,bat,30000+digit[strip]*1000)==(tap?TP_WANT_TAP:TP_OK));
            }
        }
    }
    static const char *const codes[]={"...","..-",".-.",".--","-..","-.-","--.","---"};
    for (unsigned pat=0;pat<8;pat++) {
        for (unsigned i=0;i<3;i++)
            CHECK(tp_beat_ms(pat,i)==(codes[pat][i]=='-'?420u:140u));
        CHECK(tp_beat_ms(pat,3)==0);
        for (unsigned mods=0;mods<4;mods++) {
            sd_puzzle_t p={.serial="S23-6V4",.frk=(mods&1)!=0};
            if (mods&2) p.serial[5]='U';
            unsigned raw=1+pat+(mods&1)+(mods>>1);
            CHECK(tp_band(pat,&p)==(raw>8?raw-8:raw));
        }
    }
}

static void release_margin(void)
{
    /* Test both signs on both axes for the flat pose. The same reading
       must be rejected on entry, accepted on exit and rejected after loss. */
    static const int8_t traces[][7]={
        /* strip, enter x/y, keep x/y, lose x/y */
        {TP_BLUE,  -28,  0, -25,  0, -24,  0},
        {TP_YELLOW, 28,  0,  25,  0,  24,  0},
        {TP_GREEN,   0, 40,   0, 37,   0, 36},
        {TP_WHITE, -15, 15, -18, 18, -19, 18},
        {TP_WHITE,  15,-15,  18,-18,  18,-19},
    };
    for (unsigned i=0;i<sizeof traces/sizeof traces[0];i++) {
        const int8_t *v=traces[i];
        tp_deal_t q={.strip=(uint8_t)v[0],.label=TP_VENT};
        uint32_t time=30000+1000*tp_digit(q.strip);
        tp_state_t t={.pressed=true,.roll=v[1],.pitch=v[2]};
        tp_tick(&t,TP_HOLD_MS-1);
        tp_update_lock(&t,q.strip);
        CHECK(!t.pose_locked);
        t.roll=v[3]; t.pitch=v[4];
        tp_tick(&t,1);
        tp_update_lock(&t,q.strip);
        CHECK(!t.pose_locked && tp_release(q,&t,1,time)==TP_POSE);
        t.roll=v[1]; t.pitch=v[2];
        tp_update_lock(&t,q.strip);
        CHECK(t.pose_locked);
        t.roll=v[3]; t.pitch=v[4];
        tp_update_lock(&t,q.strip);
        CHECK(t.pose_locked && tp_release(q,&t,1,time)==TP_OK);
        CHECK(tp_release(q,&t,1,33000)==TP_CLOCK);
        t.roll=v[5]; t.pitch=v[6];
        CHECK(tp_release(q,&t,1,time)==TP_POSE);
        tp_update_lock(&t,q.strip);
        CHECK(!t.pose_locked);
        t.roll=v[3]; t.pitch=v[4];
        tp_update_lock(&t,q.strip);
        CHECK(!t.pose_locked);
        t.roll=v[1]; t.pitch=v[2];
        tp_update_lock(&t,q.strip);
        CHECK(t.pose_locked);
        t.tilt_unavailable=true;
        tp_update_lock(&t,q.strip);
        CHECK(!t.pose_locked);
        t.tilt_unavailable=false;
        tp_update_lock(&t,q.strip);
        CHECK(t.pose_locked);
        tp_cancel(&t);
        CHECK(!t.pose_locked && !t.pressed);
    }
}

static void hardware(void)
{
    static const float xy[][2]={{0.6f,0},{0,0.6f},{-0.6f,0},{0,-0.6f}};
    /* S31 orientation sample. Lowered top, lowered right, then reflected samples for
       bottom and left. Each new grip follows a gap longer than STALE_MS. */
    motion_t board={0};
    CHECK(motion_feed(&board,(motion_sample_t){.015f,-.394f,.917f,100}));
    CHECK(board.pitch==-23 && motion_maze_angle(&board,true)==23 && motion_maze_angle(&board,false)==0);
    CHECK(motion_feed(&board,(motion_sample_t){-.480f,.013f,.862f,300}));
    CHECK(board.roll==-29 && motion_maze_angle(&board,false)==29 && motion_maze_angle(&board,true)==0);
    CHECK(motion_feed(&board,(motion_sample_t){.015f,.394f,.917f,500}));
    CHECK(motion_maze_angle(&board,true)==-23);
    CHECK(motion_feed(&board,(motion_sample_t){.480f,.013f,.862f,700}));
    CHECK(motion_maze_angle(&board,false)==-29);
    CHECK(motion_feed(&board,(motion_sample_t){0,0,1,900}));
    CHECK(!motion_maze_angle(&board,false) && !motion_maze_angle(&board,true));
    for (unsigned i=0;i<4;i++) {
        float x=xy[i][0],y=xy[i][1];
        motion_t m={0};
        CHECK(!motion_fresh(&m,0));
        CHECK(motion_feed(&m,(motion_sample_t){x,y,0.8f,100}));
        CHECK(motion_align_right(&m,110) && m.roll==37 && m.pitch==0);
        CHECK(motion_maze_angle(&m,false)==37 && !motion_maze_angle(&m,true));
        CHECK(motion_feed(&m,(motion_sample_t){-x,-y,0.8f,300}));
        CHECK(tp_locked(TP_BLUE,m.roll,m.pitch));
        CHECK(motion_feed(&m,(motion_sample_t){-y*1.2f,x*1.2f,0.69f,500}));
        CHECK(tp_locked(TP_GREEN,m.roll,m.pitch));
        CHECK(motion_maze_angle(&m,true)>0);
        CHECK(!motion_feed(&m,(motion_sample_t){0,0,1.5f,525}));
        CHECK(motion_fresh(&m,650) && !motion_fresh(&m,651));
        CHECK(motion_feed(&m,(motion_sample_t){0.02f,-0.01f,1,730}));
        CHECK(m.roll==0 && m.pitch==0 && tp_locked(TP_WHITE,m.roll,m.pitch));
        CHECK(!motion_align_right(&m,730));
        CHECK(motion_feed(&m,(motion_sample_t){x,y,0.8f,750}));
        CHECK(m.roll>0 && m.roll<28);
        for (uint32_t t=770;t<1010;t+=20) CHECK(motion_feed(&m,(motion_sample_t){x,y,0.8f,t}));
        CHECK(tp_locked(TP_YELLOW,m.roll,m.pitch));
        CHECK(!motion_feed(&m,(motion_sample_t){0,0,-1,1040}) && !motion_fresh(&m,1040));
    }
    for (unsigned pattern=0;pattern<TP_BANDS;pattern++) {
        unsigned samples[4]={0},began[4]={0};
        for (unsigned ms=0;ms<TP_PLAY_MS;ms+=10) {
            unsigned beat=tp_active_beat(pattern,ms);
            CHECK(beat<=3);
            if (!samples[beat]) began[beat]=ms;
            samples[beat]+=10;
        }
        for (unsigned beat=1;beat<=3;beat++) {
            CHECK(samples[beat]==tp_beat_ms(pattern,beat-1));
            if (beat>1) CHECK(began[beat]-began[beat-1]-samples[beat-1]==180);
        }
    }
}

static void distribution(void)
{
    int coverage[8][2][2]={0}, buttons[4][4][4]={0};
    for (uint32_t seed=0;seed<100000;seed++) {
        sd_puzzle_t p=sd_mission_puzzle(seed,SD_TACTILE);
        tp_deal_t q=tp_deal(seed), again=tp_deal(seed);
        CHECK(q.color==again.color && q.label==again.label && q.pattern==again.pattern &&
              q.strip==again.strip && q.letter==again.letter && p.serial[5]==q.letter);
        CHECK(q.color<4 && q.label<4 && q.strip<4 && q.pattern<8);
        ++coverage[q.pattern][p.frk][!!tp_vowel(&p)];
        ++buttons[q.color][q.label][q.strip];
    }
    for (unsigned i=0;i<8;i++) for (int j=0;j<2;j++) for (int k=0;k<2;k++)
        CHECK(coverage[i][j][k]>0);
    for (unsigned i=0;i<4;i++) for (int j=0;j<4;j++) for (int k=0;k<4;k++)
        CHECK(buttons[i][j][k]>0);
}

static sd_peer_t a,b;
static unsigned seq;
static bool send_op(uint8_t op,uint8_t value)
{
    sd_input_t in={a.game.state.round,++seq,0,op,value};
    sd_command_t cmd;
    sd_pack_command(in,0,&cmd);
    bool ok=sd_handle_command(&a,0,&cmd);
    CHECK(!sd_handle_command(&a,0,&cmd));
    return ok;
}

static void roundtrip(void)
{
    sd_init_seeded(&a.game,40);
    sd_init_seeded(&b.game,40);
    sd_state_t *s=&a.game.state;
    s->docked=true;
    s->phase=SD_LOBBY;
    CHECK(send_op(SD_MISSION,0) && s->mission==SD_RUNES);
    a.game.tactile_enabled=b.game.tactile_enabled=true;
    CHECK(send_op(SD_MISSION,0) && s->mission==SD_TACTILE);
    CHECK(sd_limit_ms(s)==135000 && sd_max_strikes(s)==3 && !sd_wire_panel(s,1) && !sd_wire_panel(s,2));
    sd_packet_t pkt;
    sd_publish(&a,&pkt);
    CHECK(sd_receive(&b,0,&pkt));
    CHECK(!strcmp(b.game.state.puzzle.serial,"S02-1U9"));
    s->phase=SD_PLAY;
    s->remaining=135000;
    s->docked=false;
    CHECK(send_op(SD_OPEN,1) && !send_op(SD_SWIPE,1));
    CHECK(!send_op(SD_BUTTON,TP_RELEASE) && !send_op(SD_TUNE,5));
    CHECK(send_op(SD_BUTTON,TP_DOWN));
    sd_pose_t apart={.apart=true,.online=true};
    sd_step(&a.game,apart,500);
    CHECK(send_op(SD_BUTTON,TP_CANCEL) && !s->strikes);
    CHECK(send_op(SD_BUTTON,TP_DOWN));
    sd_step(&a.game,apart,500);
    s->tp.tilt_unavailable=true;
    CHECK(send_op(SD_BUTTON,TP_RELEASE) && !s->strikes && !s->tp.pressed && !s->solved);
    s->tp.tilt_unavailable=false;
    CHECK(send_op(SD_BUTTON,TP_DOWN));
    sd_step(&a.game,apart,500);
    CHECK(send_op(SD_BUTTON,TP_RELEASE) && s->tp.error==TP_POSE && s->strikes==1);
    CHECK(!send_op(SD_BUTTON,TP_DOWN));
    sd_step(&a.game,apart,1200);
    CHECK(send_op(SD_BUTTON,TP_DOWN));
    sd_step(&a.game,apart,500);
    s->tp.pitch=40;
    /* The second field trial held the threshold for 860 ms, then fell to
       39 degrees for the last 190 ms before the finger came up. */
    sd_step(&a.game,apart,860);
    s->tp.pitch=39;
    sd_step(&a.game,apart,190);
    CHECK(send_op(SD_BUTTON,TP_RELEASE) && s->solved==1);
    sd_step(&a.game,apart,1000);
    CHECK(send_op(SD_OPEN,2) && !send_op(SD_LOCK,0) && !send_op(SD_TUNE,9));
    CHECK(send_op(SD_LISTEN,0) && !send_op(SD_LISTEN,0));
    CHECK(send_op(SD_TUNE,6) && !send_op(SD_LOCK,0));
    sd_step(&a.game,apart,TP_PLAY_MS);
    CHECK(send_op(SD_LISTEN,0) && s->tp.playback==2);
    sd_step(&a.game,(sd_pose_t){0},100);
    CHECK(!s->tp.play_ms && !send_op(SD_LOCK,0));
    sd_step(&a.game,apart,800);
    CHECK(send_op(SD_LOCK,0) && s->phase==SD_VENT && s->solved==3);
    sd_publish(&a,&pkt);
    sd_packet_t bad=pkt;
    bad.bytes[64]=9;
    CHECK(!sd_receive(&b,0,&bad));
    bad=pkt;
    bad.bytes[65]=TP_BAND+1;
    CHECK(!sd_receive(&b,0,&bad));
    CHECK(sd_receive(&b,0,&pkt) && b.game.state.tp.band==6 && b.game.state.solved==3);
    CHECK(!b.game.state.tp.playback && !b.game.state.tp.pitch);
}
int main(void)
{
    rules();
    release_margin();
    hardware();
    distribution();
    roundtrip();
    puts("100000 deals, 64 button/strip combinations, 32 pulse cases, release clock and sync passed");
    return 0;
}
