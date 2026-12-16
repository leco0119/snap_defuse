// SPDX-License-Identifier: Apache-2.0
#include "include/wires.h"

sd_choice_t sd_evaluate(const uint8_t *w, unsigned n, bool odd)
{
    const sd_choice_t invalid = {SD_RULE_COUNT, 0};
    if (!w || (n != 3 && n != 4)) return invalid;
    unsigned red = 0, blue = 0, yellow = 0;
    uint8_t last_red = 0, last_blue = 0;
    for (uint8_t i = 0; i < n; ++i) {
        switch (w[i]) {
            case SD_RED: ++red; last_red = i + 1; break;
            case SD_BLUE: ++blue; last_blue = i + 1; break;
            case SD_YELLOW: ++yellow; break;
            case SD_WHITE: case SD_BLACK: break;
            default: return invalid;
        }
    }
    if (n == 3) {
        if (!red) return (sd_choice_t){SD_THREE_NO_RED, 2};
        if (w[2] == SD_WHITE) return (sd_choice_t){SD_THREE_WHITE_END, 3};
        if (blue >= 2) return (sd_choice_t){SD_THREE_BLUES, last_blue};
        return (sd_choice_t){SD_THREE_OTHER, 3};
    }
    if (red >= 2 && odd) return (sd_choice_t){SD_FOUR_ODD_REDS, last_red};
    if (w[3] == SD_YELLOW && !red) return (sd_choice_t){SD_FOUR_YELLOW_END, 1};
    if (blue == 1) return (sd_choice_t){SD_FOUR_ONE_BLUE, 1};
    if (yellow >= 2) return (sd_choice_t){SD_FOUR_YELLOWS, 4};
    return (sd_choice_t){SD_FOUR_OTHER, 2};
}

sd_choice_t sd_choice(const sd_puzzle_t *p, unsigned module)
{
    if (!p || module < 1 || module > 2) return (sd_choice_t){SD_RULE_COUNT, 0};
    return sd_evaluate(p->wires[module - 1], module + 2, (p->serial[6] - '0') % 2 != 0);
}

uint32_t sd_next_seed(uint32_t seed)
{
    /* Full-period step, including the zero seed. */
    return seed * 1664525u + 1013904223u;
}

static uint32_t draw(uint32_t *stream)
{
    uint32_t x = (*stream += 0x9e3779b9u);
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}

static void panel(uint32_t *stream, uint8_t *w, unsigned n, bool odd)
{
    /* Sample rules first, including rare ones. Skip the odd-only rule on even cases.
       A stride coprime to 5 visits every base-five arrangement exactly once. */
    unsigned first = n == 3 ? 0 : SD_FOUR_ODD_REDS + !odd;
    unsigned end = n == 3 ? SD_FOUR_ODD_REDS : SD_RULE_COUNT;
    unsigned target = first + draw(stream) % (end - first);
    unsigned total = n == 3 ? 125 : 625;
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
    return p;
}
