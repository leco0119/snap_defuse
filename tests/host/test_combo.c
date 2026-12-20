// SPDX-License-Identifier: Apache-2.0
#include "sd_radio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"combo failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static sd_peer_t field, expert;
static sd_state_t *const s=&field.game.state;
static sd_state_t *const t=&expert.game.state;
static const sd_pose_t apart={.apart=true,.online=true};

static void mirror(void)
{
    sd_packet_t packet;
    sd_publish(&field,&packet);
    CHECK(sizeof packet==80 && SD_AIR_BYTES==98 && packet.bytes[2]==9);
    CHECK(sd_receive(&expert,s->agent,&packet));
    CHECK(!sd_receive(&expert,s->agent,&packet));
    CHECK(s->phase==t->phase && s->mission==t->mission && s->agent==t->agent && s->seed==t->seed);
    CHECK(s->elapsed==t->elapsed && s->remaining==t->remaining && s->apart_ms==t->apart_ms);
    CHECK(s->solved==t->solved && s->focus==t->focus && s->note==t->note && s->note_ms==t->note_ms);
    CHECK(s->strikes==t->strikes && s->result==t->result && s->vents==t->vents);
    CHECK(!memcmp(s->split,t->split,sizeof s->split) && !memcmp(s->cut,t->cut,sizeof s->cut));
    CHECK(!memcmp(s->puzzle.wires,t->puzzle.wires,sizeof s->puzzle.wires));
    CHECK(!strcmp(s->puzzle.serial,t->puzzle.serial) && s->last_wire==t->last_wire);
    CHECK(s->maze.x==t->maze.x && s->maze.y==t->maze.y && s->maze.phase==t->maze.phase);
    CHECK(s->maze.map==t->maze.map);
    CHECK(s->maze.clock==t->maze.clock && s->maze.hit==t->maze.hit && s->maze.hold==t->maze.hold);
    CHECK(s->maze.horizontal==t->maze.horizontal && s->maze.vertical==t->maze.vertical);
    CHECK(s->rune_step==t->rune_step && s->rune_wrong==t->rune_wrong);
    CHECK(s->tp.band==t->tp.band && s->tp.error==t->tp.error && !t->tp.pressed && !t->tp.play_ms);
    CHECK(s->sl.x==t->sl.x && s->sl.y==t->sl.y && s->sl.first==t->sl.first);
    CHECK(s->sl.epoch==t->sl.epoch && s->sl.pressed_at==t->sl.pressed_at && s->sl.delta_ms==t->sl.delta_ms);
    CHECK(s->fw.layout==t->fw.layout && s->fw.chart==t->fw.chart);
    CHECK(s->fw.gate==t->fw.gate && s->fw.epoch==t->fw.epoch && s->fw.pos==t->fw.pos);
    CHECK(s->fw.goal==t->fw.goal && s->fw.safe==t->fw.safe && s->fw.left_ms==t->fw.left_ms);
    CHECK(!memcmp(s->fw.cool_ms,t->fw.cool_ms,sizeof s->fw.cool_ms));
}

static void tick(uint32_t ms)
{
    sd_step(&field.game,apart,ms);
    mirror();
}

static void start_seed(uint8_t mission,unsigned agent,uint32_t seed)
{
    field=(sd_peer_t){0};
    expert=(sd_peer_t){0};
    sd_init_seeded(&field.game,seed);
    sd_init(&expert.game);
    field.game.tactile_enabled=expert.game.tactile_enabled=true;
    s->agent=t->agent=(uint8_t)agent;
    s->mission=mission;
    s->puzzle=(sd_puzzle_t){0};
    s->phase=SD_ARMED;
    s->ready=3;
    mirror();
    tick(SD_SEPARATE_MS);
    CHECK(s->phase==SD_PLAY && s->remaining==(mission==SD_CRISIS?180000u:165000u) &&
          sd_max_strikes(s)==(mission>=SD_CRISIS?2:3) && s->fw.pos==(sd_slot(sd_deck(s),MOD_FIREWALL)?15:0));
}

static void start(uint8_t mission,unsigned agent)
{
    start_seed(mission,agent,40);
}

