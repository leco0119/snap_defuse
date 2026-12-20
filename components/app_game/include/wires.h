// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { SD_RED, SD_BLUE, SD_YELLOW, SD_WHITE, SD_BLACK, SD_COLORS } sd_wire_color_t;

/* The declaration order is also the reading order on the wire manual pages. */
typedef enum {
    SD_THREE_NO_RED, SD_THREE_WHITE_END, SD_THREE_BLUES, SD_THREE_OTHER,
    SD_FOUR_ODD_REDS, SD_FOUR_YELLOW_END, SD_FOUR_ONE_BLUE, SD_FOUR_YELLOWS,
    SD_FOUR_OTHER,
    SD_FIVE_BLACK_ODD, SD_FIVE_RED_YELLOWS, SD_FIVE_NO_BLACK, SD_FIVE_OTHER, SD_RULE_COUNT
} sd_rule_t;

typedef struct {
    uint8_t wires[3][5];                 /* Rows top to bottom, three through five. */
    char serial[8];                      /* Snn-nAn, last character always a digit. */
    uint8_t batteries;
    bool frk;
} sd_puzzle_t;

typedef struct {
    sd_rule_t rule;
    uint8_t number;                      /* One-based row, zero if invalid. */
} sd_choice_t;

sd_puzzle_t sd_deal(uint32_t seed);
sd_choice_t sd_evaluate(const uint8_t *wires, unsigned count, bool odd);
sd_choice_t sd_choice(const sd_puzzle_t *puzzle, unsigned module);
uint32_t sd_next_seed(uint32_t seed);
