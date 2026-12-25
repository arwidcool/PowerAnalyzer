# Build report: recording report, reopen, drop, shortcuts, guide, what's new, agent access

Built in `ag-r/app` on 22 December 2026 against mockups 73 to 79. Demo data only. The unit was never contacted.

## 1. Recording report (73)

Works: Analysis > Recording report and Export > Report, HTML. One file with name, date, unit, set-up, run time, plot as SVG, mean, peak, charge, energy, lost samples, checks and selections. Copy puts it on the clipboard as text with tabs. Save as HTML writes the file. The preview is the file itself in a frame that runs no script.

Tested
- 8 unit tests: escaping in every field, no script, link or fetched file, totals, lost samples, gap and spike in the plot, axes, run time, file name.
- Browser, 4.17 s demo recording: charge 1.266 mC and energy 4.176 mJ, the same as the Readings pane. Mean times run time by hand gives 1.266 mC.
- Copy, Save as HTML and Export driven. File 78 kB, of which about 58 kB is the font. No console error. 1920, 1366 and 1024 wide.

Not tested: the desktop save dialog.

Differences from the mockup
- A selections table under the checks when the recording has selections. Asked for in the task.
- The plot shows the lowest and highest sample of each column, so a spike is never lost. The mockup shows one line.
- Export says "Whole record", because the report always covers all of it.
- With lost samples the plot has a red band there and a line says they are left out.

## 2. Reopen after a crash (74)

Works: at start the app asks about every recording the last run left: name, length, size, tick boxes, and one box for selections, checks and layout. Reopen opens the ticked ones in their old view. Discard asks again and says it cannot be undone. Escape keeps everything and asks at the next start.

Browser recordings now reach the disk as they come. Before, the file only existed after a normal stop, so a crash lost all of it. Writing runs in a worker. Nothing is cleared by age any more. A recording whose tab was closed is asked about after a day, unticked. A window never offers a file another open window uses.

Desktop: after a crash the unfinished recording and the ones that were open are offered. Discard deletes only the unfinished file. Finished ones are the user's own files in Documents and stay. The page can delete no other file.

A half-written file is cut at its last whole frame and a message says so. The length comes from the frames' own counters, so a long file is not read through first.

Tested
- 10 unit tests: files cut at 6 different places, header only, lost frames, counters that start over, the crash list, texts.
- Browser: Chrome killed 3.5 s into a recording. Next start offered 3.50 s, 8.5 MB. Reopen, second window, reload, untick, Discard, Keep, Delete, Escape and no selections all driven.

Differences from the mockup
- Ticks are orange, the app's colour. The mockup has the browser's blue.
- When nothing was being recorded the text is "PowerAnalyzer closed with recordings open."

Not covered: trigger captures and opened files that were never saved by the app. On a page without private storage, plain HTTP, there is nothing to reopen.

## 3. Drop to open (75)

Works: drop recordings, projects and CSV files on the main window or a graph or controls window. Several at once, parts are joined as in Open. A CSV with step rows opens in the sequence editor. A CSV with charge and volts is added to the batteries. Anything else gives "notes.txt not opened. Drop .pacap, .paproj or .csv files." The page never leaves for a dropped file.

Tested: 4 unit tests for file type, sorting and texts. Browser, with real file drags: one recording, two recordings with a text file, both CSV kinds, a broken CSV, a mixed drop, dragging away, and a drop on the graph's own window. The address never changed.

Difference from the mockup: while dragging it says "1 file", not the name and size. Browsers give those only after the drop. The name shows while the file opens.

Two projects dropped together are refused, because each one replaces what is open.

## 4. Own keyboard shortcuts (77)

Works: F1 lists every command with its key. Search by name or key. Click a key, press the new one. A clash names the other command and offers "Use here" or "Cancel". Clear, Reset per row, Reset all with one more question. Keys are kept in this browser or app, and are not part of a project. Menus, palette, tooltips, the key signs on Record and the status bar all show the new key. New command "Keep last 30 s" with no key of its own, as in the mockup.

Refused with a reason: Ctrl+W, T, N, Tab and their Shift forms in the browser. Alt+F4, Alt+Tab, Ctrl+Shift+Esc and the like everywhere. Esc, Enter, Tab and Ctrl+C, V, X, A are the app's own. In the browser, commands whose own key the browser keeps (Ctrl+W, Ctrl+N) say so in red.

Tested: 7 unit tests, also that a key never ends up on two commands. Browser: every button, a new key working and the old one not, after a reload too.

Differences from the mockup:
- "Held by another program" is left out. Knowing it needs a Windows call this workspace forbids (`unsafe_code = "forbid"`).
- Clear, Reset, Use here and Cancel are small words beside the key. The mockup shows no place for them.
- "Esc cancels." shows while a key is awaited.
- Reset all is grey until something is changed.

## 5. Guide (78)

Works: Help, Guide. Eight topics, arrow keys move between them. "Show me" closes the guide and puts an orange frame round the real control for 4 s, or until a click or a key. It opens the pane or tab the control is in. Connect has no button of its own, so the Instrument menu opens with its row framed.

