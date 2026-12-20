// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "records.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

/* Called once before starting the link. A missing queue leaves RAM scores usable. */
QueueHandle_t score_store_start(sd_profile_t *local,uint8_t *options);
void score_store_submit(QueueHandle_t queue,const sd_profile_t *local,uint8_t options);
