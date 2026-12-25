# Review: web server, WebSockets, FAT32 write, web app update (2026-12-21)

An independent review of the work in `reports/WEB-SERVER-report.md`. Read: `src/net/Http.*`, `HttpParse.cpp`,
`Hash.*`, `WebStore.*`, `WebUpdate.*`, `src/v3f/FatW.*`, `SdIo.*`, `src/v5f/WebCard.*`, `include/pt.h`, and the
changes to `Net`, `Services`, `SdFile`, `SdTest`, `Play`, V3F `main`, `App.cpp`, the mailbox, `board_config.h`, both
linker scripts and `size_budget.py`. Checked against `AGENTS.md`, `DATA/MEMORY_MAP.md`, `DATA/DUAL_CORE.md` section 0
and `app/docs/DEVICE-WEB.md`. Nothing was flashed; the board was not touched.

`[V]` verified here (host test or build), `[I]` inferred from the code, `[HW]` needs the board.

## Summary

| # | Severity | Finding | State |
|---|---|---|---|
| 1 | blocker | A card error during the commit swap, then abort or a new begin: the root is left half old, half new for good | Fixed [V] |
| 2 | important | The 60 s update idle time counted from the start of a request, so a PUT over 60 s ended the update | Fixed [V] |
| 3 | minor | Header line count wrapped at 256: the request's "bad" mark was cleared, the empty line was eaten | Fixed [V] |
| 4 | minor | `WebCard` attach wrote `seq = ack`: after a V5F restart alone, V3F ran the stale request block again | Fixed [I] |
| 5 | important | V5F pass time with the web server busy is not measured; three spots can lengthen a pass | Left, [HW] |
| 6 | important | A clip, the font load or a slow card holds a web request past the 5 s timeout | Left |
| 7 | minor | A PA.VER without INDEX.HTM is accepted: after commit `/` is 404 | Left (contract) |
| 8 | minor | Boot does not delete an unfinished `UPD/` (contract says it does); boot check runs once | Left |
| 9 | minor | A panel firmware update fails with "display busy" while a web card operation runs | Left |
| 10 | minor | Slow or silent clients can hold all 4 slots and the card buffer | Left |
| 11 | minor | Byte-at-a-time `Net::read` from shared SRAM rings | Left (perf) |

Checked and found right: parser bounds, Content-Length, smuggling, path names, WebSocket frames, the turn rule's
fences, the V5FNET carve-out, FAT write order and FAT copies, the power-cut swap at boot, and that the update never
touches output or measurement (details at the end).

## Findings

### 1. Blocker: a stopped swap could be thrown away by abort or begin (FIXED)

`src/net/WebUpdate.cpp` `jobBegin` (line 432) and `jobAbort` (line 565) start with `Rmdir UPD`. If the swap in
`jobCommit` stopped on a card error (the 5 s `WebCard` timeout counts too) while the unit stayed on, `UPD/` still held
`COMMIT.FLG` and the files not yet moved, and nothing re-ran the swap until the next restart. Abort, or the next
begin, deleted `UPD/` and its flag. The root kept the files already moved (new) and the rest (old): a mixed app,
with no way back short of a PC.

Proof [V]: new `testSwapStopped` in `test/web_test.cpp`: a card error at every one of the 167 block writes of an
update, the unit kept running, then abort. Before the fix: **26 of 167 left a mixed app** (errors after write 131
to 156, the swap). After: 130 old, 37 new, **0 mixed**, and a later restart changes nothing.

Fix: `NOT_COMMITTED` (line 367): begin and abort first `Stat UPD/COMMIT.FLG`. Flag present: answer 503 "finishing
the last update first" and run the boot swap again (`s_resume`, `task()` line 728). Any card error other than
NotFound: 5xx, `UPD/` untouched. A swap that stops inside `jobCommit` also sets `s_resume` (line 555), so it is run
again at once from the card's own `UPD/PA.VER` and `DELETE.LST`, once the 500 answer is out. While it runs, GET and
update requests get 503 (`booting()`), as at boot.

### 2. Important: update dropped after a long PUT (FIXED)

