/*
 * Captive-portal DNS responder (SPEC Annex B-10).
 *
 * A tiny UDP:53 server that answers every A query with the device's own IP
 * (192.168.4.1). This makes `md.edit` — and every other hostname, including OS
 * connectivity-probe domains — resolve to the editor, so joining the Wi-Fi
 * pops a "sign in to network" sheet straight onto the app.
 */
#ifndef DNS_SERVER_H_
#define DNS_SERVER_H_

/* Start the DNS responder task. Call after Wi-Fi/netif is up. */
void dns_server_start(void);

#endif /* DNS_SERVER_H_ */
