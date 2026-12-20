// SPDX-License-Identifier: Apache-2.0
#include "wires.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed %d: %s\n",__LINE__,#x); exit(1); } } while(0)

/* Reference uses independent predicates and searches from the bottom. */
static void enumerate(void)
{
    unsigned hits[SD_RULE_COUNT] = {0}, total = 0;
    for (unsigned n = 3; n <= 5; ++n) {
        for (unsigned k = 0; k < (n == 3 ? 125u : n == 4 ? 625u : 3125u); ++k) {
            uint8_t w[5] = {0};
            unsigned counts[SD_COLORS] = {0}, digits = k;
            for (unsigned i = 0; i < n; ++i) {
                w[i] = (uint8_t)(digits % 5);
                ++counts[w[i]];
                digits /= 5;
            }
            for (unsigned odd = 0; odd <= 1; ++odd) {
                const unsigned r = counts[SD_RED], b = counts[SD_BLUE], y = counts[SD_YELLOW];
                const bool applicable[] = {
                    r == 0, w[2] == SD_WHITE, b > 1, true,
                    r > 1 && odd, w[3] == SD_YELLOW && r == 0, b == 1, y > 1, true,
                    w[4] == SD_BLACK && odd, r == 1 && y >= 2, counts[SD_BLACK] == 0, true
                };
                /* Negative values encode "last occurrence of color + 1". */
                const int choices[] = {2,3,-(SD_BLUE+1),3,-(SD_RED+1),1,1,4,2,4,1,2,1};
                unsigned rule = n == 3 ? 0 : n == 4 ? 4 : 9;
                while (!applicable[rule]) ++rule;
                int expected = choices[rule];
                if (expected < 0) {
                    int color = -1 - expected;
                    expected = (int)n;
                    while (expected && w[expected-1] != color) --expected;
                }
                sd_choice_t got = sd_evaluate(w,n,odd != 0);
                CHECK((unsigned)got.rule == rule && got.number == expected);
                CHECK(got.number && got.number <= n);
                ++hits[rule];
                ++total;
            }
        }
    }
    CHECK(total == 7750);
    for (unsigned i = 0; i < SD_RULE_COUNT; ++i) CHECK(hits[i]);
    uint8_t bad[] = {SD_BLACK,SD_BLUE,SD_COLORS,SD_RED};
    CHECK(!sd_evaluate(bad,3,true).number && !sd_evaluate(bad,6,false).number);
    puts("all 7750 color/parity cases passed, 13 first-match rules");
}

static void generation(void)
{
    unsigned hits[SD_RULE_COUNT] = {0};
    for (uint32_t seed = 0; seed < 10000; ++seed) {
        sd_puzzle_t p = sd_deal(seed), again = sd_deal(seed);
        CHECK(memcmp(p.wires,again.wires,sizeof p.wires) == 0);
        CHECK(!strcmp(p.serial,again.serial) && p.batteries == again.batteries && p.frk == again.frk);
        CHECK(strlen(p.serial)==7 && p.serial[6]>='0' && p.serial[6]<='9');
        CHECK(p.batteries >= 1 && p.batteries <= 4);
        for (unsigned m=1; m<=3; ++m) {
            sd_choice_t c = sd_choice(&p,m);
            CHECK(c.rule < SD_RULE_COUNT && c.number >= 1 && c.number <= m+2);
            ++hits[c.rule];
        }
    }
    for (unsigned i = 0; i < SD_RULE_COUNT; ++i) CHECK(hits[i] > 500);
    sd_puzzle_t example = sd_deal(1499);
    CHECK(!strcmp(example.serial,"S39-3A9") && !example.frk && example.batteries == 4);
    CHECK(sd_choice(&example,1).rule == SD_THREE_NO_RED && sd_choice(&example,1).number == 2);
    CHECK(sd_choice(&example,2).rule == SD_FOUR_ODD_REDS && sd_choice(&example,2).number == 3);
    CHECK(!sd_choice(&example,0).number && !sd_choice(&example,4).number);
    puts("10000 seeds reproduced, all rules exercised");
}

int main(void)
{
    enumerate();
    generation();
    return 0;
}
