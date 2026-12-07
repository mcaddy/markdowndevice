/*
 * Wi-Fi SoftAP bring-up for the markdown device (SPEC Annex B link layer).
 *
 * Starts a WPA2-PSK (or open) access point, keeps the default 192.168.4.1
 * gateway IP, and configures the built-in DHCP server to advertise itself as
 * the DNS server so the captive DNS responder catches every lookup.
 */
#ifndef WIFI_AP_H_
#define WIFI_AP_H_

#include <stdint.h>

/* Bring up NVS-independent Wi-Fi AP. Call after nvs_flash_init(). */
void wifi_ap_init(void);

/* Number of stations currently associated (for the status LED). */
int  wifi_ap_sta_count(void);

#endif /* WIFI_AP_H_ */
