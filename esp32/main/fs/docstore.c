/*
 * ESP32 docstore: POSIX/VFS over esp_littlefs. See docstore.h.
 *
 * The filesystem lives in the "docs" partition (partitions.csv) and is mounted
 * at MOUNT_POINT. Documents are plain files in the mount root — a flat
 * namespace (SPEC DOC-1). docstore_sanitize() is byte-for-byte identical to the
 * RP2040 variant: it is the security boundary (SPEC DOC-3).
 */
#include "docstore.h"

#include <string.h>
#include <sys/stat.h>
#include <dirent.h>

#include "esp_littlefs.h"
#include "esp_log.h"

#define MOUNT_POINT      "/docs"
#define PARTITION_LABEL  "docs"

static const char *TAG = "docstore";
static int s_mounted = 0;

/* Build "/docs/<safe>" into out. Returns 0 on success. */
static int full_path(char *out, size_t outcap, const char *safe) {
  int n = snprintf(out, outcap, "%s/%s", MOUNT_POINT, safe);
  return (n > 0 && (size_t) n < outcap) ? 0 : -1;
}

int docstore_init(void) {
  esp_vfs_littlefs_conf_t conf = {
    .base_path              = MOUNT_POINT,
    .partition_label        = PARTITION_LABEL,
    .format_if_mount_failed = true,   /* auto-format on first boot (SPEC STO-2) */
    .dont_mount             = false,
  };

  esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "littlefs mount failed: %s", esp_err_to_name(err));
    return -1;
  }

  size_t total = 0, used = 0;
  if (esp_littlefs_info(PARTITION_LABEL, &total, &used) == ESP_OK) {
    ESP_LOGI(TAG, "littlefs mounted at %s (%u/%u bytes used)",
             MOUNT_POINT, (unsigned) used, (unsigned) total);
  }
  s_mounted = 1;
  return 0;
}

void docstore_task(void) {
  /* Reserved for deferred/batched flash work. POSIX writes are performed
   * synchronously within request handling, which is fine because those run in
   * the tcpip thread, not an interrupt (SPEC STO-4). */
}

int docstore_sanitize(char *dst, const char *src) {
  if (!src) return -1;

  /* Drop any directory components: keep only the basename. */
  const char *base = src;
  for (const char *p = src; *p; p++) {
    if (*p == '/' || *p == '\\') base = p + 1;
  }

  size_t n = 0;
  for (const char *p = base; *p && n < DOCSTORE_MAX_NAME; p++) {
    unsigned char c = (unsigned char) *p;
    int ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9') || c == '.' || c == '_' ||
             c == '-' || c == ' ' || c == '(' || c == ')';
    if (ok) {
      dst[n++] = (char) c;
    }
    /* silently skip disallowed chars */
  }
  /* Strip trailing/leading spaces and dots to avoid odd names. */
  while (n > 0 && (dst[n - 1] == ' ' || dst[n - 1] == '.')) n--;
  dst[n] = '\0';

  size_t start = 0;
  while (dst[start] == ' ') start++;
  if (start) memmove(dst, dst + start, n - start + 1);

  if (dst[0] == '\0') return -1;              /* nothing usable */
  if (strcmp(dst, ".") == 0 || strcmp(dst, "..") == 0) return -1;
  return 0;
}

int docstore_write(const char *name, const void *data, uint32_t len) {
  if (!s_mounted) return -1;
  if (len > DOCSTORE_MAX_DOC_SIZE) return -1;

  char safe[DOCSTORE_MAX_NAME + 1];
  if (docstore_sanitize(safe, name) != 0) return -1;

  char path[sizeof(MOUNT_POINT) + 1 + DOCSTORE_MAX_NAME + 1];
  if (full_path(path, sizeof(path), safe) != 0) return -1;

  FILE *f = fopen(path, "wb");   /* create/replace (SPEC DOC-5) */
  if (!f) return -1;

  int rc = 0;
  if (len > 0) {
    size_t wrote = fwrite(data, 1, len, f);
    if (wrote != len) rc = -1;
  }
  if (fclose(f) != 0) rc = -1;
  return rc;
}

int docstore_delete(const char *name) {
  if (!s_mounted) return -1;
  char safe[DOCSTORE_MAX_NAME + 1];
  if (docstore_sanitize(safe, name) != 0) return -1;

  char path[sizeof(MOUNT_POINT) + 1 + DOCSTORE_MAX_NAME + 1];
  if (full_path(path, sizeof(path), safe) != 0) return -1;

  return (remove(path) == 0) ? 0 : -1;
}

int docstore_list(docstore_list_cb cb, void *arg) {
  if (!s_mounted) return -1;

  DIR *dir = opendir(MOUNT_POINT);
  if (!dir) return -1;

  struct dirent *ent;
  int stop = 0;
  while (!stop && (ent = readdir(dir)) != NULL) {
    const char *name = ent->d_name;
    if (name[0] == '.') continue;              /* skip . / .. / hidden (DOC-6) */

    /* d_type is unreliable on this VFS; stat() to get type + size. */
    char path[sizeof(MOUNT_POINT) + 1 + 256];
    if (snprintf(path, sizeof(path), "%s/%s", MOUNT_POINT, name) <= 0) continue;
    struct stat st;
    if (stat(path, &st) != 0) continue;
    if (!S_ISREG(st.st_mode)) continue;        /* regular files only (DOC-6) */

    stop = cb(name, (uint32_t) st.st_size, arg);
  }
  closedir(dir);
  return 0;
}

int docstore_open_read(docstore_file_t *file, const char *name) {
  if (!s_mounted || !file) return -1;
  char safe[DOCSTORE_MAX_NAME + 1];
  if (docstore_sanitize(safe, name) != 0) return -1;

  char path[sizeof(MOUNT_POINT) + 1 + DOCSTORE_MAX_NAME + 1];
  if (full_path(path, sizeof(path), safe) != 0) return -1;

  file->fp = fopen(path, "rb");
  return file->fp ? 0 : -1;
}

long docstore_read(docstore_file_t *file, void *buf, uint32_t len) {
  if (!file || !file->fp) return -1;
  size_t r = fread(buf, 1, len, file->fp);
  if (r == 0 && ferror(file->fp)) return -1;
  return (long) r;
}

long docstore_size_of_open(docstore_file_t *file) {
  if (!file || !file->fp) return -1;
  if (fseek(file->fp, 0, SEEK_END) != 0) return -1;
  long sz = ftell(file->fp);
  if (fseek(file->fp, 0, SEEK_SET) != 0) return -1;   /* rewind for streaming */
  return sz;
}

int docstore_close(docstore_file_t *file) {
  if (!file || !file->fp) return -1;
  int rc = fclose(file->fp);
  file->fp = NULL;
  return (rc == 0) ? 0 : -1;
}
