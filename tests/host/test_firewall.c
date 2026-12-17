// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)

/* Independent search. A step must be clear at both ends of its time slot.
   Waiting is allowed on the approach but never required inside a gate. */
enum { SLOT=500, PERIOD=4*FW_LASER_MS/SLOT };
static int route(fw_state_t f,int closed,int phase)
{
    int dist[PERIOD][FW_CELLS]={{0}};
    unsigned queue[PERIOD*FW_CELLS], head=0, tail=0;
    int timed=phase>=0;
    if(!timed) phase=0;
    dist[phase][f.pos]=1;
    queue[tail++]=phase*FW_CELLS+f.pos;
    while(head<tail) {
        unsigned item=queue[head++], from=item%FW_CELLS, t=item/FW_CELLS;
        if(from==f.goal) return dist[t][from]-1;
        unsigned next=timed?(t+1)%PERIOD:0;
        if(timed && from==fw_laser_cell(next*SLOT)) continue;
        for(unsigned to=0;to<FW_CELLS;to++) {
            if(dist[next][to] || (int)to==closed) continue;
            if(to==from) {
                if(!fw_safe(to)) continue;
            } else if(fw_wall(from,to)) continue;
            if(timed && (to==fw_laser_cell(t*SLOT) || to==fw_laser_cell(next*SLOT))) continue;
            dist[next][to]=dist[t][from]+1;
            queue[tail++]=next*FW_CELLS+to;
        }
    }
    return -1;
}

static void routes(void)
{
    bool seen[FW_CELLS][FW_CELLS]={{false}};
    int count=0, north=0, shortest=FW_CELLS, longest=0;
    for(unsigned seed=0;seed<4096;seed++) {
        fw_state_t f=fw_deal(seed);
        CHECK(fw_safe(f.pos) && f.safe==f.pos && fw_safe(f.goal));
        CHECK(f.pos!=f.goal && f.gate==FW_SHUT);
        if(seen[f.pos][f.goal]) continue;
        seen[f.pos][f.goal]=true;
        ++count;
        if(f.pos<f.goal) ++north;
        int moves=route(f,-1,-1);
        int direct=abs(f.pos/FW_SIDE-f.goal/FW_SIDE)+abs(f.pos%FW_SIDE-f.goal%FW_SIDE);
        CHECK(moves>=direct+4 && moves>=9 && moves<=13);
        CHECK(route(f,FW_A_CELL,-1)<0 && route(f,FW_B_CELL,-1)<0);
        for(int i=0;i<PERIOD;i++) CHECK(route(f,-1,i)>0);
        if(moves<shortest) shortest=moves;
        if(moves>longest) longest=moves;
    }
    for(int i=0;i<FW_CELLS;i++) for(int j=0;j<FW_CELLS;j++)
        CHECK(seen[i][j]==seen[j][i] && fw_wall(i,j)==fw_wall(j,i));
    CHECK(count==48 && north==24 && shortest==9 && longest==13);
    printf("%d starts, both gates mandatory, %d-%d moves, %d safe timing cases\n",
           count,shortest,longest,count*PERIOD);
}

