// SPDX-License-Identifier: Apache-2.0
#include "app_play.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "iris_ota_support.h"
#include "nvs_flash.h"

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    iris_ota_support_start();
    esp_err_t err=app_play_start();
    if (err!=ESP_OK)
        ESP_LOGE("snap_defuse","M3 startup failed: %s. Iris remains available.",esp_err_to_name(err));
}
