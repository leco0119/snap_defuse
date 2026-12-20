// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "pair.h"

/* The interactive launcher provides a private file. Headless runs default to RAM. */
bool score_file_demo(void);
void score_file_restore(pair_t *p);
void score_file_save(const pair_t *p);
