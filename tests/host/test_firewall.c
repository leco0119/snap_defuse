// SPDX-License-Identifier: Apache-2.0
#include "app_game_sync.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while (0)

/* Independent search. A step must be clear at both ends of its time slot.
   Waiting is allowed on the approach but never required inside a gate. */
enum { SLOT=500, PERIOD=2*(FW_PATH_MAX-1)*FW_LASER_MS/SLOT };
static int route(fw_state_t f,int closed,int phase)
{
    int dist[PERIOD][FW_CELLS]={{0}};
    unsigned queue[PERIOD*FW_CELLS], head=0, tail=0;
    unsigned period=2u*(fw_map(f.layout)->count-1u)*FW_LASER_MS/SLOT;
    int timed=phase>=0;
    if(!timed) phase=0;
    dist[phase][f.pos]=1;
    queue[tail++]=phase*FW_CELLS+f.pos;
    while(head<tail) {
        unsigned item=queue[head++], from=item%FW_CELLS, t=item/FW_CELLS;
        if(from==f.goal) return dist[t][from]-1;
        unsigned next=timed?(t+1)%period:0;
        if(timed && from==fw_laser_cell(f.layout,next*SLOT)) continue;
        for(unsigned to=0;to<FW_CELLS;to++) {
            if(dist[next][to] || (int)to==closed) continue;
            if(to==from) {
                if(!fw_safe(f.layout,to)) continue;
            } else if(fw_wall(f.layout,from,to)) continue;
            if(timed && (to==fw_laser_cell(f.layout,t*SLOT) || to==fw_laser_cell(f.layout,next*SLOT))) continue;
            dist[next][to]=dist[t][from]+1;
            queue[tail++]=next*FW_CELLS+to;
        }
    }
    return -1;
}

/* One signal must be ambiguous. The pair identifies exactly one board.
   Exercise every layout, directed endpoint pair and starting patrol phase. */
