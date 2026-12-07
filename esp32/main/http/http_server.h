/*
 * Minimal HTTP/1.1 server on the lwIP raw TCP API.
 *
 * Handles the markdown editor's routes: a server-rendered home page and editor
 * (so they work with JavaScript disabled — important for e-reader browsers),
 * plus static assets, a JSON listing, file download, save, upload and delete.
 *
 * ESP32 port: identical to the RP2040 server except the listener is set up on
 * the lwIP tcpip thread (ESP-IDF runs lwIP with an OS), and unknown GETs are
 * answered with a captive-portal redirect so joining the Wi-Fi auto-opens the
 * editor.
 */
#ifndef HTTP_SERVER_H_
#define HTTP_SERVER_H_

/* Start listening on TCP port 80. Call after Wi-Fi/lwIP is initialised; the
 * actual tcp_* setup is marshalled onto the lwIP tcpip thread internally. */
void http_server_init(void);

#endif /* HTTP_SERVER_H_ */
