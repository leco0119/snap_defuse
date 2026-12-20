// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

void sl_thumbnail(panel_t *p,int x,int y);
void sl_console(panel_t *p,const sd_view_t *v);
bool sl_gesture(sd_touch_t *t,const sd_state_t *s,bool field,bool press,bool release,int *op,uint8_t *value);
bool sl_same_view(const sd_state_t *a,const sd_state_t *b);
