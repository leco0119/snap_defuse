// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

void rune_thumbnail(panel_t *p,int x,int y);
void rune_field(panel_t *p,const sd_view_t *v);
void rune_manual(panel_t *p,const sd_touch_t *t);
void rune_review(panel_t *p,const sd_state_t *s);
/* Key index or column-major cell index. The gutters have no hit target. */
int rune_target(bool field,int x,int y);