static void send_op(bool local,uint8_t op,uint8_t value)
{
    uint8_t id=(uint8_t)(s->agent ^ !local);
    sd_command_t wire;
    sd_input_t input={s->round,field.game.seen[id]+1,id,op,value};
    sd_pack_command(input,(op==SD_AXIS || op==SD_TRIGGER)?s->sl.epoch:s->fw.epoch,&wire);
    CHECK(sd_handle_command(&field,id,&wire));
    mirror();
}

static void solve_card(unsigned slot)
{
    send_op(true,SD_OPEN,(uint8_t)slot);
    tick(151);
    switch (sd_module(sd_deck(s),slot)) {
    case MOD_RUNES: {
        rune_deal_t q=rune_deal(s->seed);
        for (unsigned i=0;i<RUNE_KEYS;i++) send_op(true,SD_RUNE,q.order[i]);
        break;
    }
    case MOD_GRAVITY:
        send_op(true,SD_BUTTON,TP_DOWN);
        s->tp.pitch=42;
        tick(500);
        CHECK(s->tp.pose_locked);
        s->tp.pitch=37;
        send_op(true,SD_BUTTON,TP_RELEASE);
        break;
    case MOD_PULSE:
        send_op(true,SD_LISTEN,0);
        tick(TP_PLAY_MS);
        send_op(true,SD_TUNE,6);
        send_op(true,SD_LOCK,0);
        break;
    case MOD_THREE: case MOD_FOUR: case MOD_FIVE:
        send_op(true,SD_SWIPE,sd_choice(&s->puzzle,sd_wire_panel(s,slot)).number);
        break;
    case MOD_FIREWALL:
        send_op(false,SD_CHART,5);
        send_op(true,SD_MOVE,FW_RIGHT);
        send_op(false,SD_GATE,FW_A);
        send_op(true,SD_MOVE,FW_RIGHT);
        send_op(true,SD_MOVE,FW_RIGHT);
        send_op(false,SD_GATE,0);
        tick((9000u-s->elapsed%6000u)%6000u);
        send_op(true,SD_MOVE,FW_UP);
        send_op(true,SD_MOVE,FW_LEFT);
        send_op(true,SD_MOVE,FW_LEFT);
        send_op(false,SD_GATE,FW_B);
        send_op(true,SD_MOVE,FW_UP);
        send_op(true,SD_MOVE,FW_UP);
        send_op(false,SD_GATE,0);
        send_op(true,SD_MOVE,FW_LEFT);
        send_op(true,SD_MOVE,FW_DOWN);
        break;
    case MOD_SYNC:
        send_op(false,SD_AXIS,15);
        send_op(true,SD_AXIS,63);
        send_op(false,SD_AXIS,85);
        send_op(true,SD_AXIS,37);
        send_op(false,SD_AXIS,15);
        send_op(true,SD_AXIS,8);
        send_op(true,SD_TRIGGER,0);
        tick(SL_WINDOW_MS);
        send_op(false,SD_TRIGGER,0);
        break;
    default: CHECK(false);
    }
    CHECK(!s->strikes && s->note==SD_SOLVED && sd_done(s,sd_module(sd_deck(s),slot)));
}

static void permutations(void)
{
    for (uint8_t m=SD_HYBRID;m<=SD_CRITICAL;m++) for (unsigned a=0;a<2;a++) {
      unsigned slots=sd_slots(sd_layout(m,40));
      unsigned total=slots==4?24:6;
      for (unsigned n=0;n<total;n++) {
        start(m,a);
        unsigned order=n;
        uint8_t deck[SD_MAX_SLOTS]={1,2,3,4};
        for (unsigned left=slots;left;left--) {
            unsigned j=order%left;
            order/=left;
            tick(83);
            solve_card(deck[j]);
            deck[j]=deck[left-1];
            CHECK(s->phase==(left==1?SD_VENT:SD_PLAY) && sd_complete(s)==(left==1));
            CHECK(s->split[0]+s->split[1]+s->split[2]+s->split[3]==s->elapsed);
            tick(920);
        }
        CHECK(s->solved==sd_full_mask(sd_deck(s)) && s->can_snap && s->focus==0);
        for (unsigned k=0;k<SD_VENTS;k++) {
            sd_vent_t q=sd_vent_deal(s->seed,k);
            sd_pose_t pose={.online=true,.confirmed=true,.session=k+1};
            pose.edge[a]=sd_vent_edge(q,true,q.expert,0);
            pose.edge[a^1]=sd_vent_edge(q,false,q.field,0);
            sd_step(&field.game,pose,121);
            mirror();
            if (!k) tick(600);
        }
        CHECK(s->result==SD_CLEAR && t->solved==sd_full_mask(sd_deck(s)) && t->vents==2);
      }
    }
}

