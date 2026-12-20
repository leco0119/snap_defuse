// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"
void ops_shortcuts(panel_t *p,const sd_view_t *v);
void ops_draw(panel_t *p,const sd_view_t *v);
int ops_tap(sd_touch_t *t,const sd_state_t *s,bool field,int x,int y,uint8_t *value);
