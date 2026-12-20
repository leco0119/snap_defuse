// SPDX-License-Identifier: Apache-2.0
#include "sd_radio.h"
#include "../../components/snap_link/include/snap_wireless.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static sd_peer_t host,peer;
static sd_state_t *s=&host.game.state;
static unsigned packets;
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"operations %d seed=%u focus=%u solved=%u: %s\n",__LINE__,s->seed,s->focus,s->solved,#x); exit(1); } } while(0)

static void copy_state(void)
{
    sd_packet_t p;
    sd_publish(&host,&p);
    CHECK(sd_receive(&peer,0,&p));
    CHECK(!sd_receive(&peer,0,&p));
    const sd_state_t *t=&peer.game.state;
    CHECK(sd_deck(s)==sd_deck(t) && s->mission==t->mission && s->seed==t->seed);
    CHECK(!memcmp(&s->puzzle,&t->puzzle,sizeof s->puzzle));
    CHECK(s->options==t->options && s->manual==t->manual && s->latch==t->latch);
    CHECK(s->menu==t->menu && s->draft==t->draft && s->letters==t->letters);
    CHECK(!memcmp(t->cut,s->cut,sizeof s->cut) && t->rune_step==s->rune_step && t->tp.band==s->tp.band);
    CHECK(t->phase==s->phase && t->focus==s->focus && t->solved==s->solved);
    CHECK(!memcmp(t->split,s->split,sizeof s->split));
    CHECK(t->remaining==s->remaining && t->strikes==s->strikes);
    if(sd_in_map(s)) CHECK(t->fw.pos==s->fw.pos && t->fw.chart==s->fw.chart);
    if(sd_in_maze(s)) CHECK(t->maze.clock==s->maze.clock && t->maze.hit==s->maze.hit);
    ++packets;
}

static void send(unsigned side,unsigned op,unsigned value)
{
    sd_input_t input={s->round,host.game.seen[side]+1,(uint8_t)side,(uint8_t)op,(uint8_t)value};
    CHECK(sd_apply(&host.game,input));
    copy_state();
}

static void build(unsigned mission,unsigned seed,unsigned options)
{
    host=peer=(sd_peer_t){0};
    sd_init_seeded(&host.game,seed);
    sd_init(&peer.game);
    peer.game.tactile_enabled=host.game.tactile_enabled=true;
    peer.game.maze_enabled=host.game.maze_enabled=true;
    s->unlocked=true;
    s->mission=(uint8_t)mission;
    s->options=(uint8_t)options;
    s->puzzle=sd_random_mission(mission)?(sd_puzzle_t){0}:sd_mission_puzzle(seed,mission);
    s->phase=SD_LOBBY;
    s->docked=true;
    copy_state();
}

static void tick(unsigned dt)
{
    sd_step(&host.game,(sd_pose_t){.apart=true,.online=true,.manual=s->manual},dt);
    copy_state();
}

static void wireless_window(void)
{
    build(SD_TRAINING,40,0);
    s->manual=true;
    send(0,SD_READY,1);
    send(1,SD_READY,1);
    tick(SD_SEPARATE_MS);
    for(unsigned slot=1;slot<=2;slot++) {
        send(0,SD_OPEN,slot);
        tick(30);
        send(0,SD_SWIPE,sd_choice(&s->puzzle,slot).number);
        tick(SD_FLASH_MS);
    }
    CHECK(s->phase==SD_VENT && s->can_snap);
    sd_vent_t q=sd_vent_deal(s->seed,0);
    unsigned field=sd_vent_edge(q,true,q.expert,0);
    unsigned expert=sd_vent_edge(q,false,q.field,0);
    send(0,SD_LATCH,field);
    CHECK(s->note_ms==1500 && peer.game.state.note_ms==1500);
    tick(1000);
    CHECK(!sd_apply(&host.game,(sd_input_t){s->round,host.game.seen[0]+1,0,SD_LATCH,(uint8_t)field}));
    tick(499);
    CHECK(s->latch==field && s->note_ms==1 && peer.game.state.note_ms==1);
    tick(1);
    CHECK(!s->latch && !s->vents && !s->strikes);
    /* The second player now starts a fresh window. */
    send(1,SD_LATCH,expert);
    CHECK(s->latch==4+expert && !s->vents);
    tick(1499);
    send(0,SD_LATCH,field);
    CHECK(s->vents==1 && !s->latch && !s->strikes);
}

