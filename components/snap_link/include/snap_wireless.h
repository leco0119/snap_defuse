// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "snap_link.h"

enum { SW_DELAY=3000, SW_HOLD=1500, SW_WINDOW=12000, SW_SCAN=400, SW_INTERVAL=100, SW_BYTES=12 };
typedef struct {
    snap_link_t link; /* Separate from the magnetometer and the physical contact count. */
    uint32_t since, start, request, token, remote, best_since, heard, sent, paired;
    uint64_t candidate;
    int8_t peak;
    bool pressing, down, chose;
} snap_wireless_t;

void sw_init(snap_wireless_t *w,uint64_t id,uint32_t now);
void sw_touch(snap_wireless_t *w,bool down,int x,int y,uint32_t now);
/* 0 hidden, 1 available, 2..1500 progress, 1501 waiting for a partner. */
unsigned sw_progress(const snap_wireless_t *w,uint32_t now);
bool sw_send(snap_wireless_t *w,uint32_t now,uint32_t boot,uint64_t *target,uint8_t data[SW_BYTES]);
bool sw_receive(snap_wireless_t *w,uint32_t now,uint64_t source,uint64_t target,
                int8_t rssi,const uint8_t *data,size_t length);
