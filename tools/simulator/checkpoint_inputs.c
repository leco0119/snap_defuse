// SPDX-License-Identifier: Apache-2.0
/* Standalone fixture generator. This never links into the game or writes
   simulator state. The Python driver enters each answer through player controls. */
#include "app_game.h"
#include <inttypes.h>
#include <stdio.h>

static void print_firewall(uint32_t seed)
{
    fw_state_t f = fw_deal(seed);
    const fw_map_t *m = fw_map(f.layout);
    printf("\"layout\":%u,\"gates\":[%u,%u],\"patrol\":[", f.layout, m->gate[0], m->gate[1]);
    for (unsigned i = 0; i < m->count; ++i) printf("%s%u", i ? "," : "", m->path[i]);
    printf("],\"period\":%u,\"edges\":[", FW_LASER_MS);
    unsigned count = 0;
    for (unsigned a = 0; a < FW_CELLS; ++a) {
        for (unsigned b = a + 1; b < FW_CELLS; ++b) {
            if (!fw_wall(f.layout, a, b)) printf("%s[%u,%u]", count++ ? "," : "", a, b);
        }
    }
    printf("]");
}

static void inputs(unsigned mission, uint32_t seed)
{
    sd_puzzle_t p = sd_mission_puzzle(seed, mission);
    tp_deal_t q = tp_deal(seed);
    rune_deal_t r = rune_deal(seed);
    sl_deal_t s = sl_deal(seed);
    unsigned deck = sd_layout(mission, seed);
    printf("{\"seed\":%" PRIu32 ",\"cards\":[", seed);
    for (int i = 1; i <= 4; ++i) printf("%s%d", i > 1 ? "," : "", sd_module(deck, i));
    printf("],\"wires\":[");
    for (int i = 1; i <= 3; ++i) printf("%s%u", i > 1 ? "," : "", sd_choice(&p, i).number);
    printf("],\"runes\":[%u,%u,%u,%u],", r.order[0], r.order[1], r.order[2], r.order[3]);
    printf("\"button\":%u,\"band\":%u,", tp_tap(q, p.batteries) ? 0 : q.strip + 1, tp_band(q.pattern, &p));
    bool vert = s.start_x == 50;
    unsigned goal = vert ? s.goal.left + s.goal.right : s.goal.top + s.goal.bottom;
    bool near_zero = vert ? s.hazard[0].left == 0 : s.hazard[0].top == 0;
    printf("\"lock\":[%u,%u],\"contact\":[%u,%u],\"reverse\":%u,",
           near_zero ? 85u : 15u, goal / 2, sd_vent_deal(seed, 0).field_edge,
           sd_vent_deal(seed, 1).field_edge, p.batteries & 1u);
    print_firewall(seed);
    puts("}");
}

int main(void)
{
    unsigned mission;
    uint32_t seed;
    while (scanf("%u %" SCNu32, &mission, &seed) == 2) {
        if (mission != SD_CRISIS && mission != SD_CRITICAL) return 1;
        inputs(mission, seed);
    }
    return ferror(stdin) || ferror(stdout);
}