/* Set up prior solved slots to exercise each combination of concurrent
   packet fields, then enter the actual live panel and use its commands. */
static void exercise(unsigned mission,unsigned seed)
{
    build(mission,seed,seed%16);
    if (sd_random_mission(mission)) CHECK(!sd_module(sd_deck(s),1));
    send(0,SD_READY,1);
    send(1,SD_READY,1);
    tick(599);
    if (sd_random_mission(mission)) CHECK(s->phase==SD_ARMED && !sd_module(sd_deck(s),1));
    tick(1);
    unsigned lay=sd_deck(s),n=sd_slots(lay);
    CHECK(s->remaining==sd_limit_ms(s));
    if(sd_slot(lay,MOD_MAZE))
        CHECK(!sd_apply(&host.game,(sd_input_t){s->round,2,0,SD_OPEN,(uint8_t)n}));
    for(unsigned i=1;i<=n;i++) {
        send(0,SD_OPEN,i);
        tick(30);
        sd_module_t kind=sd_module(lay,i);
        switch(kind) {
        case MOD_THREE: case MOD_FOUR: case MOD_FIVE:
            send(0,SD_SWIPE,sd_choice(&s->puzzle,kind).number);
            break;
        case MOD_RUNES:{
            rune_deal_t q=rune_deal(seed);
            for(unsigned j=0;j<4;j++) send(0,SD_RUNE,q.order[j]);
            break;
        }
        case MOD_PULSE:
            send(0,SD_TUNE,tp_band(tp_deal(seed).pattern,&s->puzzle));
            send(0,SD_LOCK,0);
            break;
        case MOD_GRAVITY:{
            tp_deal_t q=tp_deal(seed);
            send(0,SD_BUTTON,TP_DOWN);
            if(!tp_tap(q,s->puzzle.batteries)) {
                s->tp.roll=q.strip==TP_BLUE?-35:q.strip==TP_YELLOW?35:0;
                s->tp.pitch=q.strip==TP_GREEN?50:0;
                tick(500);
                for(int j=0;j<110 && !tp_digit_visible(s->remaining,tp_digit(q.strip));j++) tick(100);
            }
            send(0,SD_BUTTON,TP_RELEASE);
            break;
        }
        case MOD_FIREWALL:{
            send(1,SD_CHART,1+(s->fw.layout+1)%FW_MAPS);
            tick(FW_MISMATCH_MS);
            send(1,SD_CHART,s->fw.layout+1);
            const fw_map_t *m=fw_map(s->fw.layout);
            for(unsigned j=0;j<FW_CELLS;j++) {
                int diff=(int)s->fw.goal-(int)j;
                if ((abs(diff)!=5 && abs(diff)!=1) || fw_wall(s->fw.layout,j,s->fw.goal) ||
                    !fw_safe(s->fw.layout,j) || j==m->gate[0] || j==m->gate[1]) continue;
                s->fw.pos=s->fw.safe=(uint8_t)j;
                send(0,SD_MOVE,diff==1?FW_RIGHT:diff==-1?FW_LEFT:diff==5?FW_DOWN:FW_UP);
                break;
            }
            break;
        }
        case MOD_SYNC:{
            sl_deal_t q=sl_deal(seed);
            s->sl.x=q.goal.left;
            s->sl.y=q.goal.top;
            send(1,SD_TRIGGER,0);
            tick(90);
            send(0,SD_TRIGGER,0);
            break;
        }
        case MOD_MAZE:
            CHECK(i==n && sd_in_maze(s));
            if(sd_max_strikes(s)>1) {
                s->maze.phase=MZ_MOVING;
                s->maze.x=MZ_R*MZ_UNIT;
                send(0,SD_AXIS,MZ_LIMIT);
                send(1,SD_AXIS,0);
                tick(20);
                CHECK(s->maze.phase==MZ_HIT && s->strikes==1);
                for(int j=0;j<12;j++) {
                    send(0,SD_AXIS,MZ_LIMIT);
                    send(1,SD_AXIS,MZ_LIMIT);
                    tick(100);
                }
                CHECK(!s->maze.hit && s->strikes==1);
            }
            s->maze.phase=MZ_DOCKED;
            s->maze.relay=true;
            s->maze.hold=0;
            send(1,SD_TRIGGER,0);
            tick(80);
            send(0,SD_TRIGGER,0);
            break;
        default: CHECK(false);
        }
        CHECK(sd_done(s,kind));
        tick(950);
    }
    CHECK(s->phase==SD_VENT && sd_complete(s));
    for(unsigned j=0;j<2;j++) {
        sd_vent_t q=sd_vent_deal(seed,j);
        sd_pose_t pose={.confirmed=true,.online=true,.session=j+1,.rotation=sd_reverse(s)?180:0};
        pose.edge[0]=sd_vent_edge(q,true,q.expert,s->strikes);
        pose.edge[1]=sd_contact_edge(q,false,q.field,s->strikes,sd_reverse(s));
        sd_step(&host.game,pose,20);
        copy_state();
        if(!j) tick(600);
    }
    CHECK(s->result==SD_CLEAR && sd_stars(s));
    if(mission==SD_FREE) {
        sd_book_t book={0};
        CHECK(!sd_record(&book,s) && !sd_cleared(&book.profile));
        send(0,SD_RETRY,0);
        CHECK(s->phase==SD_ARMED && s->seed==seed && s->mission==SD_FREE);
    }
}

