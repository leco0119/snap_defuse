// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

uint32_t vent_ms(const sd_view_t *v);
void vent(panel_t *p,const sd_view_t *v);
void vent_review(panel_t *p,const sd_state_t *s);
