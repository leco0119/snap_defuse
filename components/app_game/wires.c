// SPDX-License-Identifier: Apache-2.0
#include "include/wires.h"
#include "deal_rng.h"

sd_choice_t sd_evaluate(const uint8_t *w, unsigned n, bool odd)
{
    const sd_choice_t invalid = {SD_RULE_COUNT, 0};
    if (!w || n < 3 || n > 5) return invalid;
    unsigned red = 0, blue = 0, yellow = 0, black = 0;
    uint8_t last_red = 0, last_blue = 0;
    for (uint8_t i = 0; i < n; ++i) {
        switch (w[i]) {
            case SD_RED: ++red; last_red = i + 1; break;
            case SD_BLUE: ++blue; last_blue = i + 1; break;
            case SD_YELLOW: ++yellow; break;
            case SD_BLACK: ++black; break;
            case SD_WHITE: break;
            default: return invalid;
        }
    }
    if (n == 3) {
        if (!red) return (sd_choice_t){SD_THREE_NO_RED, 2};
        if (w[2] == SD_WHITE) return (sd_choice_t){SD_THREE_WHITE_END, 3};
        if (blue >= 2) return (sd_choice_t){SD_THREE_BLUES, last_blue};
        return (sd_choice_t){SD_THREE_OTHER, 3};
    }
    if (n == 5) {
        if (w[4] == SD_BLACK && odd) return (sd_choice_t){SD_FIVE_BLACK_ODD, 4};
        if (red == 1 && yellow >= 2) return (sd_choice_t){SD_FIVE_RED_YELLOWS, 1};
        if (!black) return (sd_choice_t){SD_FIVE_NO_BLACK, 2};
        return (sd_choice_t){SD_FIVE_OTHER, 1};
    }
    if (red >= 2 && odd) return (sd_choice_t){SD_FOUR_ODD_REDS, last_red};
    if (w[3] == SD_YELLOW && !red) return (sd_choice_t){SD_FOUR_YELLOW_END, 1};
    if (blue == 1) return (sd_choice_t){SD_FOUR_ONE_BLUE, 1};
    if (yellow >= 2) return (sd_choice_t){SD_FOUR_YELLOWS, 4};
    return (sd_choice_t){SD_FOUR_OTHER, 2};
}

sd_choice_t sd_choice(const sd_puzzle_t *p, unsigned module)
{
    if (!p || module < 1 || module > 3) return (sd_choice_t){SD_RULE_COUNT, 0};
    return sd_evaluate(p->wires[module - 1], module + 2, (p->serial[6] - '0') % 2 != 0);
}

uint32_t sd_next_seed(uint32_t seed)
{
    /* Full-period step, including the zero seed. */
    return seed * 1664525u + 1013904223u;
}

static void panel(uint32_t *stream, uint8_t *w, unsigned n, bool odd)
{
    /* Sample rules first, including rare ones. Skip the odd-only rule on even cases.
       A stride coprime to 5 visits every base-five arrangement exactly once. */
    unsigned first = n == 3 ? 0 : (n == 4 ? SD_FOUR_ODD_REDS : SD_FIVE_BLACK_ODD) + !odd;
    unsigned end = n == 3 ? SD_FOUR_ODD_REDS : n == 4 ? SD_FIVE_BLACK_ODD : SD_RULE_COUNT;
    unsigned target = first + draw(stream) % (end - first);
    unsigned total = n == 3 ? 125 : n == 4 ? 625 : 3125;
    unsigned start = draw(stream) % total;
    unsigned stride = 1 + draw(stream) % (total - 1);
    if (stride % 5 == 0) ++stride;
    for (unsigned i = 0; i < total; ++i) {
        unsigned value = (start + i * stride) % total;
        for (unsigned j = 0; j < n; ++j) {
            w[j] = (uint8_t)(value % SD_COLORS);
            value /= SD_COLORS;
        }
        if ((unsigned)sd_evaluate(w, n, odd).rule == target) return;
    }
}

sd_puzzle_t sd_deal(uint32_t seed)
{
    sd_puzzle_t p = {.serial = "S00-0A0"};
    p.serial[1] = (char)('0' + draw(&seed) % 10);
    p.serial[2] = (char)('0' + draw(&seed) % 10);
    p.serial[4] = (char)('0' + draw(&seed) % 10);
    p.serial[6] = (char)('0' + draw(&seed) % 10);
    p.batteries = (uint8_t)(1 + draw(&seed) % 4);
    p.frk = (draw(&seed) & 1u) != 0;
    bool odd = (p.serial[6] - '0') % 2 != 0;
    panel(&seed, p.wires[0], 3, odd);
    panel(&seed, p.wires[1], 4, odd);
    panel(&seed, p.wires[2], 5, odd);
    return p;
}