static void reject(const sd_packet_t *packet,unsigned offset,uint8_t byte)
{
    sd_packet_t bad=*packet;
    bad.bytes[offset]=byte;
    uint32_t revision=expert.revision;
    CHECK(!sd_receive(&expert,s->agent,&bad) && expert.revision==revision);
}

static void robustness(void)
{
    start_seed(SD_CRITICAL,0,758); /* Runes, five wires, firewall and sync. */
    send_op(true,SD_OPEN,2);
    tick(70231);
    send_op(true,SD_SWIPE,5);
    send_op(true,SD_BACK,0);
    send_op(true,SD_OPEN,4);
    tick(71357);
    send_op(false,SD_TRIGGER,0);
    CHECK(s->sl.pressed_at==141588 && t->cut[1]==16 && t->split[1]==70231 && t->split[3]==71357);
    sd_packet_t wire;
    sd_publish(&field,&wire);
    reject(&wire,2,4);   /* KD4 cannot carry these missions. */
    reject(&wire,6,SD_TANDEM);
    reject(&wire,8,16);
    reject(&wire,8,2);   /* Wire not cut. */
    reject(&wire,9,5);
    reject(&wire,14,32);
    reject(&wire,42,255); /* Split longer than the entire round. */
    reject(&wire,47,101);
    reject(&wire,69,12);
    reject(&wire,69,1);   /* Remote gate in the lock console. */
    reject(&wire,79,101);
    CHECK(sd_receive(&expert,0,&wire));
    tick(651);
    send_op(true,SD_TRIGGER,0);
    CHECK(t->note==SD_LATE && t->sl.delta_ms==651);
    send_op(true,SD_BACK,0);
    send_op(true,SD_OPEN,3);
    send_op(false,SD_CHART,5);
    send_op(false,SD_GATE,FW_A);
    uint16_t old=s->fw.epoch;
    send_op(true,SD_BACK,0);
    send_op(true,SD_OPEN,3);
    sd_command_t stale;
    sd_pack_command((sd_input_t){s->round,field.game.seen[1]+1,1,SD_GATE,FW_B},old,&stale);
    CHECK(!sd_handle_command(&field,1,&stale) && !s->fw.gate);
    tick(24000);
    CHECK(s->result==SD_TIMEOUT && t->elapsed==165000 && t->cut[1]==16);
    start(SD_RELAY,1);
    send_op(true,SD_OPEN,3);
    send_op(true,SD_TUNE,8);
    send_op(true,SD_LOCK,0);
    CHECK(s->note==SD_TACTILE_MISS && t->tp.error==TP_BAND);
    sd_publish(&field,&wire);
    reject(&wire,13,(TP_BANDS+1)<<3);
    reject(&wire,15,TP_BAND+1);
    reject(&wire,78,1);
    CHECK(sd_receive(&expert,1,&wire));
}

static snap_edge_t opposite(snap_edge_t edge)
{
    switch (edge) {
    case SNAP_EDGE_LEFT: return SNAP_EDGE_RIGHT;
    case SNAP_EDGE_RIGHT: return SNAP_EDGE_LEFT;
    case SNAP_EDGE_TOP: return SNAP_EDGE_BOTTOM;
    default: return SNAP_EDGE_TOP;
    }
}

