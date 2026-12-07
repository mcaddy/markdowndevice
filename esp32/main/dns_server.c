/*
 * Captive-portal DNS responder. See dns_server.h and SPEC Annex B-10.
 *
 * Standalone BSD-socket implementation (same idea as the ESP-IDF captive_portal
 * example's dns_server component, trimmed): one FreeRTOS task, a UDP socket on
 * port 53, answering every query with our AP IP via a name-compression pointer.
 */
#include "dns_server.h"

#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include "lwip/inet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "app_config.h"

static const char *TAG = "dns";

#define DNS_PORT        53
#define DNS_MAX_LEN     512
#define DNS_MAX_Q       8      /* questions we'll answer in one packet */
#define DNS_ANSWER_TTL  300

/* DNS header is 12 bytes; fields are big-endian. */
#define DNS_HDR_LEN     12

/* Append a 16-bit / 32-bit big-endian value, advancing *o. */
static void put16(uint8_t *b, size_t *o, uint16_t v) { b[(*o)++] = v >> 8; b[(*o)++] = v & 0xff; }
static void put32(uint8_t *b, size_t *o, uint32_t v) {
  b[(*o)++] = (v >> 24) & 0xff; b[(*o)++] = (v >> 16) & 0xff;
  b[(*o)++] = (v >> 8) & 0xff;  b[(*o)++] = v & 0xff;
}
static uint16_t get16(const uint8_t *b) { return (uint16_t) ((b[0] << 8) | b[1]); }

/* Build an all-answers reply in-place. Returns reply length, or 0 to drop. */
static size_t build_reply(uint8_t *buf, size_t len, uint32_t ip_net) {
  if (len < DNS_HDR_LEN) return 0;

  uint16_t flags   = get16(buf + 2);
  if (flags & 0x8000) return 0;                 /* already a response */
  if (((flags >> 11) & 0x0f) != 0) return 0;    /* not a standard query */
  uint16_t qdcount = get16(buf + 4);
  if (qdcount == 0 || qdcount > DNS_MAX_Q) return 0;

  /* Walk the question section, recording each QNAME offset. */
  size_t name_off[DNS_MAX_Q];
  size_t pos = DNS_HDR_LEN;
  for (uint16_t q = 0; q < qdcount; q++) {
    name_off[q] = pos;
    while (pos < len) {                          /* skip labels to the 0 root */
      uint8_t l = buf[pos];
      if (l == 0) { pos++; break; }
      if (l & 0xc0) { pos += 2; break; }         /* compression pointer */
      pos += 1 + l;
    }
    pos += 4;                                     /* QTYPE + QCLASS */
    if (pos > len) return 0;
  }

  /* Need room for qdcount answers (16 bytes each with a name pointer). */
  if (pos + (size_t) qdcount * 16 > DNS_MAX_LEN) return 0;

  /* Rewrite header: response + recursion available, ANCOUNT = QDCOUNT. */
  buf[2] = 0x81; buf[3] = 0x80;                   /* QR=1, RD copied-ish, RA=1 */
  buf[6] = qdcount >> 8; buf[7] = qdcount & 0xff; /* ANCOUNT */
  buf[8] = buf[9] = buf[10] = buf[11] = 0;        /* NS/AR counts = 0 */

  size_t o = pos;
  for (uint16_t q = 0; q < qdcount; q++) {
    put16(buf, &o, (uint16_t) (0xc000 | name_off[q]));  /* pointer to QNAME */
    put16(buf, &o, 1);                                  /* TYPE  = A */
    put16(buf, &o, 1);                                  /* CLASS = IN */
    put32(buf, &o, DNS_ANSWER_TTL);
    put16(buf, &o, 4);                                  /* RDLENGTH */
    memcpy(buf + o, &ip_net, 4); o += 4;                /* RDATA (net order) */
  }
  return o;
}

static void dns_task(void *arg) {
  (void) arg;
  uint32_t ip_net = ipaddr_addr(MD_AP_IP_ADDR);   /* network byte order */

  int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
  if (sock < 0) { ESP_LOGE(TAG, "socket failed"); vTaskDelete(NULL); return; }

  struct sockaddr_in addr = { 0 };
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port = htons(DNS_PORT);
  if (bind(sock, (struct sockaddr *) &addr, sizeof(addr)) < 0) {
    ESP_LOGE(TAG, "bind :53 failed");
    close(sock);
    vTaskDelete(NULL);
    return;
  }
  ESP_LOGI(TAG, "captive DNS up on :53 -> %s", MD_AP_IP_ADDR);

  uint8_t buf[DNS_MAX_LEN];
  for (;;) {
    struct sockaddr_in src;
    socklen_t slen = sizeof(src);
    int n = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *) &src, &slen);
    if (n <= 0) continue;

    size_t reply = build_reply(buf, (size_t) n, ip_net);
    if (reply == 0) continue;
    sendto(sock, buf, reply, 0, (struct sockaddr *) &src, slen);
  }
}

void dns_server_start(void) {
  xTaskCreate(dns_task, "dns_server", 3072, NULL, 5, NULL);
}
