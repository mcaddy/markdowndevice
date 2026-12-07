/*
 * Document store: markdown files kept in a LittleFS filesystem on flash.
 *
 * ESP32 port. Same public contract as the RP2040 variant, but the backend is
 * the POSIX/VFS layer over joltwallet/esp_littlefs (mounted at /docs) instead
 * of raw lfs_* calls. Name sanitisation, caps, and listing semantics are
 * identical (SPEC DOC-1..DOC-8) so the HTTP layer is unchanged above this line.
 *
 * All calls run in the lwIP tcpip-thread / app context (never an ISR). POSIX FS
 * writes block the caller for a few ms; acceptable for this low-traffic,
 * single-client server (SPEC STO-4).
 */
#ifndef DOCSTORE_H_
#define DOCSTORE_H_

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define DOCSTORE_MAX_NAME     48    /* sanitised filename length cap (SPEC DOC-3) */
#define DOCSTORE_MAX_DOC_SIZE (64u * 1024u)    /* per-document size cap (SPEC DOC-4) */

/* Streaming-read handle. Abstracted so the HTTP layer doesn't depend on the
 * storage backend (RP2040 used lfs_file_t here; this port uses a FILE*). */
typedef struct {
  FILE *fp;
} docstore_file_t;

/* Mount the filesystem, formatting it on first use. Returns 0 on success. */
int  docstore_init(void);

/* Main-loop hook (reserved for deferred work). Currently a no-op. */
void docstore_task(void);

/* Sanitise a caller-supplied name into a safe basename (dst must hold
 * DOCSTORE_MAX_NAME+1). Returns 0 on success, <0 if the name is unusable. */
int  docstore_sanitize(char *dst, const char *src);

/* Whole-file write (create/replace). name is sanitised internally.
 * Returns 0 on success, <0 on error. */
int  docstore_write(const char *name, const void *data, uint32_t len);

/* Delete a document. Returns 0 on success, <0 on error. */
int  docstore_delete(const char *name);

/* Listing callback: return non-zero to stop iteration early. */
typedef int (*docstore_list_cb)(const char *name, uint32_t size, void *arg);
int  docstore_list(docstore_list_cb cb, void *arg);

/* Streaming read API (for HTTP GET / download). */
int   docstore_open_read(docstore_file_t *file, const char *name);
long  docstore_read(docstore_file_t *file, void *buf, uint32_t len);
long  docstore_size_of_open(docstore_file_t *file);
int   docstore_close(docstore_file_t *file);

#endif /* DOCSTORE_H_ */
