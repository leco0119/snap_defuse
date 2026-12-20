// SPDX-License-Identifier: Apache-2.0
#include "include/firewall.h"
#include "deal_rng.h"

/* Row masks mark blocked right and bottom edges. Each board has two
   outer regions separated by both doors. The patrol follows open edges
   between the doors. Endpoints, doors, patrols and beacons are disjoint. */
static const fw_map_t atlas[FW_MAPS]={
    /* Vertical sweep */
    { .gate={6,17}, .beacon={9,16}, .count=3, .path={10,15,20},
      .right={0,12,2,0,2}, .below={3,30,4,6,0}, .sizes={5,5},
      .ends={{0,2,3,4,8},{13,14,19,23,24}} },
    /* Dogleg */
    { .gate={9,12}, .beacon={1,19}, .count=4, .path={17,18,23,24},
      .right={3,12,8,3,5}, .below={12,5,4,20,0}, .sizes={2,9},
      .ends={{2,3},{0,5,6,10,15,16,20,21,22}} },
    /* Corner */
    { .gate={12,15}, .beacon={10,19}, .count=3, .path={16,21,22},
      .right={10,3,6,7,4}, .below={0,0,2,16,0}, .sizes={7,5},
      .ends={{2,3,4,8,9,14,18},{0,1,5,6,11}} },
    /* Hairpin */
    { .gate={3,18}, .beacon={10,16}, .count=4, .path={8,9,14,13},
      .right={0,4,4,1,2}, .below={12,13,14,25,0}, .sizes={6,4},
      .ends={{0,1,5,6,7,11},{20,21,22,24}} },
    /* Straight crossing */
    { .gate={17,6}, .beacon={1,22}, .count=3, .path={12,13,14},
      .right={0,3,0,0,2}, .below={0,29,23,5,0}, .sizes={8,3},
      .ends={{0,2,3,4,5,7,8,9},{15,20,21}} },
    /* Switchback */
    { .gate={5,8}, .beacon={9,22}, .count=5, .path={7,2,1,6,11},
      .right={8,13,7,12,5}, .below={0,4,18,0,0}, .sizes={5,5},
      .ends={{15,16,17,20,21},{4,14,18,23,24}} },
};

const fw_map_t *fw_map(unsigned layout)
{
    return &atlas[layout<FW_MAPS?layout:0];
}

static unsigned choice(uint32_t seed,unsigned count)
{
    uint32_t n;
    do { n=draw(&seed); } while (n>=UINT32_MAX-UINT32_MAX%count);
    return n%count;
}

fw_state_t fw_deal(uint32_t seed)
{
    /* Independent streams keep the layout independent of route direction. */
    unsigned layout=choice(seed^0x57415953u,FW_MAPS); /* WAYS */
    const fw_map_t *m=fw_map(layout);
    unsigned pairs=m->sizes[0]*m->sizes[1];
    unsigned n=choice(seed,2*pairs);
    unsigned side=n>=pairs;
    n%=pairs;
    uint8_t start=m->ends[side][n/m->sizes[1-side]];
    uint8_t goal=m->ends[1-side][n%m->sizes[1-side]];
    return (fw_state_t){.layout=(uint8_t)layout,.pos=start,.safe=start,.goal=goal};
}

bool fw_matched(const fw_state_t *f)
{
    return f->layout<FW_MAPS && f->chart==f->layout+1;
}

bool fw_wall(unsigned layout,unsigned a,unsigned b)
{
    if (a>=FW_CELLS || b>=FW_CELLS) return true;
    const fw_map_t *m=fw_map(layout);
    unsigned first=a<b?a:b,last=a<b?b:a;
    unsigned row=first/FW_SIDE,col=first%FW_SIDE;
    if (last==first+1 && col+1<FW_SIDE) return (m->right[row]&(1u<<col))!=0;
    if (last==first+FW_SIDE) return (m->below[row]&(1u<<col))!=0;
    return true;
}

