# markdowndevice — ESP32 Wi-Fi variant

Firmware for an **ESP32** that turns the board into a plug-in **markdown
editor** reached over **Wi-Fi**. The device runs as a **Wi-Fi access point**;
you join its network from a phone, PC, or **e-reader** and open a browser to
**upload, edit, preview, download and delete** markdown documents. Documents
persist in flash (LittleFS).

No app to install on the host — just join the Wi-Fi and open a browser.

```
 ┌────────────┐   Wi-Fi   ┌──────────────────────────────────────┐
 │    Host    │◀────────▶│ ESP32 SoftAP @ 192.168.4.1            │
 │ (browser)  │   WPA2    │  DHCP → 192.168.4.x                   │
 └────────────┘           │  DNS  → captive portal (all → device) │
                          │  HTTP → markdown editor + LittleFS    │
                           └──────────────────────────────────────┘
```

This is the **Annex B** variant of `markdowndevice`. It exists because
e-readers (Kindle, reMarkable) have Wi-Fi + a browser but **cannot act as a USB
host**, so the USB-Ethernet variant (`../rp2040_usb/`) can't reach them. The web
UI, HTTP routes, document model, and storage semantics are **identical** to the
USB variant — see the shared [`../SPECIFICATION.md`](../SPECIFICATION.md) (the
contract) for behaviour; only the link layer differs.

## Why Wi-Fi reaches e-readers

Joining the SoftAP triggers the host's **captive-portal** detection, which
auto-opens the editor. Because the device's DNS resolves *every* name to itself,
`http://md.edit/` and the numeric `http://192.168.4.1/` both work, and OS
connectivity probes land on the editor.

## Build

Prerequisites: **ESP-IDF v5.x or v6.x** installed and exported
(`. $IDF_PATH/export.sh`, or `export.ps1` on Windows). Tested on **v6.1**. The
LittleFS component is pulled automatically by the component manager
(`main/idf_component.yml`). The build needs a **≥4 MB flash** part — the flash
size is pinned to 4 MB in `sdkconfig.defaults` because `partitions.csv` ends at
~2.6 MB (factory 1.5 MB + docs 1 MB).

```sh
cd esp32
idf.py set-target esp32        # or esp32s3 / esp32c3 — see "Other chips" below
idf.py menuconfig              # (optional) set Wi-Fi SSID / password / channel
idf.py build
idf.py -p <PORT> flash monitor # e.g. -p COM5 (Windows) or -p /dev/ttyUSB0
```

`<PORT>` is your board's serial port. `Ctrl-]` exits the monitor.

### If you installed ESP-IDF with the new installer (EIM)

The EIM GUI installer lays the toolchain out differently from the classic
installer, so `export.ps1` may fail to find the Python venv / constraints file.
Export with these set first (adjust versions to your install):

```powershell
$env:IDF_TOOLS_PATH        = "C:\Espressif"
$env:IDF_PYTHON_ENV_PATH   = "C:\Espressif\tools\python\v6.1.1\venv"
$env:IDF_PYTHON_CHECK_CONSTRAINTS = "no"   # EIM doesn't fetch espidf.constraints.*
. "C:\esp\v6.1.1\esp-idf\export.ps1"
```

The VS Code **ESP-IDF extension** is the easiest route: open the `esp32/` folder
as the workspace root, let it detect the setup, pick the serial port in the
status bar, then Build / Flash / Monitor. (`.vscode/` is gitignored because it
stores absolute machine paths.)

## Connect

1. On the host, join Wi-Fi **`markdowndevice`** (default password
   **`markdown-edit`** — change it, see Configuration).
2. A "sign in to network" / captive sheet should pop the editor. If not, open
   **http://192.168.4.1/** or **http://md.edit/**.
3. Create / upload / edit / download / delete markdown. Everything works with
   **JavaScript disabled**; with JS on you also get live preview and Ctrl/Cmd+S.

## Configuration (`idf.py menuconfig` → "Markdown Device (Wi-Fi AP)")

| Option | Default | Notes |
|---|---|---|
| SoftAP SSID | `markdowndevice` | Network name. |
| SoftAP password | `markdown-edit` | WPA2, 8–63 chars. **Leave empty for an open network** — easier on constrained e-reader browsers, but anyone in range can read/edit docs. |
| Wi-Fi channel | 1 | 1–13. |
| Max clients | 4 | Associated-station cap (bounds RAM). |
| Status LED | on, GPIO2 | Fast blink = no client; slow blink = client connected. |

Defaults also live in `main/app_config.h` (fallbacks mirroring the Kconfig).
Document size / HTTP caps match the spec: 64 KiB per document, 32 KiB inline
edit, 80 KiB POST body, 2048 B headers — in `main/fs/docstore.h` and
`main/http/http_server.c`.

## How it maps to the shared design

| Layer | This variant |
|---|---|
| Web UI (`web/`) | **Copied verbatim** from the USB variant; re-bundled into `web_assets.h` at build by `tools/embed_web.py`. |
| HTTP server (`main/http/http_server.c`) | **Ported** from the USB variant — same raw-lwIP request/route/stream logic; the only changes are tcpip-thread setup and a captive-portal redirect for unknown GETs. |
| Docstore (`main/fs/docstore.c`) | **Ported** — same API + sanitisation; backend swapped from raw `lfs_*` to POSIX over `esp_littlefs` (mounted at `/docs`). |
| Link + DHCP + DNS | `main/wifi_ap.c` (SoftAP + DHCP "offer self as DNS") and `main/dns_server.c` (captive DNS); replaces the USB stack. |

## Storage & persistence

Documents live in the **`docs` LittleFS partition** (`partitions.csv`, 1 MiB),
mounted at `/docs` and auto-formatted on first boot. They survive power cycles
and an ordinary `idf.py flash`. `idf.py erase-flash` wipes them.

To resize the FS or fit a different flash size, edit the `docs` (and `factory`)
rows in `partitions.csv`.

## Other chips

`idf.py set-target esp32s3` (or `esp32c3`, `esp32c6`) retargets. The default
`partitions.csv` assumes ≥4 MB flash; adjust partition sizes for smaller parts.
C3 (single-core, less RAM) works but is tighter against the 80 KiB body buffer —
lower `HTTP_MAX_BODY`/`DOCSTORE_MAX_DOC_SIZE` together if you hit allocation
failures.

## Notes / limitations

- **Single-client, low-traffic design.** The HTTP server runs on the lwIP tcpip
  thread; a LittleFS write (a few ms) briefly blocks the stack. Fine for one
  editor; if you see dropped connections under load, move FS writes to a worker
  task (see `SPECIFICATION.md` Annex B notes).
- WPA2 is on by default; an open AP exposes documents to anyone in range.
- No TLS, accounts, or folders (by design — see the spec's non-goals).
