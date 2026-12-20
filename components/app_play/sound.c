// SPDX-License-Identifier: Apache-2.0
#include "sound.h"
#include <stdatomic.h>
#include "bsp/audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define TAG "game_audio"
enum { RATE=BSP_AUDIO_DEFAULT_SAMPLE_RATE, SAMPLES=240, VOLUME=46 };
typedef struct { uint16_t hz,ms; } note_t;
static const note_t scores[][5]={
    [FX_PAIR]   = {{554,58},{831,85}},
    [FX_READY]  = {{740,42},{988,48}},
    [FX_START]  = {{1175,64},{0,24},{588,125},{880,95}},
    [FX_OPEN]   = {{740,24}},
    [FX_SOLVE]  = {{1500,16},{960,38},{1320,67}},
    [FX_STRIKE] = {{174,115},{0,45},{147,165}},
    [FX_VENT]   = {{1500,16},{880,52},{1175,60},{1568,105}},
    [FX_WIN]    = {{659,90},{831,90},{988,90},{1319,240}},
    [FX_FAIL]   = {{330,130},{247,130},{165,280}},
    [FX_TICK]   = {{884,34}},
};
static struct {
    QueueHandle_t queue;
    atomic_uint level;
    esp_codec_dev_handle_t out;
    int16_t pcm[SAMPLES*2];
} audio;

/* Original two-channel triangle tones with a short attack and release. */
static int play_note(note_t note)
{
    uint32_t phase=0, total=note.ms*(RATE/1000);
    uint32_t step=(uint32_t)(((uint64_t)note.hz<<32)/RATE);
    for (uint32_t offset=0;offset<total;) {
        unsigned count=total-offset>SAMPLES?SAMPLES:total-offset;
        int level=(int)atomic_load(&audio.level);
        for (unsigned i=0;i<count;i++) {
            int t=(int)(phase>>16);
            int v=(t>=32768?65535-t:t)-16384;
            unsigned envelope=offset+i;
            if (total-offset-i<envelope) envelope=total-offset-i;
            if (envelope>192) envelope=192;
            int16_t sample=note.hz?(int16_t)(v*(int)envelope*level/768):0;
            audio.pcm[2*i]=audio.pcm[2*i+1]=sample;
            phase+=step;
        }
        int rc=esp_codec_dev_write(audio.out,audio.pcm,(int)(4*count));
        if (rc!=ESP_CODEC_DEV_OK) return rc;
        offset+=count;
    }
    return ESP_CODEC_DEV_OK;
}

static void player(void *arg)
{
    (void)arg;
    game_fx_t fx;
    for (;;) {
        if (xQueueReceive(audio.queue,&fx,portMAX_DELAY)!=pdTRUE) continue;
        int rc=0;
        for (unsigned i=0;i<5 && scores[fx][i].ms;i++) {
            rc=play_note(scores[fx][i]);
            if (rc!=ESP_CODEC_DEV_OK) break;
        }
        if (rc!=ESP_CODEC_DEV_OK) ESP_LOGE(TAG,"SDAUDIO fx=%u err=%d",(unsigned)fx,rc);
        else if (fx!=FX_TICK) ESP_LOGI(TAG,"SDAUDIO fx=%u ok",(unsigned)fx);
    }
}

esp_err_t sound_init(void)
{
    atomic_init(&audio.level,3);
    audio.out=bsp_audio_codec_speaker_init();
    if (!audio.out) return ESP_ERR_NOT_FOUND;
    esp_codec_dev_sample_info_t fmt={
        .sample_rate=RATE,.bits_per_sample=16,.channel=2,.channel_mask=0};
    if (esp_codec_dev_open(audio.out,&fmt)!=ESP_CODEC_DEV_OK) return ESP_FAIL;
    if (esp_codec_dev_set_out_vol(audio.out,VOLUME)!=ESP_CODEC_DEV_OK) {
        esp_codec_dev_close(audio.out);
        return ESP_FAIL;
    }
    audio.queue=xQueueCreate(6,sizeof(game_fx_t));
    if (!audio.queue || xTaskCreate(player,"game_sfx",4096,NULL,4,NULL)!=pdPASS) {
        if (audio.queue) vQueueDelete(audio.queue);
        audio.queue=NULL;
        esp_codec_dev_close(audio.out);
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG,"SDAUDIO speaker=%uHz stereo vol=%u",RATE,VOLUME);
    return ESP_OK;
}

void sound_level(unsigned level)
{
    if (level<=3) atomic_store(&audio.level,level);
}

void sound_push(game_fx_t fx)
{
    if (!atomic_load(&audio.level)) return;
    if (audio.queue && fx>FX_NONE && fx<=FX_TICK && xQueueSend(audio.queue,&fx,0)!=pdTRUE)
        ESP_LOGW(TAG,"SDAUDIO busy fx=%u",(unsigned)fx);
}
