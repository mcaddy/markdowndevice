/*
 * Wi-Fi SoftAP bring-up. See wifi_ap.h and SPEC Annex B.
 */
#include "wifi_ap.h"

#include <string.h>

#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "lwip/inet.h"

#include "app_config.h"

static const char *TAG = "wifi_ap";
static volatile int s_sta_count = 0;

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data) {
  (void) arg; (void) base; (void) data;
  if (id == WIFI_EVENT_AP_STACONNECTED) {
    if (s_sta_count < 0x7fffffff) s_sta_count++;
    ESP_LOGI(TAG, "station connected (%d associated)", s_sta_count);
  } else if (id == WIFI_EVENT_AP_STADISCONNECTED) {
    if (s_sta_count > 0) s_sta_count--;
    ESP_LOGI(TAG, "station disconnected (%d associated)", s_sta_count);
  }
}

/* Make the AP's DHCP server advertise itself (192.168.4.1) as the DNS server,
 * so the captive DNS responder catches every client lookup. DHCP must be
 * stopped while changing DNS info, then restarted. */
static void configure_dhcp_dns(esp_netif_t *ap) {
  esp_netif_dns_info_t dns = { 0 };
  dns.ip.u_addr.ip4.addr = ipaddr_addr(MD_AP_IP_ADDR);
  dns.ip.type = ESP_IPADDR_TYPE_V4;

  /* dhcps_offer_t OFFER_DNS flag (bit 1). Literal to avoid header churn. */
  uint8_t offer_dns = 0x02;

  ESP_ERROR_CHECK(esp_netif_dhcps_stop(ap));
  ESP_ERROR_CHECK(esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &dns));
  ESP_ERROR_CHECK(esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET,
                                         ESP_NETIF_DOMAIN_NAME_SERVER,
                                         &offer_dns, sizeof(offer_dns)));
  ESP_ERROR_CHECK(esp_netif_dhcps_start(ap));
}

void wifi_ap_init(void) {
  ESP_ERROR_CHECK(esp_netif_init());
  ESP_ERROR_CHECK(esp_event_loop_create_default());
  esp_netif_t *ap = esp_netif_create_default_wifi_ap();   /* starts DHCP @ 192.168.4.1 */

  wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_wifi_init(&cfg));

  ESP_ERROR_CHECK(esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));

  wifi_config_t wifi_config = { 0 };
  const char *ssid = MD_WIFI_SSID;
  const char *pass = MD_WIFI_PASSWORD;
  strncpy((char *) wifi_config.ap.ssid, ssid, sizeof(wifi_config.ap.ssid));
  wifi_config.ap.ssid_len     = (uint8_t) strlen(ssid);
  wifi_config.ap.channel      = MD_WIFI_CHANNEL;
  wifi_config.ap.max_connection = MD_WIFI_MAX_CONN;
  wifi_config.ap.pmf_cfg.required = false;

  if (strlen(pass) == 0) {
    wifi_config.ap.authmode = WIFI_AUTH_OPEN;   /* open network (SPEC B-5a) */
    ESP_LOGW(TAG, "SoftAP is OPEN (no password) — documents are unprotected");
  } else {
    strncpy((char *) wifi_config.ap.password, pass, sizeof(wifi_config.ap.password));
    wifi_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
  }

  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
  ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
  ESP_ERROR_CHECK(esp_wifi_start());

  configure_dhcp_dns(ap);

  ESP_LOGI(TAG, "SoftAP '%s' up at %s (%s)", ssid, MD_AP_IP_ADDR,
           (strlen(pass) == 0) ? "open" : "WPA2");
}

int wifi_ap_sta_count(void) {
  return s_sta_count;
}
