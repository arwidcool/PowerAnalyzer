# Web server on the unit: port 80, WebSockets, web app update (2026-12-21)

The firmware side of `app/docs/DEVICE-WEB.md`. Built and host-tested. Not flashed, nothing sent to the board.
`[V]` verified here, `[I]` inferred, `[HW]` needs the board.

## Design

**Card owner: V3F stays the owner.** It owns SDMMC, its interrupt and DMA, the font load, the clips and the panel
file. Moving the card to V5F would split one controller between two cores. V5F asks V3F for each file operation
instead, the same pattern as the existing `kReqFile`.

**Mailbox.** Layout "PA58" (`CFG_MBOX_MAGIC`). One new field, `disp.sd_io`: the address of `SharedSdIo` in V3F RAM.
`SharedSdIo` (`include/shared_mailbox.hpp`) holds one request (op, dir, dir2, 8.3 name, offset, length), its result
(res, size, got) and an 8 KB data buffer.
- Turns: while `ack == seq`, the request and the buffer are V5F's. It writes them, fences, bumps `seq`. Then they are
  V3F's until V3F writes the result, fences and sets `ack = seq`.
- V3F (`src/v3f/SdIo.cpp`) runs the operation with `v3f/FatW`, one block transfer per loop pass. The SDMMC interrupt
  wakes the loop.
- V3F starts a request only while the card is free: fonts loaded, no clip, no panel file, no card test. Those refuse
  to start while `SdIo::busy()`.
- V5F (`src/v5f/WebCard.cpp`) looks at most every 200 us (`CFG_WEB_IO_POLL_US`) and gives up after 5 s with IoError.
  The next request waits for the late ack. A V3F restart is picked up from `ack`.
- No tight poll on shared SRAM on either side. Written into `DATA/DUAL_CORE.md` section 0.

**Ops** (`net/WebStore.h`): stat, read, create, append, remove, move, mkdir, rmdir, in the root or `UPD`.
One user of the buffer at a time (take/give).

**Buffers.**

| What | Where | Size |
|---|---|---|
| 4 receive rings, 2 KB each | V5FNET, shared SRAM 0x20175D00 | 8 KB |
| 4 send rings, 4 KB each | V5FNET | 16 KB |
| `/ws/stream` send ring, lent to one connection (`Net::setTx`) | V5FNET | 16 KB |
| Connections, 2 `/ws/scpi` SCPI sessions, update state | DTCM | 8.9 KB |
| `SharedSdIo` with its 8 KB buffer | V3F data | 8.1 KB |
| FatW sector cache | V3F data | 2.5 KB |

V5FNET is a new 40 KB NOLOAD region in both linker scripts, taken from the top of V3F data. Reason: DTCM had 41 KB
free and these rings are CPU-only and not timed. `tools/size_budget.py` knows the region and the two 16 KB buffers.
`DATA/MEMORY_MAP.md` is updated.

## What is built

- **HTTP/1.1 on port 80** (`src/net/Http.cpp`, parser `src/net/HttpParse.cpp`).
  - GET and HEAD of the app files from the card root. Names are matched as 8.3 in any case. `?` and what follows are
    ignored. `/` is INDEX.HTM.
  - Content types follow the DEVICE-WEB table, plus FAVICON.ICO. Any other name gets 404: FONTS.BIN and clips are
    never served.
  - `no-cache` on everything, except a request carrying `?v=`, which gets `immutable`.
  - Keep-alive, `Expect: 100-continue`, Content-Length bodies. Chunked bodies get 501. Other methods get 405 or 501.
- **4 connections at a time.** A fifth SYN on port 80 is dropped, not reset (`Net::holdSyn`), and idle keep-alive
  connections are closed for it.
- **`/ws/scpi`**, text, one SCPI line per message, the same parser as port 5025.
  - The first page drives. A second page runs queries only: anything else gets `-203` in its error queue.
  - A HiSLIP lock holds the pages, as it holds port 5025.
- **`/ws/stream`**, binary. Each PAS1 frame is one message, built by the same code as port 5026 (stream logic
  refactored into `Services::Stream`). One at a time: a second gets 503.
- **Update** (`src/net/WebUpdate.cpp`): begin, file, commit and abort, as in the contract of 12-21.
  - SHA-256 is computed as the file arrives. Commit reads every staged file back from the card and checks its size and
    SHA-256 before it changes anything.
  - `UPD/DELETE.LST` holds the old files to remove. `UPD/COMMIT.FLG` is the commit point.
  - The swap moves the files to the root, PA.VER last, then deletes `UPD`. `boot()` finishes a cut swap, or drops an
    unfinished upload.
  - Codes as in the contract: 400 for no begin, an unknown file or a mismatch at commit; 405 for a wrong method; 409
    for anyone but the driver. Idle 60 s. Output and measurement are never touched.
- **Driver for update:** the first `/ws/scpi` page's address and every address on port 5025 or HiSLIP. With none of
  these, anyone may update.
- **FAT32 write** (`src/v3f/FatW.cpp`): create, append, read at an offset, remove, move between root and folder,
  mkdir, rmdir. Writes are ordered for power loss. No waits, one block transfer at a time.