`WebUpdate::task()` let the staging go 60 s after `s_updMs`, which was set only in `start()`. A PUT that took over
60 s (a big `ENGINE.WSM` on a slow card, or behind a clip) ended with staging already expired: the next PUT and the
commit got 400 "no update begun". The contract says 60 s without a request.

Proof [V]: new `testIdle`: one 20 KB file fed for 100 s. Before: "still staging" and "the next file is taken" FAIL.
After: PASS. Fix: `s_updMs = s_ms()` when a request ends (line 725).

### 3. Minor: header line counter wrap (FIXED)

`src/net/HttpParse.cpp` `reqLine`: `r.lines` is `uint8_t` and was incremented without limit. At 256 lines it wrapped
to 0: an empty line was then skipped as "before the request" (the request never ended), and the next line was parsed
as a request line, where a truncated line set `bad = false`. The 100-line limit was undone.

Proof [V]: two new checks in `testHttp` (255 header lines then the empty line; 256 with the last one long): both
FAIL before, PASS after. Fix: the count stays at 255 (line 57).

### 4. Minor: `WebCard` attach wrote the sequence (FIXED, [I])

`src/v5f/WebCard.cpp` attach set `s_seq = ack` and wrote `seq = s_seq`. If V5F restarts while V3F runs a request
(`seq != ack`), that write makes `seq` one behind V3F's `ack`; V3F then sees `seq != ack` and runs the old request
block again (an extra Append of a stale buffer, a Create that truncates). Fix (line 81): attach adopts `seq` and
writes nothing; `start()` then waits for V3F's ack as for any late answer. Trace through the turn rule only: no host
test covers `WebCard` (it uses `Hal`). Built [V].

### 5. Important: V5F pass time under web load not measured [HW]

Protection runs once per main loop pass (`App.cpp` comment), and acquisition plans 5.1 ms ahead
(`CFG_ACQ_FILL_AHEAD`). Three spots add to one pass:
- `parseVer` (`WebUpdate.cpp` line 208) parses up to 8 KB of JSON in one pass and is `PA_COLD` (flash). From flash
  one SCPI query once held the loop 10 ms (`MEMORY_MAP.md` line 92). Runs at begin, commit and boot resume.
- `hashSome` (line 401): SHA-256 over 2 KB per pass at commit. The report says about 60 us [I]; my estimate is
  100 to 250 us (32 blocks, buffer in shared SRAM) [I].
- Up to 4 x 256 header bytes and 4 x 512 WebSocket bytes per pass, one `Net::read` call per byte (`Http.cpp` lines
  237, 476).
Not changed. On the board: `loop` before and after a commit, and with 4 slots busy. If `parseVer` is long, make it
`PA_HOT` or split it per pass; cut `CFG_WEB_HASH_PASS` if the hash is.

### 6. Important: card users block web requests past the timeout

`SdIo::cardFree()` (`SdIo.cpp` line 31) starts a request only with no clip, panel file or font load running. A clip
can play for minutes: every page file and update step waits, and `WebCard` gives up after 5 s
(`CFG_WEB_IO_TIMEOUT_MS`): the page gets 500, an update step fails (and, before fix 1, a commit could be left mixed).
The stale request then runs when the clip ends. That is safe for the buffer: every update step does a card call
(which waits for the late ack) before it fills the buffer, and a file GET never writes it. Left as is; options:
refuse page files with 503 Retry-After while a clip plays, or interleave web blocks between clip reads.

### 7. Minor: no INDEX.HTM check

`parseVer` accepts a file list without `INDEX.HTM`. After commit the old `INDEX.HTM` is deleted (it is in the old
list, not the new one) and `/` answers 404. The update API still works, so the unit can be repaired from the desktop
app. `scripts/pack-device.mjs` always lists it. Left: requiring it changes the contract (owner decision).

### 8. Minor: boot check differs from the contract

`jobBoot` (line 578) finishes a committed swap, but a `UPD/` without the flag stays (contract: deleted at boot). It
costs card space until the next begin. Also the boot check runs once: a card inserted later with a cut swap is not
finished until a restart, or (after fix 1) until the next begin or abort.

### 9. Minor: panel update collides with web reads

`Panel.cpp` line 301: `kReqFile` answers busy while `SdIo::busy()`; `PanelLink` then ends the panel update with
"display busy, try again". A page loading files at that moment makes the panel update fail. No retry.