static void routes(void)
{
    static bool seen[FW_MAPS][FW_CELLS][FW_CELLS];
    int count=0, shortest=FW_CELLS, longest=0, timed=0;
    for (unsigned seed=0;seed<50000;seed++) {
        fw_state_t f=fw_deal(seed);
        CHECK(f.layout<FW_MAPS && !f.chart && !f.gate && f.safe==f.pos);
        CHECK(fw_safe(f.layout,f.pos) && fw_safe(f.layout,f.goal) && f.pos!=f.goal);
        const fw_map_t *m=fw_map(f.layout);
        if(seen[f.layout][f.pos][f.goal]) continue;
        seen[f.layout][f.pos][f.goal]=true;
        ++count;
        for (unsigned k=0;k<2;k++) {
            CHECK(m->beacon[k]!=f.pos && m->beacon[k]!=f.goal);
            CHECK(route(f,m->gate[k],-1)<0);
        }
        int moves=route(f,-1,-1);
        int direct=abs(f.pos/FW_SIDE-f.goal/FW_SIDE)+abs(f.pos%FW_SIDE-f.goal%FW_SIDE);
        CHECK(moves>=direct+4 && moves>=9 && moves<=13);
        int period=2*(m->count-1)*FW_LASER_MS/SLOT;
        for(int i=0;i<period;i++) {
            CHECK(route(f,-1,i)>0);
            ++timed;
        }
        if(moves<shortest) shortest=moves;
        if(moves>longest) longest=moves;
    }
    for(unsigned id=0;id<FW_MAPS;id++) {
        const fw_map_t *m=fw_map(id);
        CHECK(m->count>=3 && m->count<=FW_PATH_MAX && m->gate[0]!=m->gate[1]);
        CHECK(m->beacon[0]!=m->beacon[1]);
        for(unsigned k=0;k<2;k++) {
            unsigned matches=0;
            CHECK(fw_safe(id,m->beacon[k]) && fw_gate_at(id,m->gate[k])==k+1);
            for(unsigned other=0;other<FW_MAPS;other++) {
                const fw_map_t *o=fw_map(other);
                if (o->beacon[k]==m->beacon[k]) {
                    matches++;
                    CHECK(other==id || o->beacon[1-k]!=m->beacon[1-k]);
                }
            }
            CHECK(matches>=2);
        }
        for(unsigned i=0;i<m->sizes[0];i++) for(unsigned j=0;j<m->sizes[1];j++)
            CHECK(seen[id][m->ends[0][i]][m->ends[1][j]]);
        for(unsigned i=0;i<FW_CELLS;i++) for(unsigned j=0;j<FW_CELLS;j++)
            CHECK(seen[id][i][j]==seen[id][j][i] && fw_wall(id,i,j)==fw_wall(id,j,i));
        for(unsigned k=0;k<2u*(m->count-1u);k++) {
            unsigned now=k*FW_LASER_MS;
            unsigned cell=fw_laser_cell(id,now),next=fw_laser_next(id,now);
            CHECK(!fw_gate_at(id,cell) && !fw_safe(id,cell) && !fw_wall(id,cell,next));
            CHECK(cell==fw_laser_cell(id,now+FW_LASER_MS-1) && next==fw_laser_cell(id,now+FW_LASER_MS));
            fw_state_t f={.layout=(uint8_t)id,.pos=(uint8_t)next,.safe=m->ends[0][0]};
            unsigned dir=cell+1==next?FW_LEFT:next+1==cell?FW_RIGHT:cell<next?FW_UP:FW_DOWN;
            CHECK(fw_move(&f,dir,now)==FW_LASER && f.pos==f.safe);
            f.pos=(uint8_t)next;
            CHECK(fw_tick(&f,now+FW_LASER_MS-1,FW_LASER_MS-1,true)==FW_NONE);
            CHECK(fw_tick(&f,now+FW_LASER_MS,1,true)==FW_LASER && f.pos==f.safe);
            f.pos=(uint8_t)next;
            CHECK(fw_tick(&f,now+3*FW_LASER_MS,3*FW_LASER_MS,true)==FW_LASER && f.pos==f.safe);
        }
    }
    CHECK(count==302 && timed==4728);
    printf("%d maps, %d starts, both gates mandatory, %d-%d moves, %d safe timing cases\n",
           FW_MAPS,count,shortest,longest,timed);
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
    CHECK(fw_move(&f,FW_RIGHT,0)==FW_MOVED && f.pos==fw_map(f.layout)->gate[0]);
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
    CHECK(!sd_apply(&host.game,(sd_input_t){1,4,0,SD_MOVE,FW_RIGHT}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,5,0,SD_CHART,5}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,2,1,SD_GATE,FW_A}));
    CHECK(!sd_apply(&host.game,(sd_input_t){1,3,1,SD_CHART,7}));
    CHECK(sd_apply(&host.game,(sd_input_t){1,4,1,SD_CHART,1}));
    CHECK(s->note==SD_BAD_MAP && !fw_matched(&s->fw) && !s->strikes && !s->fw.gate);
    sd_packet_t wrong;
    sd_publish(&host,&wrong);
    CHECK(sd_receive(&remote,0,&wrong) && remote.game.state.fw.chart==1);
    CHECK(!sd_apply(&host.game,(sd_input_t){1,5,1,SD_CHART,5}));
    sd_step(&host.game,apart,FW_MISMATCH_MS);
    sd_command_t select;
    sd_pack_command((sd_input_t){1,6,1,SD_CHART,5},s->fw.epoch-1,&select);
    CHECK(!sd_handle_command(&host,1,&select));
    sd_pack_command((sd_input_t){1,6,1,SD_CHART,5},s->fw.epoch,&select);
    CHECK(sd_handle_command(&host,1,&select) && fw_matched(&s->fw));
    CHECK(!sd_handle_command(&host,1,&select));
    sd_command_t open,release;
    sd_pack_command((sd_input_t){1,7,1,SD_GATE,FW_A},s->fw.epoch,&open);
    sd_pack_command((sd_input_t){1,8,1,SD_GATE,FW_SHUT},s->fw.epoch,&release);
    CHECK(sd_handle_command(&host,1,&open));
    sd_step(&host.game,apart,100);
    CHECK(sd_handle_command(&host,1,&open) && s->fw.left_ms==2900);
    sd_packet_t state,bad;
    sd_publish(&host,&state);
    bad=state; bad.bytes[69]=3; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[67]=25; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[67]^=32; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[68]&=31; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[68]=(5<<5)|17; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[79]=13; CHECK(!sd_receive(&remote,0,&bad));
    bad=state; bad.bytes[71]=255; CHECK(!sd_receive(&remote,0,&bad));
    CHECK(sd_receive(&remote,0,&state));
    CHECK(remote.game.state.fw.gate==FW_A && remote.game.state.fw.left_ms==2900);
    CHECK(sd_handle_command(&host,1,&release));
    sd_step(&host.game,apart,FW_COOL_MS);
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    sd_pack_command((sd_input_t){1,9,1,SD_GATE,FW_A},s->fw.epoch,&open);
    CHECK(sd_handle_command(&host,1,&open));
    sd_step(&host.game,apart,FW_LEASE_MS);
    CHECK(!s->fw.gate && !sd_handle_command(&host,1,&open));
    sd_pack_command((sd_input_t){1,10,1,SD_GATE,FW_B},s->fw.epoch,&open);
    CHECK(sd_apply(&host.game,(sd_input_t){1,9,0,SD_BACK,0}));
    CHECK(sd_apply(&host.game,(sd_input_t){1,10,0,SD_OPEN,2}));
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    sd_pack_command((sd_input_t){1,11,1,SD_GATE,FW_B},s->fw.epoch,&open);
    sd_step(&host.game,(sd_pose_t){0},1000);
    sd_step(&host.game,apart,1000);
    CHECK(!sd_handle_command(&host,1,&open) && !s->fw.gate);
    CHECK(sd_apply(&host.game,(sd_input_t){1,12,1,SD_GATE,FW_B}));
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
