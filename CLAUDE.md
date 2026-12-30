# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

`markdowndevice` is firmware for a **zero-install markdown editor appliance**: a
microcontroller the user physically connects to, that serves a browser-based
markdown editor (create / upload / edit / preview / download / delete) with
documents persisted in on-board flash. The host needs only a web browser.

The repo holds **multiple firmware variants that differ only in how a host
reaches the device**, plus one shared contract:

| Path | What it is |
|---|---|
| `SPECIFICATION.md` | **The source of truth.** Connection-agnostic requirements (tagged `FR-`/`HTTP-`/`DOC-`/`NET-`/`STO-`/`NFR-`/`CFG-`), with Annex A = USB-Ethernet and Annex B = Wi-Fi AP. Read this before changing behaviour in any variant. |
| `rp2040_usb/` | Reference firmware (Annex A): Pimoroni Tiny2040 presenting a USB-Ethernet adapter. |
| `esp32/` | Wi-Fi access-point variant (Annex B), targeting ESP32 (ESP-IDF). The reason it exists: e-readers (Kindle, reMarkable) have Wi-Fi + a browser but cannot act as a USB host, so Annex A can't reach them. Builds and runs on ESP-IDF v6.1. |

This repo (root → github.com/mcaddy/markdowndevice.git) is a **monorepo** holding
both variants plus the shared `SPECIFICATION.md`. (It was reorganised from an
earlier layout where the git repo lived inside `rp2040_usb/`.)

**The spec is the integration contract between variants.** The web UI, HTTP
route contract, document model, and storage semantics (§5–§8) must be identical
across variants; only the link layer (the annexes) differs. When changing any of
those shared behaviours, update `SPECIFICATION.md` in the same change.

## Architecture (applies to every variant)

Layered so only the bottom layer is transport-specific:

```
Web UI assets (web/: HTML/CSS/JS) ── identical across variants
HTTP/1.1 server (routes, forms, streaming downloads) ── identical contract
Docstore (flat-namespace CRUD over a filesystem) ── identical contract
Flash filesystem (LittleFS) │ Network services (DHCP server + DNS responder)
Link layer: USB-Ethernet │ Wi-Fi SoftAP ── transport-specific (the annexes)
```

Non-obvious invariants that cut across files:

- **No-JS-first is a hard requirement, not a nicety.** The home page and editor
  are **server-rendered HTML** so every action works with JavaScript disabled
  (e-reader browsers). `web/app.js` + `web/md.js` only *enhance* (live preview,
  Ctrl/Cmd+S) and must degrade gracefully. Never move a core action into JS-only.
- **Markdown is rendered only client-side** (`web/md.js`, ES5 for old browsers).
  The device never converts markdown to HTML. Don't add server-side rendering.
- **Web assets are embedded into C at build time.** `tools/embed_web.py` bundles
  `web/*` into `src/web_assets.h` (keyed by URL path `"/" + filename`). Edit
  files in `web/` and rebuild — never hand-edit `web_assets.h`.
- **Name sanitisation is the security boundary** (`docstore_sanitize`): basename
  only, allow-list `[A–Za–z0–9 ._-()]`, ≤48 chars, reject empty/`.`/`..`. Because
  names are pre-sanitised, they are embedded into HTML attributes and JSON
  without further quoting. Keep this guarantee if you touch naming.
- **Flash writes must never run in an ISR.** On the RP2040 they go through
  `flash_safe_execute` (XIP suspended); writes happen only in the main loop.
  Downloads **stream** from the filesystem (reference 512 B chunks) so a whole
  document is never held in RAM on the response side.
- **Hard memory caps** (enforce in any port): header block 2048 B → `431`; POST
  body 80 KiB → `413`; per-document 64 KiB → `413`; inline-edit cap 32 KiB
  (larger docs show a "download to edit" notice). Mutations reply `303`
  (Post/Redirect/Get).

## rp2040_usb — build / flash

Prerequisites: CMake, Ninja, Python 3, Arm GNU toolchain (`arm-none-eabi-gcc`),
and pico-sdk (with TinyUSB + lwIP submodules). See `rp2040_usb/docs/BUILD.md`.

```sh
cd rp2040_usb
export PICO_SDK_PATH=/path/to/pico-sdk
export PICO_TOOLCHAIN_PATH=/path/to/arm-none-eabi/bin
cmake -G Ninja -B build -DPICO_BOARD=pimoroni_tiny2040 \
      -DPICO_SDK_PATH="$PICO_SDK_PATH" -DPICO_TOOLCHAIN_PATH="$PICO_TOOLCHAIN_PATH"
cmake --build build          # -> build/markdowndevice.uf2
```

- Clean rebuild: `rm -rf build` then re-configure.
- 2 MB Tiny2040: add `-DPICO_BOARD=pimoroni_tiny2040_2mb` and reduce
  `LFS_FLASH_FS_SIZE` in `src/fs/lfs_flash.h`.
- Flash: BOOTSEL (hold BOOT while plugging in) → copy the `.uf2` to the `RPI-RP2`
  drive. See `rp2040_usb/docs/FLASHING.md`.
- **Debug output is UART only** (GP0/GP1 @ 115200) — USB is consumed by the
  network class, so there is no USB-serial console.
- There are no unit tests; validate against the acceptance checklist in
  `SPECIFICATION.md §10` (works from a browser with JS disabled).

## esp32 — build / flash

Prerequisites: ESP-IDF (builds/runs on **v6.1**) with its tools on `PATH`
(`. $IDF_PATH/export.sh`), Python 3. Needs a **≥4 MB flash** part (the
`partitions.csv` carves out a LittleFS region). See `esp32/README.md`.

```sh
cd esp32
idf.py set-target esp32         # or esp32s3 / esp32c3 / esp32c6
idf.py menuconfig               # (optional) Wi-Fi SSID / password / channel
idf.py build                    # -> build/*.bin (web/ re-bundled via embed_web.py)
idf.py -p <PORT> flash monitor  # e.g. -p COM5 (Windows) or -p /dev/ttyUSB0
```

- Clean rebuild: `idf.py fullclean` (or `rm -rf build`) then re-configure.
- Config lives under `menuconfig` → "Markdown Device (Wi-Fi AP)"; retarget a
  different chip with `idf.py set-target` (adjust `partitions.csv` for <4 MB).
- **Debug output is USB-serial** here (`idf.py monitor`) — unlike the rp2040,
  whose USB is consumed by the network class.
- The FS region survives an ordinary `idf.py flash`; `idf.py erase-flash` wipes
  it. Same acceptance checklist as above (`SPECIFICATION.md §10`).

## Key configuration knobs (rp2040_usb)

- FS region size: `LFS_FLASH_FS_SIZE` in `src/fs/lfs_flash.h` (default top 1 MiB;
  survives ordinary re-flash, wiped by a full-chip erase).
- Doc size / filename caps: `DOCSTORE_MAX_DOC_SIZE`, `DOCSTORE_MAX_NAME` in
  `src/fs/docstore.h`.
- HTTP caps: `HDR_CAP`, `HTTP_MAX_BODY`, `EDIT_INLINE_MAX` in
  `src/http/http_server.c`.
- Network identity: gateway IP `192.168.7.1`, DHCP pool, friendly names
  (`md.edit`), and the Android MAC tweak in `src/main.c`.

## Vendored code (don't modify in place)

`rp2040_usb/src/littlefs/` is upstream LittleFS. lwIP and TinyUSB come from the
pico-sdk. Only `rp2040_usb/src/{main,usb_descriptors,http/*,fs/{docstore,lfs_flash}}.c`
and `web/` + `tools/` are first-party.
