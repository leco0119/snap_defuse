// SPDX-License-Identifier: Apache-2.0
#include "score_store.h"
#include "esp_log.h"
#include "freertos/task.h"
#include "nvs.h"

#define TAG "snap_scores"
#define SCORE_SPACE "snap_defuse"
#define SCORE_KEY "scores_v1"
#define PREF_KEY "options_v1"
typedef struct { sd_save_t scores; uint8_t options; } saved_t;

static esp_err_t restore(sd_profile_t *local,uint8_t *options)
{
    nvs_handle_t nvs;
    esp_err_t err=nvs_open(SCORE_SPACE,NVS_READONLY,&nvs);
    if (err!=ESP_OK) return err;
    sd_save_t blob;
    size_t size=sizeof blob;
    uint8_t value=0;
    if (nvs_get_u8(nvs,PREF_KEY,&value)==ESP_OK && value<=SD_OPTIONS) *options=value;
    err=nvs_get_blob(nvs,SCORE_KEY,&blob,&size);
    nvs_close(nvs);
    if (err==ESP_OK && (size!=sizeof blob || !sd_decode(local,&blob)))
        return ESP_ERR_INVALID_CRC;
    return err;
}

static esp_err_t commit(const saved_t *blob)
{
    nvs_handle_t nvs;
    esp_err_t err=nvs_open(SCORE_SPACE,NVS_READWRITE,&nvs);
    if (err!=ESP_OK) return err;
    err=nvs_set_blob(nvs,SCORE_KEY,&blob->scores,sizeof blob->scores);
    if (err==ESP_OK) err=nvs_set_u8(nvs,PREF_KEY,blob->options);
    if (err==ESP_OK) err=nvs_commit(nvs);
    nvs_close(nvs);
    return err;
}

static void writer(void *arg)
{
    QueueHandle_t queue=arg;
    saved_t blob;
    for (;;) {
        if (xQueueReceive(queue,&blob,portMAX_DELAY)!=pdTRUE) continue;
        esp_err_t err=commit(&blob);
        if (err!=ESP_OK) ESP_LOGW(TAG,"SDSAVE commit=%s",esp_err_to_name(err));
        else ESP_LOGI(TAG,"SDSAVE committed");
    }
}

QueueHandle_t score_store_start(sd_profile_t *local,uint8_t *options)
{
    esp_err_t err=restore(local,options);
    if (err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGW(TAG,"SDSAVE read=%s keeping existing data",esp_err_to_name(err));
        return NULL;
    }
    QueueHandle_t q=xQueueCreate(1,sizeof(saved_t));
    if (q && xTaskCreate(writer,"game_scores",4096,q,2,NULL)!=pdPASS) {
        vQueueDelete(q);
        q=NULL;
    }
    if (!q) ESP_LOGW(TAG,"SDSAVE memory only");
    return q;
}

void score_store_submit(QueueHandle_t queue,const sd_profile_t *local,uint8_t options)
{
    if (!queue) return;
    saved_t blob={.options=options};
    sd_encode(local,&blob.scores);
    /* Each snapshot includes all earlier improvements. */
    if (xQueueOverwrite(queue,&blob)!=pdPASS) ESP_LOGW(TAG,"SDSAVE queue failed");
}
