// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>

/* Each kind of puzzle starts with its own copy of the round seed. */
static inline uint32_t draw(uint32_t *stream)
{
    uint32_t x = (*stream += 0x9e3779b9u);
    x = (x ^ (x >> 16)) * 0x7feb352du;
    x = (x ^ (x >> 15)) * 0x846ca68bu;
    return x ^ (x >> 16);
}