/* Use the seed's raw edge and battery count as independent oracles. */
static void polarities(void)
{
    static const uint8_t edges[]={SNAP_EDGE_LEFT,SNAP_EDGE_RIGHT,SNAP_EDGE_TOP,SNAP_EDGE_BOTTOM};
    unsigned coverage[2]={0};
    for (unsigned seed=1;seed<=64;seed++) {
        sd_game_t base;
        sd_init_seeded(&base,seed);
        for (unsigned m=SD_RELAY;m<=SD_CRITICAL;m++) {
            base.state.mission=(uint8_t)m;
            base.state.solved=(uint8_t)sd_full_mask(sd_deck(&base.state));
            base.state.phase=SD_VENT;
            base.state.can_snap=true;
            base.state.remaining=SD_BUFFER_MS;
            bool inverted=m!=SD_RELAY && base.state.puzzle.batteries%2==1;
            CHECK(sd_reverse(&base.state)==inverted);
            for (unsigned stage=0;stage<2;stage++) for (unsigned errors=0;errors<2;errors++) {
                sd_vent_t q=sd_vent_deal(seed,stage);
                snap_edge_t target=errors?opposite(q.field_edge):q.field_edge;
                snap_edge_t match=inverted?target:opposite(target);
                coverage[inverted]|=1u<<(target-1);
                CHECK(sd_contact_edge(q,true,q.expert,errors,inverted)==target);
                CHECK(sd_contact_edge(q,false,q.field,errors,inverted)==match);
                base.state.vents=(uint8_t)stage;
                base.state.strikes=(uint8_t)errors;
                for (unsigned a=0;a<2;a++) for (unsigned turn=0;turn<2;turn++)
                for (unsigned i=0;i<4;i++) for (unsigned j=0;j<4;j++) {
                    sd_game_t g=base;
                    g.state.agent=(uint8_t)a;
                    sd_pose_t p={.online=true,.confirmed=true,.session=1,.rotation=(uint16_t)(180*turn)};
                    p.edge[a]=edges[i]; p.edge[1-a]=edges[j];
                    bool ok=turn==(unsigned)inverted && edges[i]==target && edges[j]==match;
                    sd_step(&g,p,30);
                    sd_step(&g,p,800);
                    CHECK(g.state.vents==stage+ok && g.state.strikes==errors+!ok && !g.state.can_snap);
                    CHECK((g.state.result==SD_CLEAR)==(stage && ok));
                    CHECK((g.state.result==SD_STRIKES)==(!ok && errors && m>=SD_CRISIS));
                    if (g.state.phase==SD_RESULT) continue;
                    sd_step(&g,apart,SD_SEPARATE_MS-1);
                    CHECK(!g.state.can_snap);
                    sd_step(&g,apart,1);
                    CHECK(g.state.can_snap);
                    sd_step(&g,p,20);
                    CHECK(g.state.vents==stage+ok && g.state.strikes==errors+!ok);
                }
            }
        }
    }
    CHECK(coverage[0]==15 && coverage[1]==15);
}

static void master_validation(void)
{
    start_seed(SD_CRITICAL,0,758);
    send_op(true,SD_OPEN,4);
    tick(126123);
    send_op(false,SD_TRIGGER,0);
    CHECK(t->split[3]==126123 && t->sl.pressed_at==126123);
    sd_packet_t packet;
    sd_publish(&field,&packet);
    reject(&packet,2,5);
    reject(&packet,8,16);
    reject(&packet,9,5);
    reject(&packet,13,9<<3);
    reject(&packet,14,0xe0);
    reject(&packet,45,255);
    reject(&packet,69,12);
    reject(&packet,78,101);
    reject(&packet,79,101);
    CHECK(sd_receive(&expert,0,&packet));
    start(SD_CRITICAL,1);
    send_op(true,SD_OPEN,1);
    send_op(true,SD_RUNE,0);
    CHECK(t->strikes==1 && t->rune_wrong==1);
    sd_publish(&field,&packet);
    reject(&packet,13,10<<3);
    reject(&packet,14,5);
    reject(&packet,14,0xf0);
    CHECK(sd_receive(&expert,1,&packet));
}

