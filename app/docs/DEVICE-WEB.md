# The web app on the unit: what the firmware serves (contract, 2026-12-20)

Owner 12-20: the app's WebAssembly build lives on the unit's SD card and is served to whoever connects, over USB
and Ethernet. It works only with that unit. The app's version is on the card too.

Status: the app side is built (`node scripts/ui.mjs device`). The firmware side is built and host-tested 12-21,
not yet on the board (`firmware/main-h417/reports/WEB-SERVER-report.md`):

- Port 80, `GET`/`HEAD` of the files above, `/ws/scpi`, `/ws/stream` and the update below: built, tested over Linux
  TCP on the firmware's own stack with a FAT32 card image (`test/net`). [HW] on the unit.
- Cache: `no-cache` on every file, except a request with `?v=` (then `max-age=31536000, immutable`).
- 4 connections at a time. A fifth waits (its SYN is dropped, the browser sends it again) and idle keep-alive
  connections are closed for it.
- One `/ws/stream` at a time: a second gets 503. `/ws/scpi`: 2 pages; the first drives, the second runs queries only
  (`-203` for the rest) and drives once the first closes.
- Update driver: the first `/ws/scpi` page's address and every address on port 5025 or HiSLIP; none = anyone.
- USB network adapter (CDC-NCM): not started.

## Files on the card

Made by `scripts/pack-device.mjs` into `D:/pio-build/PowerAnalyzer-app/dist-sd/`, copied to the card root.
8.3 names only (firmware `src/v3f/Fat32.h` reads 8.3 names in the root).

| File | Type to send | What |
|---|---|---|
| `INDEX.HTM` | `text/html` | the page, served for `/` |
| `APP.JS` | `text/javascript` | the app, one module |
| `APP.CSS` | `text/css` | styles |
| `ENGINE.WSM` | `application/wasm` | the engine (browsers refuse wasm streaming with any other type) |
| `BAR*.WF2`, `JBM*.WF2` | `font/woff2` | fonts |
| `LIC*.TXT` | `text/plain` | font licences |
| `FAVICON.ICO` | `image/x-icon` | the app icon (browsers ask every site for `/favicon.ico`) |
| `PA.VER` | `application/json` | app name, version, build time, size and sha256 of every file |

Requests may come in any case (`/app.js` or `/APP.JS`): match names without case, and ignore everything from `?`.
Every link carries the content hash of its file (`APP.JS?v=1a2b3c4d`, written by `scripts/pack-device.mjs`), so a
browser never keeps running a file from an older card. Cache: `no-cache` on `INDEX.HTM` and `PA.VER`, so a new card
is picked up at the next load; the other files may be cached, their address changes with their content.

## Endpoints the app uses

| Path | Kind | What |
|---|---|---|
| `GET /<file>` | HTTP | the files above |
| `/ws/scpi` | WebSocket, text | one SCPI line per message; a query gets one answer message. Same parser as port 5025 |
| `/ws/stream` | WebSocket, binary | PAS1 frames exactly as on port 5026, one or more per message, never split mid-frame required (the app reassembles) |