typedef struct { unsigned calls; uint32_t value; } sample_t;

static uint32_t sample(void *context)
{
    sample_t *probe=context;
    probe->calls++;
    return probe->value;
}

static void release_gate(void)
{
    for(unsigned manual=0;manual<=1;manual++) {
        unsigned first=0;
        bool varied=false;
        for(unsigned attempt=0;attempt<12;attempt++) {
            build(SD_CRISIS,40,0);
            sample_t probe={0,attempt};
            host.game.draw_sample=sample;
            host.game.draw_context=&probe;
            s->manual=manual!=0;
            send(0,SD_READY,1);
            send(1,SD_READY,1);
            send(0,SD_READY,0);
            send(0,SD_READY,1);
            tick(599);
            CHECK(!probe.calls && s->seed==40 && s->phase==SD_ARMED && !sd_module(sd_deck(s),1));
            sd_step(&host.game,(sd_pose_t){0},10); /* A gap invalidates the separation. */
            copy_state();
            tick(599);
            CHECK(!probe.calls && !s->remaining && !s->puzzle.serial[0]);
            tick(1);
            CHECK(probe.calls==1 && s->phase==SD_PLAY && s->seed==sd_redeal_seed(s->mission,40,attempt));
            unsigned dealt=sd_deck(s);
            if (!attempt) first=dealt;
            if (first!=dealt) varied=true;
            sd_step(&host.game,(sd_pose_t){0},15);
            tick(625);
            CHECK(probe.calls==1 && sd_deck(s)==dealt);
        }
        CHECK(varied);
    }
}