- **Hashes** (`src/net/Hash.cpp`): SHA-1, SHA-256, base64, hex. The only table is K256, 256 B.
- **mDNS:** `_http._tcp` is not announced. With it the one-frame mDNS answer overflowed and the host name and VISA
  records were lost (seen in the net test). The page is reached by `poweranalyzer-xxxx.local`.

## Host tests

| Test | Result |
|---|---|
| `test/web_test.cpp` (MSVC, in `test/host_tests.bat`) | **1135 checks, 0 failed** [V] |
| `test/host_tests.bat`, all 14 host tests | **HOST TESTS PASS** [V] (`play_test` has an `SdIo::busy` stub) |
| `test/net/run.sh` (WSL, real Linux TCP on a TAP device) | **NET TEST PASS, 98 checks** [V], 23 of them new web checks |

`web_test` covers:
- **Hashes:** SHA-1 and SHA-256 FIPS vectors ("", "abc", the 448-bit message, a million 'a'), fed in 10 piece sizes;
  base64 RFC 4648 vectors; the RFC 6455 accept key `s3pPLMBiTxaQ9kYGzzhZRbK+xOo=`.
- **Names:** 8.3 names and content types.
- **HTTP parser:** paths, queries, lengths, double or bad lengths, chunked, versions, long lines, the upgrade
  headers, the query-only check.
- **WebSocket frames:** the RFC 6455 examples, fragments with a ping inside, 16-bit lengths, unmasked, RSV and close.
- **FatW:** on three formats (1, 8 and 64 sectors per cluster, with and without MBR), cross-read by the independent
  `Fat32` reader. An fsck checks cross-links, chain lengths, FAT copies and leaks.
- **Update:** refusals, another app's PA.VER, a corrupt file refused at commit, abort, a silent body (408), a full
  update.
- **Power cut at every block write:** one update is 170 block writes. 171 cuts gave 132 old app, 39 new app,
  **0 mixed**. At most 40 clusters leaked. The FAT copies differed after 18 cuts: FatW reads FAT 1, and every FAT
  driver has this window.

`net_test` web checks, all over real sockets against a FAT32 image in RAM:
- An update of 5 files (APP.JS 115,650 B) on one keep-alive connection, then commit.
- GET and HEAD, the content types, cache headers and 404s.
- A corrupt upload refused while the old app stays. Abort. 405 and 404 on update paths.
- The WebSocket handshake. `*IDN?` over `/ws/scpi`. The second page gets `-203`, then drives once the first closes.
  Ping and close.
- A second `/ws/stream` is refused. `/ws/stream` at 800.0 kSPS for 4 s: 1564 messages, every sample right, 0 lost.

Not run: the PyVISA part of `net_test`. pyvisa is not installed in this WSL, so the script prints `SKIP` there.
Installing packages was out of scope tonight.

## Build (`pio run -e main_v3f`, both cores) [V]

fw_rules clean on both cores. size_budget PASS on both. No warnings.

| | Before | After |
|---|---|---|
| V5F ITCM | 64.4 % | 74.2 % (97,288 B, 33,784 free) |
| V5F DTCM | 84.2 % | 87.6 % (32,528 free) |
| V5F image flash | | 77.9 % (204,084 B) |
| V5FNET | none | 40,960 of 40,960 B (full by design) |
| V3F code | 36.6 % | 51.5 % (31,792 free) |
| V3F data | 79.9 % of 447 KB | 90.5 % of 407 KB (39,596 free) |
| Mailbox | 232 B | 236 B |

## Needs the board [HW]

1. The card serves a request while the display runs: page load time for APP.JS. The host model gets 115 KB in
   0.01 s; the card does one 8 KB read per request.
2. The V3F loop is woken by the SDMMC interrupt. If it only runs on the 1 ms tick, one block transfer per ms gives
   about 0.5 MB/s for reads. [I]
3. An update on a real card, then a power cut during the commit and a reboot: the swap finishes.
4. No spill-over: the font load, clips and the panel file still work while the page is open.
5. A browser test (Chrome, Firefox): the page, both WebSockets, 6 parallel requests against 4 slots (the held SYN
   is sent again after about 1 s).
6. V5F reads and writes V3F RAM in `SharedSdIo` directly, as `kReqFile` already does. No D-cache on V5F
   (DUAL_CORE.md), so it is coherent. [I]

## Left (not done tonight)

- PyVISA checks in WSL (install pyvisa, pyvisa-py).
- Gzip, ETag, Range: not in the contract.
- CDC-NCM, below.

## USB network adapter (CDC-NCM), plan

Same pages and WebSockets over the USB cable, so `src/net` sees one more link:
1. **USB side** (`src/board/Usb`): an IAD with a CDC-NCM control interface (notification endpoint) and a data
   interface (bulk IN/OUT). NTB16 framing, NCM functional descriptor. Windows 10+, Linux and macOS have the driver
   built in. USB 2.0 HS first; USB 3.0 needs only other maximum packet sizes.
2. **Frames:** unpack the NTB into Ethernet frames for `Net::input`, and pack `Net` transmit frames into NTBs by DMA.
   No copy beyond the NTB buffer.
