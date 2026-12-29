# markdowndevice — Product & Firmware Specification

**Status:** Reverse-engineered from the RP2040 USB-Ethernet reference firmware
(`rp2040_usb/`), generalised to be independent of the physical link.
**Audience:** Firmware developers implementing a port (notably the planned
ESP32 Wi-Fi access-point variant, `esp_wifi/`).

The body of this document is the **connection-agnostic** specification: the
product behaviour, document model, web UI, HTTP contract, storage, and
non-functional requirements that *every* variant must honour regardless of how
a host reaches the device. Everything specific to a transport lives in an
annex:

- **Annex A — USB-Ethernet link** (the existing RP2040/Tiny2040 firmware).
- **Annex B — Wi-Fi access-point link** (the planned ESP32 firmware).

Requirements are tagged (`FR-`, `HTTP-`, `DOC-`, `NET-`, `NFR-`, `CFG-`) so a
port can be checked against them.

---

## 1. Product overview

The device is a **self-contained, zero-install markdown editor appliance**. A
user physically connects it to a host (PC, phone, or e-reader), opens a browser,
and can **create, upload, edit, preview, download and delete** markdown
documents. Documents persist on the device's own flash. Nothing is installed on
the host; the only client is a web browser.

```
 ┌────────────┐   link    ┌───────────────────────────────────────────┐
 │    Host    │◀─────────▶│  Device  (gateway IP, e.g. 192.168.x.1)    │
 │ (browser)  │  (USB or  │   • DHCP server  → leases client an IP     │
 │            │   Wi-Fi)  │   • DNS responder → friendly name           │
 └────────────┘           │   • HTTP server  → editor + document store  │
                          └───────────────────────────────────────────┘
```

The defining design constraint is **reach**: the device must be usable from
constrained browsers (e-ink readers) with **JavaScript disabled**, so all core
actions are driven by server-rendered HTML and plain HTML forms. JavaScript is
strictly a progressive enhancement (live preview, keyboard shortcuts).

### 1.1 Goals

- G1 — No host-side software beyond a web browser.
- G2 — All document operations (list/create/edit/save/upload/download/delete)
  work with JS disabled.
- G3 — Documents survive power loss and ordinary firmware re-flash.
- G4 — Small, bounded memory footprint; usable on a microcontroller.
- G5 — The connection method is swappable without changing the UI, HTTP
  contract, or storage model.

### 1.2 Non-goals

- No user accounts, authentication, or multi-tenant document isolation.
- No TLS/HTTPS (the link is a private point-to-point / local network).
- No server-side markdown-to-HTML rendering (preview is client-side only).
- No directories/folders — the document store is a flat namespace.
- No concurrent multi-user editing or conflict resolution.

---

## 2. Terminology

| Term | Meaning |
|---|---|
| **Device** | The firmware/hardware appliance. |
| **Host / client** | The machine running the browser. |
| **Link** | The physical/datalink transport (USB-Ethernet or Wi-Fi). |
| **Gateway IP** | The device's own IPv4 address on the link (where the HTTP server listens). |
| **Document / doc** | A single stored text/markdown file in the flat store. |
| **Docstore** | The persistent document storage subsystem. |
| **Friendly name** | A hostname (e.g. `md.edit`) the device resolves to its own IP for a nice URL. |

---

## 3. System architecture (agnostic)

The firmware is layered so that only the lowest layer is transport-specific:

```
 ┌─────────────────────────────────────────────┐
 │ Web UI assets (HTML/CSS/JS) + page rendering  │  ← identical across variants
 ├─────────────────────────────────────────────┤
 │ HTTP/1.1 server  (routes, forms, streaming)   │  ← identical contract
 ├─────────────────────────────────────────────┤
 │ Docstore  (CRUD over a flat filesystem)       │  ← identical contract
 ├───────────────┬─────────────────────────────┤
 │ Flash FS      │ Network services:            │
 │ (LittleFS/…)  │  DHCP server + DNS responder │  ← identical *roles*,
 ├───────────────┴─────────────────────────────┤     platform implementations
 │ Link layer: USB-Ethernet  |  Wi-Fi SoftAP     │  ← transport-specific (annexes)
 └─────────────────────────────────────────────┘
```

A port **must** preserve the top three layers' observable behaviour. The network
services (DHCP/DNS) have identical *roles* but will typically use the platform's
native stack. The link layer is wholly annex-defined.