static void motion(void)
{
    fw_state_t f=fw_deal(40);
    CHECK(f.pos==15 && f.goal==5);
    CHECK(fw_move(&f,FW_LEFT,0)==FW_NONE);
    CHECK(fw_move(&f,FW_UP,0)==FW_WALL && f.pos==15);
    CHECK(fw_move(&f,FW_RIGHT,0)==FW_MOVED && f.safe==16);
    CHECK(fw_move(&f,FW_RIGHT,0)==FW_LOCKED_A);
    f.gate=FW_A; f.left_ms=FW_OPEN_MS;
    CHECK(fw_move(&f,FW_RIGHT,0)==FW_MOVED && f.pos==FW_A_CELL);
    CHECK(fw_tick(&f,FW_OPEN_MS,FW_OPEN_MS,true)==FW_BOUNCE && f.pos==16);
    CHECK(!f.gate && f.cool_ms[0]==FW_COOL_MS);
    CHECK(fw_tick(&f,5000,FW_COOL_MS,false)==FW_NONE && !f.cool_ms[0]);
    f.gate=FW_A; f.left_ms=FW_OPEN_MS;
    CHECK(fw_move(&f,FW_RIGHT,0)==FW_MOVED && fw_move(&f,FW_RIGHT,0)==FW_MOVED);
    CHECK(fw_close(&f)==FW_NONE && f.safe==18 && f.pos==18);
    CHECK(fw_move(&f,FW_UP,1500)==FW_LASER && f.pos==18);
    CHECK(fw_move(&f,FW_UP,0)==FW_MOVED && f.pos==13);
    CHECK(fw_tick(&f,3000,3000,true)==FW_LASER && f.pos==18);
    CHECK(fw_tick(&f,4500,1500,true)==FW_NONE);
    CHECK(fw_move(&f,FW_UP,0)==FW_MOVED);
    fw_leave(&f);
    CHECK(f.pos==18 && f.epoch==1);
    f.gate=FW_A; f.left_ms=FW_OPEN_MS;
    CHECK(fw_move(&f,FW_LEFT,0)==FW_MOVED && fw_close(&f)==FW_BOUNCE && f.pos==18);
}

static void protocol(void)
{
    sd_peer_t host={0}, remote={0};
    sd_init_seeded(&host.game,40);
    sd_state_t *s=&host.game.state;
    s->mission=SD_FIREWALL;
    s->phase=SD_ARMED;
    sd_pose_t apart={.online=true,.apart=true};
    sd_step(&host.game,apart,SD_SEPARATE_MS);
    CHECK(s->remaining==150000 && s->fw.pos==15);
    CHECK(sd_apply(&host.game,(sd_input_t){1,1,0,SD_OPEN,2}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,2,0,SD_SWIPE,1}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,3,0,SD_GATE,FW_A}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,1,1,SD_MOVE,FW_RIGHT}));
    sd_command_t open,release;
    sd_pack_command((sd_input_t){1,2,1,SD_GATE,FW_A},s->fw.epoch,&open);
    sd_pack_command((sd_input_t){1,3,1,SD_GATE,FW_SHUT},s->fw.epoch,&release);
    CHECK(sd_handle_command(&host,1,&open));
    sd_step(&host.game,apart,100);
    CHECK(sd_handle_command(&host,1,&open) && s->fw.left_ms==2900);
    sd_packet_t state,bad;
    sd_publish(&host,&state);
    bad=state; bad.bytes[69]=3; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[67]=25; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[68]=17; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[79]=13; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[71]=255; CHECK(!sd_receive(&remote,0,&bad));
    CHECK(sd_receive(&remote,0,&state));
    CHECK(remote.game.state.fw.gate==FW_A && remote.game.state.fw.left_ms==2900);
    CHECK(sd_handle_command(&host,1,&release));
    sd_step(&host.game,apart,FW_COOL_MS);
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    sd_pack_command((sd_input_t){1,4,1,SD_GATE,FW_A},s->fw.epoch,&open);
    CHECK(sd_handle_command(&host,1,&open));
    sd_step(&host.game,apart,FW_LEASE_MS);
    CHECK(!s->fw.gate && !sd_handle_command(&host,1,&open));
    sd_pack_command((sd_input_t){1,5,1,SD_GATE,FW_B},s->fw.epoch,&open);
    CHECK(sd_apply(&host.game,(sd_input_t){1,4,0,SD_BACK,0}));
    CHECK(sd_apply(&host.game,(sd_input_t){1,5,0,SD_OPEN,2}));
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    sd_pack_command((sd_input_t){1,6,1,SD_GATE,FW_B},s->fw.epoch,&open);
    sd_step(&host.game,(sd_pose_t){0},1000);
    sd_step(&host.game,apart,1000);
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    CHECK(sd_apply(&host.game,(sd_input_t){1,7,1,SD_GATE,FW_B}));
    sd_step(&host.game,apart,s->remaining);
    CHECK(s->phase==SD_RESULT && s->result==SD_TIMEOUT && !s->fw.gate);
}

int main(void)
{
    routes();
    motion();
    protocol();
    return 0;
}
