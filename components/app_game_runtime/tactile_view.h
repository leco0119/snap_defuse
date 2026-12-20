// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

void tp_thumbnail(panel_t *p,int x,int y,bool resonator);
void tp_field(panel_t *p,const sd_view_t *v);
void tp_manual(panel_t *p,const sd_view_t *v);
void tp_review(panel_t *p,const sd_state_t *s,unsigned module);
bool tp_gesture(sd_touch_t *t,const sd_state_t *s,bool agent,bool press,bool release,int *op,uint8_t *value);