unsigned fw_gate_at(unsigned layout,unsigned cell)
{
    const fw_map_t *m=fw_map(layout);
    return cell==m->gate[0]?FW_A:cell==m->gate[1]?FW_B:FW_SHUT;
}

bool fw_safe(unsigned layout,unsigned cell)
{
    if (cell>=FW_CELLS || fw_gate_at(layout,cell)) return false;
    const fw_map_t *m=fw_map(layout);
    for (unsigned i=0;i<m->count;i++) if (cell==m->path[i]) return false;
    return true;
}

/* Ping-pong without duplicate endpoint frames. Drawing, hit testing
   and rollback all use this same time base, including at turns. */
static unsigned at_step(const fw_map_t *m,unsigned step)
{
    unsigned period=2u*(m->count-1u);
    unsigned k=step%period;
    return m->path[k<m->count?k:period-k];
}

unsigned fw_laser_cell(unsigned layout,uint32_t elapsed)
{
    return at_step(fw_map(layout),elapsed/FW_LASER_MS);
}

unsigned fw_laser_next(unsigned layout,uint32_t elapsed)
{
    return at_step(fw_map(layout),elapsed/FW_LASER_MS+1u);
}

fw_event_t fw_move(fw_state_t *f, unsigned direction, uint32_t elapsed)
{
    static const int delta[] = {-FW_SIDE, 1, FW_SIDE, -1};
    if (direction > FW_LEFT) return FW_NONE;
    int to = f->pos + delta[direction];
    if (to < 0 || to >= FW_CELLS ||
        ((direction == FW_LEFT || direction == FW_RIGHT) && to / FW_SIDE != f->pos / FW_SIDE))
        return FW_NONE;
    if (fw_wall(f->layout,f->pos, (unsigned)to)) return FW_WALL;
    unsigned gate=fw_gate_at(f->layout,(unsigned)to);
    if (gate && f->gate!=gate) return gate==FW_A?FW_LOCKED_A:FW_LOCKED_B;
    if ((unsigned)to == fw_laser_cell(f->layout,elapsed)) {
        f->pos = f->safe;
        return FW_LASER;
    }
    f->pos = (uint8_t)to;
    if (fw_safe(f->layout,f->pos)) f->safe = f->pos;
    return f->pos == f->goal ? FW_GOAL : FW_MOVED;
}

fw_event_t fw_close(fw_state_t *f)
{
    if (!f->gate) return FW_NONE;
    unsigned cell = fw_map(f->layout)->gate[f->gate-1];
    f->cool_ms[f->gate - 1] = FW_COOL_MS;
    f->gate = FW_SHUT;
    f->left_ms = 0;
    if (f->pos != cell) return FW_NONE;
    f->pos = f->safe;
    return FW_BOUNCE;
}

void fw_leave(fw_state_t *f)
{
    fw_close(f);
    f->pos = f->safe;
    ++f->epoch;
}

fw_event_t fw_tick(fw_state_t *f, uint32_t elapsed, uint32_t dt, bool active)
{
    for (unsigned i = 0; i < 2; ++i)
        f->cool_ms[i] = dt >= f->cool_ms[i] ? 0 : (uint16_t)(f->cool_ms[i] - dt);
    if (!active) return FW_NONE;
    fw_event_t event = FW_NONE;
    if (f->gate) {
        if (dt >= f->left_ms) event = fw_close(f);
        else f->left_ms -= (uint16_t)dt;
    }
    if (!fw_safe(f->layout,f->pos) && !fw_gate_at(f->layout,f->pos)) {
        uint32_t step = (elapsed - dt) / FW_LASER_MS;
        while (step < elapsed / FW_LASER_MS) {
            if (f->pos == at_step(fw_map(f->layout),++step)) {
                f->pos = f->safe;
                return FW_LASER;
            }
        }
    }
    return event;
}