static void campaign_draws(void)
{
    static const unsigned recipes[][3]={{2,1,0},{1,2,0},{1,2,1},{1,1,2},{0,2,2}};
    static const unsigned counts[]={4,5,15,21,9};
    static const unsigned ids[]={SD_TRAINING,SD_RUNES,SD_TACTILE,SD_FIREWALL,SD_TANDEM,
                                 SD_HYBRID,SD_RELAY,SD_CRISIS,SD_CRITICAL,SD_FINAL};
    build(SD_TRAINING,40,0);
    CHECK(!sd_level(SD_RUSH) && !sd_level(SD_FREE));
    for(unsigned i=0;i<SD_LEVELS;i++) {
        CHECK(s->mission==ids[i] && sd_level(ids[i])==i+1);
        send(0,SD_MISSION,0);
    }
    CHECK(s->mission==SD_RUSH && !s->maze.practice);
    send(0,SD_MISSION,0);
    CHECK(s->maze.practice);
    send(0,SD_MISSION,0);
    CHECK(s->mission==SD_TRAINING && !s->maze.practice);
    for(unsigned mission=SD_HYBRID;mission<=SD_FINAL;mission++) {
        unsigned seen[21]={0},n=0;
        for(unsigned seed=0;seed<10000;seed++) {
            unsigned deck=sd_layout(mission,seed);
            unsigned actual[3]={0};
            unsigned wires=0;
            for(unsigned j=1;j<=sd_slots(deck);j++) {
                sd_module_t card=sd_module(deck,j);
                CHECK(card>=MOD_THREE && card<=MOD_MAZE);
                CHECK(sd_slot(deck,card)==j);
                if (card<=MOD_FIVE) CHECK(++wires==1);
                CHECK(sd_difficulty(card)==sd_tier(mission,j));
                actual[sd_difficulty(card)]++;
            }
            CHECK(!memcmp(actual,recipes[mission-SD_HYBRID],sizeof actual));
            CHECK(!sd_slot(deck,MOD_MAZE) || (mission>=SD_CRISIS && sd_slot(deck,MOD_MAZE)==4));
            CHECK(sd_layout(mission,sd_redeal_seed(mission,seed,1847))!=deck);
            unsigned i=0;
            while (i<n && seen[i]!=deck) i++;
            if (i==n) {
                CHECK(n<counts[mission-SD_HYBRID]);
                seen[n++]=deck;
                exercise(mission,seed);
            }
        }
        CHECK(n==counts[mission-SD_HYBRID]);
    }
}

static void discovery(void)
{
    snap_wireless_t a,b,c;
    sw_init(&a,1,0); sw_init(&b,2,0); sw_init(&c,3,0);
    sw_touch(&a,true,200,410,2999);
    uint8_t data[SW_BYTES]; uint64_t to;
    CHECK(!sw_send(&a,5000,77,&to,data));
    sw_touch(&a,false,200,410,5000);
    sw_touch(&a,true,200,410,5010);
    sw_touch(&b,true,200,410,5010);
    sw_touch(&c,true,200,410,5010);
    CHECK(!sw_send(&a,6509,77,&to,data));
    for(unsigned now=6510;now<9300;now+=100) {
        if(sw_send(&a,now,77,&to,data) && now!=7110)
            sw_receive(&b,now,1,to,-39,data,sizeof data);
        if(sw_send(&c,now,79,&to,data))
            sw_receive(&a,now,3,to,-83,data,sizeof data);
        if(sw_send(&b,now,78,&to,data) && now!=7010)
            sw_receive(&a,now,2,to,-40,data,sizeof data);
    }
    CHECK(a.link.partner_id==2 && b.link.partner_id==1);
    CHECK(a.link.manual_session && a.link.manual_session==b.link.manual_session);
    CHECK(!c.link.partner_id && !a.link.docked && !b.link.dock_count);
    CHECK(!sw_send(&c,20000,79,&to,data) && !c.token);
}

int main(void)
{
    discovery();
    wireless_window();
    unsigned valid=0,pools=0;
    for(unsigned id=0;id<=SD_CODE_MASK;id++) {
        if(!sd_code_valid(id)) continue;
        char text[5];
        sd_format_code(text,id,4);
        unsigned back=0;
        for(unsigned i=0;i<4;i++) {
            unsigned j=0;
            while(j<32 && sd_character(j)!=text[i]) j++;
            CHECK(j<32);
            back=(back<<5)|j;
        }
        CHECK(back==id);
        ++valid;
    }
    CHECK(valid==559104);
    for (unsigned mask=0;mask<=127;mask++) {
        if (!sd_code_valid(mask)) continue;
        exercise(SD_FREE,mask);
        exercise(SD_FREE,mask|(7<<7)|(2<<10)|(1<<12)|(127<<13));
        pools++;
    }
    CHECK(pools==91);
    release_gate();
    campaign_draws();
    printf("%u codes, %u pools, 50000 campaign deals, 54 combinations, %u snapshots\n",valid,pools,packets);
    return 0;
}