One driver at a time (owner rule: the board is the owner's while they use it): a second page gets the stream
and read-only SCPI queries until the first lets go.

## Links

- Ethernet: the existing stack (`src/net/`), a port 80 service beside 5024-5026 and 4880.
- USB: a USB network adapter (CDC-NCM, interfaces 1-2 behind an IAD, `src/board/Usb.h` note) so the same pages
  and WebSockets work over the cable. Not started.

## Releases

At every start, every 6 hours and when Help > Check for updates opens, the page asks GitHub for the newest release. Anything newer than
the unit's own shows as "Update 0.2.0" in the menu bar; one click installs it: the web app, the main board, the front panel, or the
loader (`ui/src/update/release.ts`). A browser may not read files attached to a release (checked 12-26: blocked), so they lie in the
repository under the tag `webapp-v<version>`:

| File | What |
|---|---|
| `RELEASE.VER` | the list: `page`, `firmware` with `main`, `panel`, `loader`, each with version, bytes, SHA-256. Any may be missing |
| `PA.VER` and its files | the web app |
| `FW.PAF` | the firmware update file |

A release without `RELEASE.VER` is an older one: the web app alone. Make one with
`node scripts/release-web.mjs <card folder or -> <repo> <notes file> [--fw <file.pafw>] [--version x.y.z]`; `--dry <folder>` only
writes it. Versions decide, so raise them: `version` in `ui/package.json`, `FW_VERSION_*` in the main board's `include/board_info.h`,
the front panel's major or minor (it tells no more), `BOOT_LDR_VERSION`. The same version from another commit is not offered.

Nothing is installed while the unit says why not (`hold` below). Order: all downloads checked, main board, front panel, web app last.
The loader only in a step of its own.

## Firmware (contract, 2026-12-26)

`PUT /api/file/FW.PAF` stores the file like a clip: read back and moved into place whole. Then, one JSON answer for all:

| Request | What |
|---|---|
| `GET /api/fw` | the state |
| `POST /api/fw/check` | head and SHA-256 of every part, read from the card: `ready` or `failed` |
| `POST /api/fw/start/<n>` | 1 main board, 2 front panel, 3 both, 4 loader. 409 with the reason when it may not |
| `POST /api/fw/back` | the firmware before |
| `POST /api/fw/seen` | the end was read: `idle` |

State: `stage` idle, check, ready, copy, restart, trial, panel, done, failed; `what` main, panel, loader; `pct`; `err`; `fw`, `panel`,
`loader` = what runs; `back` = the firmware kept, `""` none; `hold` = why nothing may start now; `flash` in KB. After `restart` the unit is
away for about 12 s. The same rules as for every write: the page's own site, one driver. Mock: `scripts/serve-sd.mjs --card`.

## Version

`PA.VER` holds the app version. The desktop app can read it from `http://<unit>/PA.VER` to say which web app the
unit carries. Firmware and web app versions are checked against each other later (rule to decide with the owner).

## Updating the web app on the card (contract, 2026-12-21)

The desktop app (and the unit's own page, from picked files) puts a new web app on the card over HTTP. The firmware
side is built by the firmware agent from this text; the PC side is `crates/pa-update/src/unit.rs` (desktop, `pa-unit`
command line) and `ui/src/update/unit.ts` (browser). Mock unit for tests: `scripts/serve-sd.mjs --card`.

`PA.VER` (written by `scripts/pack-device.mjs`, sent as is):

    {"app": "PowerAnalyzer", "version": "0.1.1", "built": "<ISO time>",
     "files": [{"file": "APP.JS", "bytes": 123456, "sha256": "<64 lower-case hex>"}, ...]}

`files` lists every file of the web app except `PA.VER` itself. Names are 8.3, upper case.

| Request | Body | Unit does | Answer |
|---|---|---|---|
| `GET /PA.VER` | none | the root's `PA.VER` | the file, `application/json`, `no-cache`; 404 when the card has none |
| `POST /api/update/begin` | the new `PA.VER` | checks it is JSON with `app` "PowerAnalyzer", a `version`, 8.3 names and `INDEX.HTM` in the list (else 400 `"PA.VER: INDEX.HTM is not listed"`); deletes `UPD/` and creates it; writes `UPD/PA.VER` | 200 `{"ok":true}` or 4xx/5xx `{"ok":false,"error":"..."}` |
| `PUT /api/update/file/<NAME>` | the file's bytes | `NAME` must be in the staged `PA.VER` (else 400); writes `UPD/<NAME>`, computing size and sha256 as it writes | `{"ok":true,"sha256":"<hex>","size":N}` |
| `POST /api/update/commit` | none | checks every staged file's size and sha256 against `UPD/PA.VER`; on a mismatch answers it and changes nothing. Then writes `UPD/COMMIT.FLG`, copies each `UPD/<NAME>` over the root file, deletes root files the old `PA.VER` named and the new one does not, writes `PA.VER` last, deletes `UPD/` | `{"ok":true}` or 400 `{"ok":false,"error":"APP.JS sha256 mismatch"}` (the first mismatch) |
| `POST /api/update/abort` | none | deletes `UPD/` | `{"ok":true}` |
| `PUT /api/file/<NAME>.PAV` | one clip's bytes | not part of an app update: writes `UPD/<NAME>`, then `UPD/PUT.FLG`, then moves it over the root file. Only `.PAV` (else 400); 409 while an app update is staged. PC side: `firmware/main-h417/tools/send_file.py` | `{"ok":true,"sha256":"<hex>","size":N}` |

Rules:
- Power loss: at boot, `UPD/COMMIT.FLG` present means a commit was cut: the unit runs the swap again from `UPD/`
  (every step is a plain copy over, so running it twice is safe), then deletes `UPD/`. A `UPD/` without the flag is
  an unfinished upload: deleted at boot, the old web app stays. The same check runs when a card is put in.
- Files no `PA.VER` names (the firmware's own `FONTS.BIN`, clips) are never touched by an update.
- One driver: only the client that drives the unit may update (the address holding the driving SCPI session,
  `/ws/scpi` or port 5025). With no driver, any client may. An update in progress belongs to the client that sent
  `begin` until commit, abort or 60 s without a request. Everyone else gets 409 `{"ok":false,"error":"..."}`.
- `file` and `commit` without a `begin` answer 400. Any other method on `/api/update/*` answers 405.
- The card is shared with clips, font loads and the panel update. A page file that waits over 3 s for it answers
  503 with `Retry-After: 2` and the reason (`"SD card in use: clip"`). An update step waits as long as it takes.
- Slow clients: request headers must be complete 5 s after their first byte (else 408). A connection that takes
  nothing we send for 10 s is dropped, `/ws/scpi` and `/ws/stream` included.
- The PC checks each `PUT` answer's size and sha256 against its own file and aborts on a difference; after the
  commit it reads `GET /PA.VER` back and compares the version and file list.
- Writing the card is DMA and its completion event (firmware main rule); the HTTP answer for a `PUT` goes out when
  the file is on the card.

The mock (`serve-sd.mjs --card`) has three test hooks the firmware does not: header `X-Mock-Client` as the client
identity, `POST /mock/driver` to set the driver, and header `X-Mock-Cut: n` on commit to stop the process after n
files (a power loss mid-swap). It serves files with `max-age=31536000` (their links carry `?v=<hash>`), `INDEX.HTM`
and `PA.VER` with `no-cache`.

### One package for both

The desktop install carries the web app in its `webapp/` folder (the NSIS bundle copies the card image there), so
one signed patch updates the desktop app and the web app together. After the desktop app updates, its Updates dialog
shows the unit's web app beside the one it carries and offers "Update unit"; a small notice appears when the
connected unit's web app is older.

`/ws/stream6` (word `PACK` in `SYST:CAP?`): the frames of `/ws/stream5` packed, about 3 times smaller. Layout: `firmware/main-h417/src/net/Pack.h`. `ui/src/link/unpack.ts` makes plain frames of them.