3. **Addressing:** the unit is a DHCP server on the link (a /30, for example 169.254.x.1 for the unit, .2 for the
   PC). `Net` gets a second interface or a second instance. Simplest: a second `Net` instance with its own slots,
   sharing `Services` through a link index.
4. **Tests:** the existing TAP test with the NCM framing in between (host), then the board.

Size: a session for the USB descriptors and NTB packing, a session for the second interface in `Net`, plus board
time.

## Review follow-up (12-21)

Findings 6 to 11 of `WEB-SERVER-review.md` fixed; 5 stays [HW] with a counter for the bench. The reviewer's four
fixes are kept (seq adopted on attach, idle time from the end of a request, header-count wrap, `s_resume`).

| # | Fix | Proof |
|---|---|---|
| 6 | V3F publishes `state` (queued, running) and `why` (clip, fonts, panel file, test, card not ready) in `SharedSdIo`. V5F's timeouts count only a card side that never queues a request (5 s) and one operation that runs over `CFG_WEB_IO_RUN_MS` (20 s); waiting in the queue is no error. A page file waiting over 3 s is taken back (`cancel`, V3F answers Cancelled without running it) and answered 503, `Retry-After: 2`, `"SD card in use: clip"`. Update steps wait as long as it takes; the update idle timer does not run while a step works. The card buffer (`WebStore::take`) is a first-come queue of 6 places with `position()`. | [V] web_test: update with a 70 s card wait on every 4th operation succeeds; queue order and leaving checks. [V] WSL: page file 503 with "clip" after 3.0 s, served after; update step waits 8 s, 200 |
| 7 | `parseVer` refuses a `PA.VER` without `INDEX.HTM`: 400 `"PA.VER: INDEX.HTM is not listed"`. Same rule in `app/scripts/serve-sd.mjs` and `app/docs/DEVICE-WEB.md`. | [V] web_test case. [V] `webapp-update.mjs` with cards from `make-webapp-version.mjs` (0.1.0 and 0.1.1 from `dist-sd`, in `D:/pio-build/web-agent/cards`) and `pa-unit.exe`: ALL PASS, new case "begin refuses a PA.VER without INDEX.HTM" |
| 8 | Boot check: `UPD/` without `COMMIT.FLG` is deleted (`stats().cleared`), with it the swap is finished. It runs at start and again each time a card comes (`SharedSdIo.cards`, `Port::cards`); it also ends any staging. | [V] web_test: one test each (uncommitted `UPD/` gone, app and fsck clean; committed `UPD/` swapped, `resumed` +1) |
| 9 | A panel file request that comes while a web operation runs is held, not answered busy (`Panel::fileWaiting`). SdIo starts no new web operation while it waits, so the panel goes next. | [I] V3F code, built; needs the board for a live check [HW] |
| 10 | Headers must be complete 5 s after their first byte (408). Stall = the peer frees no send ring space and the ring is not empty: after 300 ms a file send gives the card buffer back and re-reads from the block-aligned offset later; after 10 s the connection is dropped. Same 10 s limit on `/ws/scpi` and `/ws/stream`, so a stalled driver lets the next page drive. | [V] WSL: trickled headers 408 at 5.0 s; 4 non-reading GETs hold all slots, a new page is served after 11.2 s, all 4 dropped before their file was out; non-reading `/ws/scpi` driver closed, the next page drives after 9.1 s |
| 11 | `Net::peek` and `Net::skip`: the header and WebSocket parsers read 64-byte blocks, body bytes stay in the ring. | [V] WSL: every earlier web, WebSocket and stream check still passes |
| 5 | `loop` prints the longest V5F pass while port 80 is busy (`Http::busy()`), cleared with the others. | [HW] the bench reads it under page load |

Results:
- `web_test`: 1507 checks, 0 failed [V]. `host_tests.bat`: HOST TESTS PASS [V].
- WSL net test (`D:/pio-build/web-agent/net3.log`): NET TEST PASS, 106 checks, PyVISA SKIP (not installed); ws/stream
  800.0 kSPS, 0 lost [V]. The first run had 2 test-side FAILs (connect timeout 10 s below Linux's SYN retry, and
  re-reads that counted as progress); the second was a real fault and is fixed: stall is now measured by the peer's
  acks only.
- Build `pio run -e main_v3f` (`D:/pio-build/web-agent/build4.log`): SUCCESS, no warnings, fw_rules clean,
  size_budget PASS both cores [V]. ITCM 75.8 % (99,348 B, +2.0 KB), DTCM 32,356 B free (-172 B), V5F flash 78.8 %,
  V3F code 51.7 %, V3F data 90.5 % (39,596 free, `s_io` still 8256 B). Mailbox layout "PA59".
- Docs: `DATA/MEMORY_MAP.md`, `DATA/DUAL_CORE.md`, `app/docs/DEVICE-WEB.md` (INDEX.HTM rule, card wait 503, slow
  clients, boot on card insert).

Still needs the board [HW]: findings 5 and 9 live, and every web item already listed under the bench checks above.
Nothing flashed, nothing committed.

STATUS: DONE