static void maze_signals(void)
{
    field=(sd_peer_t){0};
    expert=(sd_peer_t){0};
    sd_init_seeded(&field.game,40);
    sd_init(&expert.game);
    field.game.tactile_enabled=expert.game.tactile_enabled=true;
    field.game.maze_enabled=expert.game.maze_enabled=true;
    s->mission=SD_FINAL;
    s->puzzle=(sd_puzzle_t){0};
    s->phase=SD_ARMED; s->ready=3;
    tick(SD_SEPARATE_MS);
    CHECK(s->remaining==150000 && sd_max_strikes(s)==1);
    CHECK(!sd_apply(&field.game,(sd_input_t){1,1,0,SD_OPEN,4}));
    solve_card(3); tick(930);
    solve_card(1); tick(930);
    solve_card(2); tick(930);
    send_op(true,SD_OPEN,4);
    for (int i=0;i<4;i++) {
        send_op(false,SD_AXIS,20);
        send_op(true,SD_AXIS,20);
        tick(100);
    }
    CHECK(s->maze.phase==MZ_MOVING && s->maze.clock==50);
    send_op(false,SD_AXIS,40);
    tick(50);
    unsigned epoch=s->sl.epoch;
    send_op(true,SD_AXIS,20);
    tick(170); /* Only the expert sample expires during this interval. */
    CHECK(s->maze.phase==MZ_CENTER && s->maze.x==(MZ_START_X+18)*MZ_UNIT);
    CHECK(s->maze.clock==230 && s->sl.epoch!=epoch);
    sd_command_t stale;
    sd_pack_command((sd_input_t){1,field.game.seen[1]+1,1,SD_AXIS,0},(uint16_t)epoch,&stale);
    CHECK(!sd_handle_command(&field,1,&stale));
    tick(1000);
    CHECK(t->maze.clock==230 && t->maze.phase==MZ_CENTER);
    sd_packet_t wire;
    sd_publish(&field,&wire);
    reject(&wire,68,0xff);
    reject(&wire,70,0xff);
    reject(&wire,74,0xff);
    reject(&wire,77,41);
    reject(&wire,79,2);
    reject(&wire,79,4); /* Wrong course for this campaign seed. */
    reject(&wire,79,MZ_MAPS<<2);
    expert.game.maze_enabled=false;
    CHECK(!sd_receive(&expert,0,&wire));
    expert.game.maze_enabled=true;
    CHECK(sd_receive(&expert,0,&wire));
}

static void drill_maps(void)
{
    field=(sd_peer_t){0};
    expert=(sd_peer_t){0};
    sd_init_seeded(&field.game,40);
    sd_init(&expert.game);
    field.game.maze_enabled=expert.game.maze_enabled=true;
    field.game.tactile_enabled=expert.game.tactile_enabled=true;
    s->phase=SD_LOBBY;
    s->manual=s->docked=true;
    s->mission=SD_FINAL;
    s->maze.practice=true;
    s->puzzle=(sd_puzzle_t){0};
    CHECK(!sd_apply(&field.game,(sd_input_t){s->round,1,1,SD_DRILL_MAP,1}));
    CHECK(!sd_apply(&field.game,(sd_input_t){s->round,1,0,SD_DRILL_MAP,MZ_MAPS}));
    for(uint8_t i=1;i<MZ_MAPS;i++) {
        s->ready=2;
        CHECK(sd_apply(&field.game,(sd_input_t){s->round,(uint32_t)i+1,0,SD_DRILL_MAP,i}));
        CHECK(s->maze.map==i && !s->ready);
        sd_packet_t packet;
        sd_publish(&field,&packet);
        CHECK(sd_receive(&expert,0,&packet) && t->maze.map==i && t->maze.practice);
    }
    s->ready=3;
    s->phase=SD_ARMED;
    CHECK(!sd_apply(&field.game,(sd_input_t){s->round,10,0,SD_DRILL_MAP,0}));
    sd_step(&field.game,(sd_pose_t){.online=true,.manual=true},SD_SEPARATE_MS);
    CHECK(sd_in_maze(s) && s->maze.map==MZ_ESCORT);
    sd_packet_t packet;
    s->maze.phase=MZ_MOVING;
    s->maze.clock=8999;
    sd_publish(&field,&packet);
    CHECK(sd_receive(&expert,0,&packet) && t->maze.clock==8999 && t->maze.map==MZ_ESCORT);
    s->maze.clock=9000;
    sd_publish(&field,&packet);
    CHECK(!sd_receive(&expert,0,&packet));
    s->maze.clock=0;
    CHECK(sd_apply(&field.game,(sd_input_t){s->round,11,0,SD_EXIT_DRILL,0}));
    CHECK(s->phase==SD_LOBBY && s->maze.practice && s->maze.map==MZ_ESCORT);
}

int main(void)
{
    permutations();
    robustness();
    polarities();
    master_validation();
    maze_signals();
    drill_maps();
    puts("24 three-card and 96 four-card rounds, both roles, KD9 validation and long timers passed");
    return 0;
}
