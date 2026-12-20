// SPDX-License-Identifier: Apache-2.0
#include "game_display.h"
#include "app_display.h"
#include "bsp/esp_mosaico.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_iris.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

#define TAG "game_lcd"
enum { W=480, H=480, LINES=8, BYTES=2*W*H };
static struct {
    esp_gsp_esp_lcd_config_t config;
    uint16_t *front, *draw, *dma;
    uint8_t *capture;
    SemaphoreHandle_t ready, lock;
    bool presented;
} lcd;

/* Iris reads a frozen, little-endian copy of the last completed LCD frame. */
static esp_err_t begin(const esp_iris_media_desc_t *request, esp_iris_media_desc_t *actual,
                       uint32_t *size, void *ctx)
{
    (void)request;
    (void)ctx;
    if (!actual || !size || lcd.capture) return ESP_ERR_INVALID_STATE;
    uint8_t *copy=heap_caps_malloc(BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!copy) return ESP_ERR_NO_MEM;
    if (xSemaphoreTake(lcd.lock,pdMS_TO_TICKS(150))!=pdTRUE) {
        free(copy);
        return ESP_ERR_TIMEOUT;
    }
    memcpy(copy,lcd.front,BYTES);
    xSemaphoreGive(lcd.lock);
    lcd.capture=copy;
    *actual=(esp_iris_media_desc_t){.width=W,.height=H,.stride=2*W,.format=ESP_IRIS_PIXEL_FORMAT_RGB565};
    *size=BYTES;
    return ESP_OK;
}

static esp_err_t read_image(uint32_t pos, uint8_t *out, size_t cap, size_t *used, void *ctx)
{
    (void)ctx;
    if (!lcd.capture || !out || !used || !cap || pos>=BYTES) return ESP_ERR_INVALID_ARG;
    *used=cap<BYTES-pos?cap:BYTES-pos;
    memcpy(out,lcd.capture+pos,*used);
    return ESP_OK;
}

static void end(void *ctx)
{
    (void)ctx;
    free(lcd.capture);
    lcd.capture=NULL;
}

static bool IRAM_ATTR finished(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *ev,
                               void *ctx)
{
    (void)io;
    (void)ev;
    BaseType_t wake=pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx,&wake);
    return wake==pdTRUE;
}

esp_err_t game_display_start(void)
{
    ESP_RETURN_ON_ERROR(app_display_init(&lcd.config),TAG,"CO5300");
    if (!lcd.config.touch) return ESP_ERR_NOT_FOUND;
    lcd.ready=xSemaphoreCreateBinary();
    lcd.lock=xSemaphoreCreateMutex();
    lcd.front=heap_caps_calloc(1,BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    lcd.draw=heap_caps_malloc(BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    lcd.dma=heap_caps_malloc(2*W*LINES*sizeof *lcd.dma,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
    esp_err_t err=ESP_ERR_NO_MEM;
    if (lcd.ready && lcd.lock && lcd.front && lcd.draw && lcd.dma) {
        const esp_lcd_panel_io_callbacks_t callbacks={.on_color_trans_done=finished};
        err=esp_lcd_panel_io_register_event_callbacks(bsp_display_get_panel_io(),&callbacks,lcd.ready);
        if (err==ESP_OK) {
            const esp_iris_screen_backend_t screen={
                .begin=begin,.read=read_image,.end=end,.user_ctx=&lcd};
            ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_screen_register(&screen));
            return ESP_OK;
        }
    }
    if (lcd.ready) vSemaphoreDelete(lcd.ready);
    if (lcd.lock) vSemaphoreDelete(lcd.lock);
    free(lcd.front); free(lcd.draw); free(lcd.dma);
    return err;
}

esp_err_t game_display_touch(int *x, int *y, bool *down)
{
    esp_lcd_touch_point_data_t pt={0};
    uint8_t count=0;
    esp_err_t err=esp_lcd_touch_read_data(lcd.config.touch);
    if (err!=ESP_OK) return err;
    err=esp_lcd_touch_get_data(lcd.config.touch,&pt,&count,1);
    if (err!=ESP_OK) return err;
    if (count && (pt.x>=W || pt.y>=H)) return ESP_ERR_INVALID_RESPONSE;
    if (count) { *x=pt.x; *y=pt.y; }
    *down=count!=0;
    return ESP_OK;
}

uint16_t *game_display_exchange(uint16_t *frame)
{
    uint16_t *spare=lcd.draw;
    lcd.draw=frame;
    return spare;
}

static bool wait_for_strip(void)
{
    return xSemaphoreTake(lcd.ready,pdMS_TO_TICKS(500))==pdTRUE;
}

esp_err_t game_display_present_area(int x,int y,int w,int h)
{
    if (x<0 || y<0 || w<=0 || h<=0 || x>W-w || y>H-h || (x|w)%4)
        return ESP_ERR_INVALID_ARG;
    const bool full=w==W && h==H;
    if (!lcd.presented && !full) return ESP_ERR_INVALID_STATE;
    /* Only a fully redrawn frame may swap the two pointers. For a partial
       repaint, draw contains valid pixels exclusively inside this rectangle. */
    /* Fill the other DMA strip during the previous transfer. Keep just
       one transaction outstanding for the panel's binary completion IRQ. */
    bool pending=false;
    int bank=0;
    for (int top=y;top<y+h;top+=LINES) {
        int n=y+h-top<LINES?y+h-top:LINES;
        const uint16_t *src=lcd.draw+top*W+x;
        if (full && lcd.presented && !memcmp(src,lcd.front+top*W,n*W*sizeof *src))
            continue;
        uint16_t *dma=lcd.dma+bank*LINES*W;
        for (int i=0;i<n;i++) {
            for (int j=0;j<w;j++) dma[i*w+j]=__builtin_bswap16(src[i*W+j]);
        }
        if (pending && !wait_for_strip()) return ESP_ERR_TIMEOUT;
        esp_err_t err=esp_lcd_panel_draw_bitmap(lcd.config.display.hw.panel,x,top,x+w,top+n,dma);
        if (err!=ESP_OK) return err;
        pending=true;
        bank^=1;
    }
    if (pending && !wait_for_strip()) return ESP_ERR_TIMEOUT;
    xSemaphoreTake(lcd.lock,portMAX_DELAY);
    if (full) {
        uint16_t *prev=lcd.front;
        lcd.front=lcd.draw;
        lcd.draw=prev;
    } else {
        for (int i=y;i<y+h;i++)
            memcpy(lcd.front+i*W+x,lcd.draw+i*W+x,w*sizeof *lcd.draw);
    }
    xSemaphoreGive(lcd.lock);
    if (!lcd.presented) {
        lcd.presented=true;
        return bsp_display_brightness_set(75);
    }
    return ESP_OK;
}

esp_err_t game_display_present(void)
{
    return game_display_present_area(0,0,W,H);
}
