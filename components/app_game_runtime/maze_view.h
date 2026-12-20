// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

void mz_thumbnail(panel_t *p,int x,int y);
const char *mz_title(unsigned map);
void mz_selection(panel_t *p,unsigned map);
void mz_base(panel_t *p,const mz_state_t *m);
void mz_console(panel_t *p,const sd_view_t *v);
void mz_manual(panel_t *p,bool retry,unsigned map);
void mz_review(panel_t *p,const mz_state_t *m);
