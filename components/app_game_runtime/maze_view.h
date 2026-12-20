// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

void mz_thumbnail(panel_t *p,int x,int y);
void mz_base(panel_t *p,const mz_state_t *m);
void mz_console(panel_t *p,const sd_view_t *v);
void mz_manual(panel_t *p,bool retry);
void mz_review(panel_t *p,const mz_state_t *m);
