/*
 * ESP32 Wi-Fi access-point Markdown Editor — entry point (SPEC Annex B).
 *
 * Brings up persistent storage, a Wi-Fi SoftAP (WPA2 by default) with its
 * built-in DHCP server, a captive-portal DNS responder, and the HTTP server
 * (reused near-verbatim from the RP2040 variant on lwIP's raw TCP API).
 *
 * Unlike the RP2040 firmware there is no super-loop: ESP-IDF/FreeRTOS owns
 * scheduling. The HTTP server runs on the lwIP tcpip thread; the DNS responder
 * and the status LED each run in their own task.
 */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_err.h"

#include "app_config.h"
#include "fs/docstore.h"
#include "wifi_ap.h"
#include "dns_server.h"
#include "http/http_server.h"

#if MD_STATUS_LED_ENABLE
#include "driver/gpio.h"
#endif

static const char *TAG = "main";

#if MD_STATUS_LED_ENABLE
/* Status LED (SPEC FR-11): fast blink when no client is associated, slow blink
 * once a client connects — mirrors the RP2040 not-mounted/mounted semantics. */
static void led_task(void *arg) {
  (void) arg;
  gpio_reset_pin(MD_STATUS_LED_GPIO);
  gpio_set_direction(MD_STATUS_LED_GPIO, GPIO_MODE_OUTPUT);
  int state = 0;
  for (;;) {
    int interval = (wifi_ap_sta_count() > 0) ? 1000 : 250;
    state = !state;
    int level = MD_STATUS_LED_ACTIVE_LOW ? !state : state;
    gpio_set_level(MD_STATUS_LED_GPIO, level);
    vTaskDelay(pdMS_TO_TICKS(interval));
  }
}
#endif

void app_main(void) {
  ESP_LOGI(TAG, "markdowndevice (Wi-Fi AP) booting...");

  /* NVS is required by esp_wifi. Reformat if the partition is stale. */
  esp_err_t ret = nvs_flash_init();
  if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    ret = nvs_flash_init();
  }
  ESP_ERROR_CHECK(ret);

  /* Mount (or format) the document store before serving (SPEC STO-2). */
  if (docstore_init() != 0) {
    ESP_LOGW(TAG, "docstore init failed; storage may be unavailable");
  }

  /* Link layer + network services + HTTP. */
  wifi_ap_init();
  dns_server_start();
  http_server_init();

#if MD_STATUS_LED_ENABLE
  xTaskCreate(led_task, "led", 2048, NULL, 2, NULL);
#endif

  ESP_LOGI(TAG, "ready: join Wi-Fi '%s' and open http://%s/ (or http://md.edit/)",
           MD_WIFI_SSID, MD_AP_IP_ADDR);
}
