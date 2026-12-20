// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "app_game_sync.h"
#include "../../app_game/include/records.h"
#include <stddef.h>

/* A separate KG frame. Does not advance the input or snapshot watermarks. */
enum { SD_PROGRESS_TYPE=3, SD_PROGRESS_HEADER=18, SD_PROGRESS_BYTES=SD_PROGRESS_HEADER+sizeof(sd_save_t),
       SD_PROGRESS_RETRY_MS=40 };

typedef struct {
    uint64_t partner;
    uint32_t local_boot,peer_boot,session,round,last_tx,rx_seq;
    uint8_t stage,unanswered;
    bool sent,received,matched,reply;
} sd_exchange_t;

typedef struct {
    sd_book_t book;
    sd_exchange_t exchange;
    bool dirty; /* The owner clears this after queueing a complete local save. */
} sd_progress_t;

/* Single link owner. Observe the latest state before sending or accepting a save.
   The book belongs to the physical device, independent of its current role. */
void sd_progress_observe(sd_progress_t *p,const sd_state_t *s,const snap_link_t links[2],
                         unsigned side,bool online,uint32_t boot,uint32_t peer_boot);
/* Monotonic milliseconds. Returns the frame length or zero when idle. */
size_t sd_progress_send(sd_progress_t *p,uint8_t out[SD_PROGRESS_BYTES],uint32_t now);
/* Reject stale, foreign or malformed frames without modifying the book. */
bool sd_progress_receive(sd_progress_t *p,uint64_t src,uint32_t boot,uint32_t sequence,
                         const uint8_t *data,size_t length);