---

## 4. Network service requirements (agnostic)

These describe *what* the network must provide, not *how*. See annexes for
per-transport realisation.

- **NET-1** The device MUST own a fixed, known IPv4 **gateway IP** on the link
  and listen for HTTP there. (Reference value `192.168.7.1`; a variant MAY use
  its platform default such as `192.168.4.1` — see CFG-1.)
- **NET-2** The device MUST run a **DHCP server** that leases the connecting
  host a usable IPv4 address on the same /24 subnet, advertising the device as
  gateway and DNS server. Reference: pool of 3 addresses (`.2`–`.4`), 24-hour
  lease.
- **NET-3** The device MUST run a **DNS responder** that resolves at least one
  **friendly name** to the gateway IP, so `http://<name>/` reaches the editor.
  Reference names: `md.edit` (and the legacy alias `markdown.usb`). Unknown
  names MAY be refused (reference behaviour) or, for captive-portal convenience,
  MAY all resolve to the gateway IP (see Annex B).
- **NET-4** The numeric gateway IP MUST always work in a browser even if the
  host ignores the device-supplied DNS (e.g. `http://192.168.7.1/`).
- **NET-5** The HTTP server MUST listen on **TCP port 80**.
- **NET-6** The device MUST tolerate a small number of concurrent TCP
  connections (reference: listen backlog 2, up to ~6 TCP PCBs). A single
  browser opening several parallel connections for assets must not deadlock.
- **NET-7** IPv4 only. IPv6, TLS, and outbound/internet connectivity are not
  required.

---

## 5. Functional requirements (agnostic)

### 5.1 Document model

- **DOC-1** The store is a **flat namespace** of documents keyed by filename;
  there are no folders.
- **DOC-2** Documents are arbitrary byte content (treated as UTF-8 text /
  markdown). The store does not parse or validate content.