Tested: unit test that every named control and command exists in the source and every text is within its length. Browser: "Show me" for all eight at 1920, 1366 and 1024 wide, 24 of 24 framed something at the right place.

Differences from the mockup: none I can see apart from the "new" outline.

## 6. What's new (79)

Works: one list in `ui/src/state/whatsnew.ts`. Shown once after an update, with every version since the last one run here, then only from the Help menu. Not on a first start. It waits for the reopen question. "Show after updates" is kept.

Tested: 5 unit tests for the version logic. Browser: first start, older version noted, second start, none noted, and ticked off.

Differences from the mockup:
- It says 0.1.0, not 0.2.0, because that is the app's version today. **When the version goes to 0.2.0, change that one number in `whatsnew.ts`.**
- "Keep last 30 s" says "Opens what you just saw in a tab." It opens a tab and writes no file.
- The desktop app says "Saved while it runs." for Record. It writes to Documents, not Downloads.

## 7. Agent access (76)

Works: Tools, Agent access. Off, Read only, Control, the command to copy, who is connected, Disconnect, and the last 50 calls with refusals in red. The menu row is grey in the browser: "Desktop app only."

`poweranalyzer.exe mcp` is the MCP server, in the new crate `crates/pa-mcp`. No second program was needed: the windowed exe talks over the pipes the agent gives it and returns before any window is made. Six tools: status, measure, record, compare, set_voltage, set_limit. It only carries calls. The app decides everything.

Rules, all in the app:
- Off until the user turns it on. **Before today the port was on from the start.** Python scripts now need it turned on first.
- Control is never stored. It ends when the agent leaves, the unit changes or the app closes.
- Voltage 0 to 15 V, limit 0 to 3 A, device limits and View only hold. Raw lines from the Python client in Control are checked against 15 V and 3 A too.
- After Disconnect the MCP server stays away until it is started again.
- A project can not turn it on.
- **There is no token in the app today**, so none was kept or added. The guard is as before: 127.0.0.1 only, no web page can connect, one agent at a time.

Tested:
- 6 Rust tests of the MCP server against a fake port: handshake, framing, bad messages, refusals, ping during a call, Disconnect, busy, no app.
- 10 Rust tests of the desktop side pass, also the Python client against the port.
- 6 unit tests for bounds, device limits, call texts and compare.
- The whole way, twice: scripted client, the built exe with `mcp`, a fake port on 47999, the app's page with demo data. Read only refused 5 V. Control set 5 V and 0.25 A. 16 V, a text, 5 V over a 3.6 V device limit and View only were refused. The second agent was refused. Control was gone after the agent left and after a restart.

Not tested: the real app window with a real agent. The link between `agent.rs` and the page was a stand-in in the browser test. Port 47810 was never used.

Differences from the mockup:
- The command shows the exe's full path. "poweranalyzer mcp" alone would not be found, the app is not on the PATH.
- An agent shows as connected from its first call, not from its start.
- With Control on, one more line says when it ends.
- One agent at a time, as before. A second one is told so.
- Record goes up to 25 s, because it is cut from the 30 s of raw samples held. It opens a tab and writes no file.

## All together

- Typecheck clean, 108 unit tests pass, 0 fail. Rust: 16 pass, plus the Python client test.
- `ui.mjs build` and `ui.mjs device` pass. The card image was built, not run.
- Light theme looked at for six dialogs at 1366 wide, dark at 1920. Graphite, slate and gray not looked at.
- Items 1 and 2 driven again at the end: no errors.
- Not tested: the desktop window itself (reopen, drop and shortcuts in WebView2), and Reopen at 1024 wide.

**Left in Downloads by my first test runs, before I blocked downloads:** `C:/Users/CIA/Downloads/capture-20261222-025444.pacap`, `capture-20261222-025501.pacap`, `capture-20261222-025516.pacap`. Demo data, 10.1 MB each. Not deleted, that folder is not mine.

## Files

New: `crates/pa-mcp/` (Cargo.toml, src/lib.rs, tests/server.rs). In `ui/src/shell`: AgentAccess.tsx, Guide.tsx, KeyEditor.tsx, RecReport.tsx, Reopen.tsx, WhatsNew.tsx, dropFiles.ts, keepLast.ts, keymap.ts. In `ui/src/state`: agentcalls.ts, crashlist.ts, dropkind.ts, guide.ts, recreport.ts, recstore.ts, recwrite.worker.ts, reopen.ts, whatsnew.ts. `ui/src/styles/files.css`. In `ui/tests`: agentcalls, crashlist, dropkind, guidenews, keymap, recreport.

`app/target` is build output, leave it out of the merge.

Changed: Cargo.toml, Cargo.lock, clients/poweranalyzer.py (two texts), src-tauri: Cargo.toml, src/agent.rs, src/desktop.rs, src/lib.rs. `ui/src/main.tsx`. In `ui/src/shell`: App.tsx, Dialogs.tsx, DockPanels.tsx, Legend.tsx, LiveView.tsx, Notices.tsx, Sequence.tsx, TabMenu.tsx, arcCommands.ts, commands.ts, coreCommands.ts. In `ui/src/state`: agent.ts, firstStart.ts, project.ts, record.ts, ui.ts.

STATUS: DONE