### 10. Minor: slow clients

- A request whose headers trickle (one byte every few seconds) keeps its slot: `lastMs` moves with every byte
  (`Http.cpp` line 242); only idle keep-alives are closed for a waiting SYN.
- A GET whose client stops reading holds the shared 8 KB card buffer for up to 10 s (`fileTask`, line 274): other
  GETs and update steps wait meanwhile.
- A `/ws/scpi` page that never reads stalls its own answers and stays the driver.
LAN instrument; left.

### 11. Minor: per-byte reads

`reqTask` and `wsTask` call `Net::read(slot, &b, 1)` per byte from rings in shared SRAM. Reading 64 B at a time into
a local buffer would cut the call cost. Performance only.

## Checked and right

- **HTTP parser**: line buffer bounded (`CFG_WEB_LINE`, overflow marked), path copied with a bound, Content-Length
  at most 9 digits (no overflow), two lengths that differ or a non-digit: 400. Any Transfer-Encoding: 501 and close.
  A body not read is never parsed as the next request: `next()` closes when `bodyGot < clen`.
- **Paths**: `name83` refuses `/`, `..`, empty names, over 8.3; no percent decoding; only app extensions served
  (FONTS.BIN, clips: 404); update file names are checked against PA.VER.
- **WebSocket**: unmasked, RSV, fragmented control, control over 125, continuation without a message, new message
  inside one, unknown opcodes: all refused (1002). 64-bit lengths over 2 GB refused. Ping inside a fragmented message
  handled. Close echoed with its code. Answers fit the ring (`CFG_SCPI_OUT` 1 KB, ring 4 KB).
- **Turn rule**: V5F writes fields, fences, bumps `seq`; V3F reads `seq`, fences, reads fields; result, fence, `ack`;
  V5F reads `ack`, fences, reads the result and buffer. V5F polls at most every 200 us; V3F once per loop pass,
  which ends in `__WFI`. `start()` refuses while V3F has the turn, so a late answer never overlaps a new request.
- **Memory**: V3F RAM now ends at 0x20175D00, V5FNET 0x20175D00 to 0x2017FD00, RETAIN at 0x2017FD00: no overlap.
  V3F's stack sits at the new end of its RAM. The loader uses 0x20100000 + 16 KB only before the images run.
  Build: V3F data 90.5 %, shared SRAM 86.4 %, V5FNET 100 % by design, size_budget PASS both cores [V].
- **FAT32 write**: order per operation as documented; FAT blocks go to every copy; FSInfo free count set to
  "unknown" before the first change; append adds clusters as end-of-chain, data, link, then size; a full card gives
  back what one append took; move replaces in one block and is safe to run twice; rmdir deletes each entry before
  freeing its chain. Power cut at every block write: 0 mixed (author's test, re-run [V]).
- **Update vs output**: `WebUpdate`, `WebStore`, `WebCard`, `SdIo`, `FatW` include nothing from `board/`, measurement
  or protection; only `/ws/scpi` reaches the instrument, through the same SCPI parser as port 5025, with `-203` for
  a second page. `Services::streaming()` is only printed (`Eth.cpp`).
- **mDNS**: `_http._tcp` removed; the contract does not ask for it.

## Tests run after the fixes

| Test | Result |
|---|---|
| `test/web_test.cpp` (4 new tests: header wrap, swap stopped with abort at every write, slow PUT idle) | 1479 checks, 0 failed [V] |
| `test/host_tests.bat`, all host tests | HOST TESTS PASS [V] |
| `test/net/run.sh` (WSL Ubuntu-24.04, copy of the tree on D:, G: is not mounted in WSL) | NET TEST PASS, 98 checks; PyVISA part SKIP (not installed) [V] |
| `pio run -e main_v3f` (build only, both cores, after all fixes) | SUCCESS, no warnings, fw_rules clean, size_budget PASS [V] |

Files changed: `src/net/WebUpdate.cpp`, `src/net/HttpParse.cpp`, `src/v5f/WebCard.cpp`, `test/web_test.cpp`.
Originals kept in `D:/pio-build/review-web/*.orig`. Not committed.

STATUS: DONE