- **DOC-3** **Name sanitisation** — every caller-supplied name MUST be reduced
  to a safe basename before use, by:
  1. Dropping any directory components (everything up to the last `/` or `\`).
  2. Keeping only characters in the allow-list
     `A–Z a–z 0–9 . _ - space ( )`; other characters are silently removed.
  3. Truncating to **≤ 48 characters** (`DOCSTORE_MAX_NAME`).
  4. Stripping leading spaces and trailing spaces/dots.
  5. Rejecting the result if it is empty, `.`, or `..`.
  This defends against path traversal and keeps names safe to embed in HTML
  attributes and JSON without further quoting.
- **DOC-4** Per-document size cap: **≤ 64 KiB** (`DOCSTORE_MAX_DOC_SIZE`).
  Writes exceeding the cap MUST be rejected.
- **DOC-5** A write (save or upload) is **whole-file create-or-replace**
  (truncate + write). There is no append or partial-write API at the product
  level.
- **DOC-6** Listing MUST return only regular files, MUST skip entries whose name
  begins with `.` (hidden), and reports each document's name and byte size.
- **DOC-7** Deleting a non-existent document is **not an error** (idempotent
  delete) at the HTTP level.
- **DOC-8** Documents MUST persist across power cycles and across an ordinary
  firmware re-flash (storage lives in a region not overwritten by a normal
  firmware image). A full-chip erase MAY wipe them.

### 5.2 Web UI — pages

All pages are **server-rendered HTML** and fully functional without JS
(FR req G2).

- **FR-1 Home page (`GET /`)** MUST render:
  - A **document list**: each entry shows the name (link to its editor), its
    size in bytes, a **download** link, and a **delete** control (a POST form
    with a JS `confirm()` that degrades to a normal submit when JS is off).
    When empty, show an explicit "No documents yet." state.
  - A **"New document"** form (`GET /edit`) with a text field for the name.
  - An **"Upload"** form (`POST /upload`, `multipart/form-data`) with a file
    input accepting `.md,.markdown,.txt,text/*`.
- **FR-2 Editor page (`GET /edit?name=<name>`)** MUST:
  - Sanitise the name (DOC-3); reject unusable names with `400`.
  - Load existing content if the document exists and is **≤ 32 KiB**
    (`EDIT_INLINE_MAX`) into a `<textarea>`.
  - If the document exists but **exceeds** the inline cap, OMIT the editor and
    show a notice telling the user to download it to edit (do not attempt to
    inline a huge file).
  - Open on a **non-existent** name as a blank new document (create-on-save).
  - Render a top bar with a back link to `/`, the filename, and a download link.
  - Render the editor form: hidden `name` field, a `<textarea name="body">`, a
    preview container, and a **Save** button (`POST /save`). HTML-escape all
    interpolated content (name and body).
  - Reference the enhancement scripts (`/md.js`, `/app.js`) at the end.
- **FR-3** All dynamic text interpolated into HTML MUST be HTML-escaped
  (`& < > " '`). Document names are additionally pre-sanitised (DOC-3).

### 5.3 Web UI — client enhancement (JS present)

- **FR-4** When JS runs, the editor MUST show a **live markdown preview** that
  updates from the textarea (debounced, reference ~150 ms).
- **FR-5** An **"unsaved changes"** indicator MUST appear when the textarea
  differs from the last-saved content.
- **FR-6** **Ctrl/Cmd+S** MUST save (submit the form) instead of invoking the
  browser's save dialog.
- **FR-7** If the enhancement scripts fail to load or run, the page MUST remain
  a working textarea + Save form (graceful degradation). The preview MAY fall
  back to showing the raw source as preformatted text.
- **FR-8** The editor SHOULD present a **formatting toolbar** that inserts or
  wraps markdown markup (heading, bold, italic, inline/fenced code, link,
  blockquote, bullet/numbered list, horizontal rule) around the textarea
  selection. Because it is JS-only, it MUST be injected by the enhancement
  script — never server-rendered — so it is simply absent (no dead controls)
  when JS is off (FR-7).

### 5.4 Markdown rendering (client-side)

Rendering is performed **only** in the browser (`md.js`); the device never
converts markdown to HTML.

- **FR-8** The renderer MUST HTML-escape input first (preview is XSS-safe
  against document content).
- **FR-9** Supported constructs (reference feature set): ATX headings
  (`#`–`######`), bold (`**`/`__`), italic (`*`/`_`), inline code (`` ` ``),
  fenced code blocks (```` ``` ````), links `[text](url)`, images
  `![alt](url)`, single-level blockquotes (`>`), unordered lists (`-`/`*`/`+`),
  ordered lists (`1.`), horizontal rules, and paragraphs.
- **FR-10** The renderer MUST run on old/constrained browser engines (reference
  target: the Kindle experimental browser), i.e. ES5, no dependencies.

### 5.5 Status indication

- **FR-11** The device SHOULD provide a visible status indicator (reference: an
  LED that blinks **fast (~250 ms)** while the link is not established/mounted
  and **slow (~1 s)** once the host connection is up). A variant MAY map this to
  whatever indicator the hardware has.

---

## 6. HTTP interface contract (agnostic)

HTTP/1.1, one request per connection, `Connection: close`. The server parses
requests incrementally as bytes arrive and streams responses.

### 6.1 Common response rules

- **HTTP-1** Every response MUST include `Server: markdowndevice`,
  `Connection: close`, a correct `Content-Type`, and an accurate
  `Content-Length` (or be a header-only redirect with `Content-Length: 0`).
- **HTTP-2** Responses MUST be streamable without holding an entire document in
  RAM: static/generated content MAY be buffered, but **downloads MUST stream**
  from storage in chunks (reference chunk 512 B).

### 6.2 Routes

| Method | Path | Request | Success response |
|---|---|---|---|
| GET | `/` | — | `200` home page (`text/html`) |
| GET | `/edit?name=<n>` | query `name` | `200` editor page (`text/html`) |
| GET | `/api/list` | — | `200` JSON array of `{ "name": string, "size": number }` (`application/json`) |
| GET | `/doc/<name>` | path name | `200` document bytes, `text/markdown; charset=utf-8`, `Content-Disposition: attachment; filename="<name>"`, streamed |
| GET | `/style.css`, `/md.js`, `/app.js` | — | `200` static asset with appropriate `Content-Type` |
| POST | `/save` | `application/x-www-form-urlencoded`: `name`, `body` | `303 See Other` → `/edit?name=<name>` |
| POST | `/delete` | form-urlencoded: `name` | `303 See Other` → `/` |
| POST | `/upload` | `multipart/form-data` with a file part | `303 See Other` → `/` |

- **HTTP-3** Static web assets are served from a build-time-embedded table keyed
  by URL path (`"/" + filename`), with per-extension content types. A port MAY
  serve them from a read-only filesystem instead, but the **paths and content
  types MUST match**.
- **HTTP-4** `/api/list` is provided for JS/automation; names are
  sanitisation-guaranteed to need no JSON escaping, but a port SHOULD still emit
  valid JSON.
- **HTTP-5** Successful mutations (`/save`, `/delete`, `/upload`) MUST reply with
  a `303` redirect (Post/Redirect/Get) so reloads don't re-submit. `/save`
  redirects back to the editor for the saved document; `/delete` and `/upload`
  redirect to home.

### 6.3 Request handling details

- **HTTP-6** `name` for `/save` and `/delete` comes from the form body;
  `/edit`'s from the query string; `/doc/<name>`'s from the path. All are
  percent/`+`-decoded and then sanitised (DOC-3). The **sanitised** value —
  never the raw decoded input — MUST be used wherever the name is reflected
  back to the client, including the `/save` `Location:` redirect, so that
  embedded CR/LF cannot inject response headers (HTTP response splitting).
- **HTTP-7** `/upload` MUST parse `multipart/form-data`: extract the boundary
  from `Content-Type` (handle quoted boundary), find the first part bearing a
  `filename="..."`, and store that part's content under the (sanitised)
  filename. Reject with `400` if no file part is found.
- **HTTP-8** `/save` MUST allow saving an **empty** body (creates/overwrites
  with a zero-length document).

### 6.4 Limits and error responses

| Condition | Status |
|---|---|
| Request header block exceeds **2048 B** (`HDR_CAP`) | `431 Request Header Fields Too Large` |
| POST `Content-Length` exceeds **80 KiB** (`HTTP_MAX_BODY`) | `413 Payload Too Large` |
| Upload file part exceeds `DOCSTORE_MAX_DOC_SIZE` (64 KiB) | `413 Payload Too Large` |
| Missing required `name` field | `400 Bad Request` |
| Name fails sanitisation | `400 Bad Request` |
| Malformed upload (no boundary / no file part) | `400 Bad Request` |
| Unknown path (GET) / unknown document download | `404 Not Found` |
| Unsupported method | `405 Method Not Allowed` |
| Storage write failure / out-of-memory | `500 Internal Server Error` |

- **HTTP-9** The header-buffer, body, and inline-edit caps above are **hard
  limits** a port MUST enforce to bound memory. (Note the layering: the HTTP
  body buffer cap is 80 KiB while a single stored document is capped at 64 KiB;
  the extra headroom covers form field overhead on `/save`.)
- **HTTP-10** Once an over-limit condition is detected the request parser MUST
  reply with the mandated status from the table above (`431`/`413`/`500`), and
  normal route dispatch MUST NOT then run and supersede it — otherwise the
  oversize request surfaces a misleading `400`/`303` instead of the correct
  code.

---

## 7. Storage requirements (agnostic)

- **STO-1** A dedicated, power-safe, wear-aware persistent filesystem holds the
  documents (reference: **LittleFS** on raw flash).
- **STO-2** The filesystem MUST be **auto-formatted on first boot** (or when a
  mount fails due to corruption) and then mounted; a mount/format failure must
  be reported but must not hang the device.
- **STO-3** The docstore exposes: init, whole-file write (create/replace),
  delete, list (name + size), and **streaming read** (open/read-chunk/size/
  close). The streaming read exists so downloads never buffer a whole document.
- **STO-4** All storage writes MUST happen in a context where they cannot
  corrupt the system (reference: main-loop context only, never an ISR; on the
  RP2040, flash ops are wrapped so execute-in-place is suspended safely).
- **STO-5** The storage region MUST be sized by a single build-time constant and
  MUST NOT overlap the firmware image (reference default: top **1 MiB** of
  flash, `LFS_FLASH_FS_SIZE`).

---

## 8. Non-functional requirements

- **NFR-1 Reach / accessibility:** Core flows MUST work with JavaScript
  disabled and on low-capability browsers. This is a hard product requirement,
  not a nicety.
- **NFR-2 E-ink friendliness:** Styling MUST favour high contrast, large type,
  generous spacing, and MUST NOT rely on colour to convey meaning. The editor
  layout MUST collapse to a single column on narrow/e-ink screens (reference
  breakpoint ≤ 700 px).
- **NFR-3 Bounded memory:** The firmware MUST run within microcontroller RAM.
  Downloads stream; request/response buffers are capped (§6.4); large documents
  are refused rather than buffered.
- **NFR-4 Resilience:** A single flash write briefly stalling the link MUST NOT
  corrupt transfers — rely on TCP retransmission. Connection errors MUST free
  all per-connection state (no leaks across the connection lifecycle).
- **NFR-5 No-install:** The device MUST be usable immediately on connection with
  only a browser (subject to the host bringing up the link — see annexes).
- **NFR-6 Self-contained:** No dependency on internet access, external DNS, or
  cloud services.

---

## 9. Configuration knobs (agnostic)

A port SHOULD surface these as build-time constants:

| Knob | Reference value | Requirement |
|---|---|---|
| **CFG-1** Gateway IP / subnet | `192.168.7.1/24` | NET-1 |
| **CFG-2** DHCP pool + lease | `.2`–`.4`, 24 h | NET-2 |
| **CFG-3** Friendly name(s) | `md.edit`, `markdown.usb` | NET-3 |
| **CFG-4** Filesystem size | 1 MiB | STO-5 |
| **CFG-5** Max document size | 64 KiB | DOC-4 |
| **CFG-6** Max filename length | 48 | DOC-3 |
| **CFG-7** Inline-edit cap | 32 KiB | FR-2 |
| **CFG-8** HTTP header cap | 2048 B | HTTP-9 |
| **CFG-9** HTTP body cap | 80 KiB | HTTP-9 |

---

## 10. Acceptance checklist (agnostic)

A conforming variant must demonstrate, from a stock browser with JS **disabled**:

1. Connect the host; it receives a DHCP lease; `http://<gateway-ip>/` loads the
   home page. *(and `http://md.edit/` if the host honours device DNS)*
2. Create a new document via the name form → editor opens → type → Save →
   redirected back to the editor; the document now appears on home.
3. Upload a `.md` file → it appears in the list with the correct size.
4. Download a document → bytes match what was saved.
5. Delete a document → it disappears from the list.
6. Oversized document/upload and bad names are rejected with the correct status
   codes (§6.4).
7. Documents survive a power cycle.
8. Repeat step 2 with JS **enabled** and confirm live preview, the unsaved
   indicator, and Ctrl/Cmd+S.

---

# Annex A — Connection method: USB-Ethernet (RP2040 reference firmware)

This annex specifies the existing `rp2040_usb/` firmware's link layer. It
realises §4 over a USB-Ethernet gadget.

### A.1 Hardware / platform

- Board: **Pimoroni Tiny2040** (RP2040), full-speed USB only, 8 MB flash
  (2 MB variant supported by shrinking the FS region).
- Stacks: **TinyUSB** (device), **lwIP** (`NO_SYS=1`, raw callback API),
  **LittleFS** on QSPI flash.
- Status LED: Tiny2040 on-board LED (active-low), per FR-11.
- Debug: `printf` over **UART** GP0/GP1 @ 115200 (USB is consumed by the net
  class, so it can't also be USB-serial).

### A.2 Link realisation

- **A-1** The device enumerates as a **USB-Ethernet adapter** with **two USB
  configurations** so it "just works" across hosts:
  - Config index 0 = **RNDIS** → selected by Windows.
  - Config index 1 = **CDC-ECM** → selected by macOS, Linux, most Android.
  - (NCM is deliberately not used — it needs a manual driver pick on Windows.)
- **A-2** Device descriptor uses an IAD/MISC class; VID `0xCAFE`, PID `0x4020`
  (TinyUSB example IDs, acceptable for hobby/local use). Serial number is
  derived from the RP2040 unique flash ID; a MAC string descriptor is derived
  from the advertised MAC.
- **A-3** MTU `1514` (1500 payload + 14 header), matching the lwIP netif.
- **A-4** The advertised MAC is **locally administered**
  (`02:02:84:6A:96:00`; first byte `0x02`). lwIP's own netif MAC is forced to
  differ by toggling the last byte's low bit. *Android quirk:* if a kernel
  refuses to bring the interface up, clearing the locally-administered bit
  (`0x02` → `0x00`) may help — this is a documented re-flash tweak.
- **A-5** TinyUSB↔lwIP glue follows the `net_lwip_webserver` example: inbound
  frames become pbufs fed to the netif; outbound frames are pumped out with the
  USB task allowed to drain between frames.

### A.3 Network services (realisation of §4)

- Gateway IP **192.168.7.1/24**; netmask `255.255.255.0`; no upstream gateway.
- **DHCP server** (TinyUSB `dhserver`) leasing `192.168.7.2–.4`, lease 24 h,
  advertising DNS = `192.168.7.1`.
- **DNS responder** (TinyUSB `dnserver`) resolving `md.edit` and `markdown.usb`
  → `192.168.7.1`; other names refused.
- lwIP configured to accept the inbound DHCP (UDP port 67) traffic since the
  device is the *server*, not a client.

### A.4 Main loop

Single-threaded super-loop: service TinyUSB (`tud_task`), run lwIP timers
(`sys_check_timeouts`), flush any deferred storage work, update the LED.

### A.5 Host compatibility & limitations (normative for this annex)

- **A-6** Works on hosts that can be a **USB host with a browser**: Windows
  (RNDIS), macOS/Linux (CDC-ECM), most Android via USB-OTG.
- **A-7** Does **NOT** work on devices that cannot act as a USB host — notably
  **Kindle** (OTG not wired) and **reMarkable** (needs root/host-mode hacks,
  powered cable, and lacks a stock browser). *This limitation is the entire
  reason Annex B exists.*
- **A-8** Full-speed USB is sufficient for text editing. A flash erase/program
  briefly (a few ms) stalls USB servicing; the host TCP stack retransmits, so
  transfers are unaffected and nothing corrupts.

### A.6 Build / flash

CMake + Ninja + Arm GNU toolchain + pico-sdk; `web/` is embedded into
`src/web_assets.h` by `tools/embed_web.py` at build. Output
`build/markdowndevice.uf2`, flashed via BOOTSEL (RPI-RP2 mass-storage). The
top-1 MiB FS region survives ordinary re-flash; `flash_nuke.uf2` wipes it.

---

# Annex B — Connection method: Wi-Fi access point (planned ESP32 firmware)

This annex specifies the link layer for the Wi-Fi variant. Its **purpose is to
reach the e-readers Annex A cannot** (Kindle, reMarkable): those devices have
Wi-Fi and a browser but can't be a USB host. The device becomes a **Wi-Fi access
point**; the reader joins it and browses to the editor. Layers above the link
(§5–§8) are unchanged.

> **Status:** implemented in `esp32/` (ESP-IDF v5.x). The B.6 open decisions are
> resolved there as noted below. Build/flash and connect instructions live in
> `esp32/README.md`. On-hardware acceptance (§10) is the remaining bring-up step.

### B.1 Hardware / platform

- **B-1** Target: an **ESP32-family** module with Wi-Fi (user has boards).
  Toolchain: **ESP-IDF** (recommended) or Arduino-ESP32.
- **B-2** Reuse the platform's native stack where it already satisfies §4:
  ESP-IDF's **SoftAP** provides Wi-Fi + a built-in **DHCP server**; **lwIP**
  ships with ESP-IDF; an HTTP server is available (`esp_http_server`, or reuse
  the raw-TCP server from Annex A on lwIP). Storage uses the ESP **LittleFS**
  or SPIFFS component on a dedicated flash partition.
- **B-3** Status indicator per FR-11 mapped to an available LED (or omitted if
  none), using the same fast=not-ready / slow=ready semantics against "a client
  is associated" instead of "USB mounted".

### B.2 Link realisation — Wi-Fi SoftAP

- **B-4** The device MUST start in **SoftAP (access-point) mode**. It MUST NOT
  require joining an existing network to function (no station mode needed for
  the core product; station/provisioning is out of scope).
- **B-5** Configurable (CFG, build-time or stored): **SSID** (e.g.
  `markdowndevice`), **auth mode**, **password**, and **channel**.
  - **B-5a** Security: an **open** AP maximises "just works" on constrained
    e-reader browsers and avoids captive-portal password friction, but exposes
    documents to anyone in range. A **WPA2** password (≥ 8 chars) is RECOMMENDED
    as the default; document the trade-off. This is the main new security
    decision versus Annex A's physically-private USB link.
  - **B-5b** AP **client isolation** SHOULD be enabled (clients can reach the
    device but not each other).
- **B-6** Expect and tolerate **multiple associated clients** (a phone and an
  e-reader may both join). The HTTP server's concurrency handling (NET-6) must
  cope; there is no document locking (non-goal), last-write-wins.
- **B-7** Decide a client cap appropriate to RAM (e.g. ESP-IDF
  `max_connection`), defaulting low (e.g. 4).

### B.3 Network services (realisation of §4)

- **B-8 Gateway IP:** MUST serve HTTP at a fixed gateway IP (NET-1). Either keep
  `192.168.7.1/24` for parity with Annex A, or use the ESP SoftAP default
  `192.168.4.1/24` (CFG-1). Whichever is chosen, configure the SoftAP's DHCP
  server to match.
- **B-9 DHCP:** Use the SoftAP's built-in DHCP server (NET-2). Ensure it
  advertises the device as **gateway and DNS server** (set DHCP option 6 / the
  IDF DNS offer to the gateway IP) so the friendly name resolves.
- **B-10 DNS / friendly name (NET-3):** Run a lightweight **DNS responder**
  bound to UDP 53 on the gateway IP that resolves `md.edit` (and alias) to the
  gateway IP. Two acceptable strategies:
  - **Hostname-only** (parity with Annex A): resolve just the friendly name(s).
  - **Captive-portal DNS**: resolve **every** query to the gateway IP. This
    triggers OSes' captive-portal detection and can **auto-open the editor**,
    which is excellent UX on e-readers — RECOMMENDED for this variant. If doing
    so, also answer the common captive-portal probe URLs (e.g.
    `/generate_204`, `/hotspot-detect.html`, `/ncsi.txt`) with a redirect to
    `/` so the "sign in to network" sheet lands on the editor.
  - **B-10a** mDNS (`md.edit.local` via `_http._tcp`) MAY be offered
    additionally, but MUST NOT be the only name mechanism (Kindle browsers may
    not resolve mDNS). Numeric IP MUST always work (NET-4).

### B.4 Storage

- **B-11** Documents MUST persist in a dedicated flash **partition** (LittleFS
  or SPIFFS) sized by CFG-4, honouring STO-1…STO-5. Keep the 64 KiB doc cap
  (DOC-4) unless RAM dictates otherwise; if the HTTP server buffers POST bodies
  (as Annex A does), ensure the ESP has headroom for the 80 KiB body cap (HTTP-9)
  or lower both caps consistently and document the change.
- **B-12** The web assets (`style.css`, `md.js`, `app.js`) and the home/editor
  HTML SHOULD be byte-identical to Annex A (reuse `web/` and the page-render
  logic) so the UI and HTTP contract (§5–§6) are unchanged. They MAY be embedded
  (as Annex A does) or stored on the asset partition, as long as HTTP-3 holds.

### B.5 Host compatibility (the point of this variant)

- **B-13** MUST work from **Wi-Fi + browser** devices that lack USB host mode:
  **Kindle** (e-ink, experimental browser) and **reMarkable** (Wi-Fi + a
  browser where available), plus any phone/PC. Validate specifically against the
  Kindle experimental browser, whose engine drove the ES5/old-browser
  constraints in FR-10 and the no-JS requirement in NFR-1.
- **B-14** No change to the acceptance checklist (§10) is permitted beyond the
  connection step: "join Wi-Fi SSID `<ssid>`" replaces "plug in USB", after
  which every numbered step MUST pass identically.

### B.6 Decisions as implemented in `esp32/`

The open decisions were resolved as follows (ESP-IDF v5.x, generic ESP32):

1. **Gateway IP:** ESP SoftAP default **`192.168.4.1/24`** (B-8). Less netif
   reconfiguration; `md.edit` still resolves to it via the captive DNS.
2. **Security:** **WPA2-PSK** with a build-time default password
   (`markdown-edit`, changeable in menuconfig); empty password ⇒ open AP
   (B-5a). Client isolation (B-5b) left at the IDF default.
3. **DNS:** **captive-portal** resolve-all on UDP:53 (`main/dns_server.c`), plus
   unknown-GET → `303`-to-`/` in the HTTP server so OS probe URLs auto-open the
   editor (B-10).
4. **HTTP server:** **reused the Annex A raw-lwIP server** verbatim except for
   tcpip-thread setup (`tcpip_callback`) and the captive redirect — one HTTP
   implementation across variants (B.6 #4).
5. **Caps:** kept at 64 KiB doc / 80 KiB body / 32 KiB inline (B-11); README
   notes lowering them together for low-RAM chips (e.g. ESP32-C3).

Storage uses the `joltwallet/esp_littlefs` component over a dedicated `docs`
partition via POSIX (B-11); web assets are reused byte-identically and embedded
at build (B-12), same as Annex A.
