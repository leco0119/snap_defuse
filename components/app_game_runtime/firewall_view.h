// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "paint.h"

unsigned fw_cell_at(bool field,int x,int y);
/* One-based chart number, zero outside the six cards. */
unsigned fw_chart_at(int x,int y);
unsigned fw_button_at(int x,int y);
void fw_thumbnail(panel_t *p,int x,int y);
void fw_field(panel_t *p,const sd_view_t *v);
void fw_blueprint(panel_t *p,const sd_view_t *v);
bool fw_same_view(const sd_view_t *v,const sd_view_t *old);
