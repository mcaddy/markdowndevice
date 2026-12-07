/*
 * Build-time configuration for the ESP32 markdown device.
 *
 * Values come from menuconfig (Kconfig.projbuild -> CONFIG_MD_*). The fallbacks
 * below let the sources compile/read standalone and document the defaults in
 * one place. Edit via `idf.py menuconfig`, not here.
 *
 * Maps to SPEC CFG-* knobs:
 *   SSID / auth / channel ....... Annex B-5 (Wi-Fi link identity + security)
 *   gateway IP .................. CFG-1  (kept at the ESP SoftAP default)
 *   doc/HTTP caps ............... see fs/docstore.h and http/http_server.c
 */
#ifndef APP_CONFIG_H_
#define APP_CONFIG_H_

/* ---- Wi-Fi SoftAP ---- */
#ifdef CONFIG_MD_WIFI_SSID
#define MD_WIFI_SSID          CONFIG_MD_WIFI_SSID
#else
#define MD_WIFI_SSID          "markdowndevice"
#endif

#ifdef CONFIG_MD_WIFI_PASSWORD
#define MD_WIFI_PASSWORD      CONFIG_MD_WIFI_PASSWORD
#else
#define MD_WIFI_PASSWORD      "markdown-edit"   /* >=8 chars for WPA2; "" = open */
#endif

#ifdef CONFIG_MD_WIFI_CHANNEL
#define MD_WIFI_CHANNEL       CONFIG_MD_WIFI_CHANNEL
#else
#define MD_WIFI_CHANNEL       1
#endif

#ifdef CONFIG_MD_WIFI_MAX_CONN
#define MD_WIFI_MAX_CONN      CONFIG_MD_WIFI_MAX_CONN
#else
#define MD_WIFI_MAX_CONN      4
#endif

/* ---- Status LED (SPEC FR-11) ----
 * Enabled when the Kconfig option is set (default y). When disabled in
 * menuconfig the symbol is undefined and the LED code compiles out. */
#if defined(CONFIG_MD_STATUS_LED_ENABLE)
#define MD_STATUS_LED_ENABLE  1
#define MD_STATUS_LED_GPIO    CONFIG_MD_STATUS_LED_GPIO
#ifdef CONFIG_MD_STATUS_LED_ACTIVE_LOW
#define MD_STATUS_LED_ACTIVE_LOW 1
#else
#define MD_STATUS_LED_ACTIVE_LOW 0
#endif
#else
#define MD_STATUS_LED_ENABLE  0
#endif

/* ---- Network identity (SPEC NET-1 / CFG-1) ----
 * The SoftAP default. The captive DNS resolves md.edit (and every other name)
 * to this address, so the friendly URL works without host DNS config. */
#define MD_AP_IP_ADDR         "192.168.4.1"

#endif /* APP_CONFIG_H_ */
