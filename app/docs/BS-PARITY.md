# BS-PARITY: BetterSPICE shell, set side by side with the PowerAnalyzer app

Written 2026-12-21 by a read-only study. Nothing was changed except this file.
Roots used below:

- BS = `C:/Users/CIA/Documents/BetterSPICE/` (`ui/src/...`, `src-tauri/...`)
- PA = `G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/app/` (`ui/src/...`, `src-tauri/...`)
- MOCK = `G:/Other computers/Main PC/Sebbe Module/SMU/mockups/pc-app/` (`board/*.html`, `app/app.js`)

Earlier research (`MOCK/research/betterspice-design-and-architecture.md`, `bs-structure-*.md`) is not repeated. Tokens, type
scale and voice rules live there. This file adds behaviour, exact CSS, line numbers and the gap list.

## 0. Findings that change the plan

1. PA `ui/src/styles/tokens.css`, `base.css` and `shell.css` are byte-identical to BS (diff is empty). But PA `main.tsx` imports only
   `tokens.css`, `base.css`, `app.css` (PA `main.tsx` lines 3-5). `shell.css` is never loaded. PA `app.css` (343 lines) re-draws menu,
   toolbar, dialogs and drop menus by hand and lacks most of BS's behaviour: no fly-outs, no keyboard menu navigation, no focus trap,
   no toasts stack, no resizers, no palette.
2. PA has one theme. `index.html` line 2 fixes `data-ground="dark"`. The five themes exist in `tokens.css` but nothing sets
   `data-theme` or `data-ground`, nothing saves the choice.
3. The unit's LCD home screen has NO wordmark (`firmware/main-h417/src/display/Home.cpp` draw(), lines 194-235: status pills,
   two readout cards, two tiles, soft keys, bottom tabs). The only PowerAnalyzer mark on the unit is the boot animation
   `SMU/marketing/boot-animation/boot.html` and its source `SMU/marketing/PowerAnalyzer.html` `h1.word`. Section 17 gives it exactly.
   PA already uses that wordmark in `app.css` `.mark` and `index.html` `#splash`. So the "same as the LCD" rule means: the wordmark of
   the boot animation, and the home screen's look (section 17.3).
4. BS has no custom tooltip component. Every tooltip is the native `title=` attribute (WebView2 shows it after about 500 ms, system
   style). Do not build a tooltip system. Copy the habit: every icon button has `title="Label (Key)"` and `aria-label`.
5. BS has no sound, no animation framework, no UI library. Preact + signals + plain CSS + Canvas2D (+ optional WebGL2 for traces).

## 1. App frame (grid)

BS `ui/src/styles/shell.css` lines 2-16, `ui/src/shell/App.tsx` lines 114-225.

```
.app { display:grid; height:100vh; width:100vw;
  grid-template-columns: var(--lib-w,312px) minmax(0,1fr) var(--side-w,340px);
  grid-template-rows: 34px 50px minmax(0,1fr) var(--dock-h,236px) 26px;
  grid-template-areas: "menu menu menu" "tool tool tool" "lib canvas side" "lib scope side" "status status status"; }
```

- Row heights: menu 34, toolbar 50, status 26. Dock 236 default. Library 312 (280 below 1600 px wide, 236 below 1100 px). Side 340 (320, 268).
- Width classes: `max-width:900px` hides the wordmark and the file name in the menu bar; `max-width:720px` hides the view switch.
- Modes add classes on `.app`: `m-analysis`, `m-split`, `dock-out`, and `hide-lib`, `hide-side`, `hide-dock` (lines 268-274). Hiding sets the track var to 0px.
- App class string: App.tsx line 166.
- Window title: `effect(() => document.title = docTitle + (docSaved ? '' : ' •') + ' - BetterSPICE')` (App.tsx line 90).
  PA equivalent: `"<capture or unit name> • - PowerAnalyzer"`.
- Theme attributes are set by one `effect` before any canvas redraw (App.tsx line 88): `data-ground`, `data-theme`, `data-vcolor` on `<html>`.
- A hidden `<span id="pane-live" class="sr-only" aria-live="polite">` announces the pane that Ctrl+F6 moved focus to (line 177).
- Body: `overflow:hidden`, `font: 13px Barlow`, `-webkit-font-smoothing:antialiased` (base.css lines 4-8).

PA now: `app.css` lines 13-19 fixed 300 / 340 / 236 px, `gridStyle()` from `Dock.tsx` overrides it (own dock system, keep it, see section 11).

## 2. Menu bar

BS `ui/src/shell/MenuBar.tsx` (394 lines), CSS `shell.css` lines 19-45 and 202-205, 282-286.

Structure: `<nav class="menu" aria-label="Main menu">`: wordmark (`.mark`), nine `.mwrap` buttons, `.right` (update pill, follow-AI pill, doc name, view switch).
Menus (line 236): File, Edit, View, Place, Simulate, Analysis, Tools, Examples, Help (Languages sits before Help).
PA menus (`Menus.tsx` line 19): File, Edit, View, Instrument, Capture, Analysis, Tools, Help. Keep PA's names.

CSS values:

- `.menu`: flex, gap 2px, padding 0 10px, border-bottom 1px `--rule`, background `--ground`, `z-index:30`.
- `.mbtn`: height 26, padding 0 10px, radius `--radius-surface` (2px), colour `--muted`, weight 500. Hover and `.open`: colour `--text`, background `--raised`.
- `.drop` (the menu panel): `position:absolute; top:30px; min-width:260px; width:max-content; max-width:calc(100vw-24px); max-height:calc(100vh-48px); overflow-y:auto; padding:4px 0; background:--surface; border:1px solid --rule; border-top:2px solid --accent; z-index:35`.
- `.drop button`: grid `18px 1fr auto`, gap 16px, min-height 30px, padding 4px 12px 4px 10px, left text. Hover or `.hi`: background `--raised`, `box-shadow: inset 2px 0 0 --accent`. `.ck` cell holds the check mark `✓` in `--accent-text`. `kbd` is right-aligned.
- Separator `.drop hr`: `border-top:1px solid --rule; margin:4px 0`.
- Disabled item: `button:disabled { opacity:.4; cursor:default }` (base.css line 12) with `title=disabledTitle()` giving the reason.
- Wide menus flow into columns: more than 18 items gives `.cols2` (600px, `column-count:2`), more than 36 gives `.cols3` (900px). Items and rules `break-inside:avoid`.

Behaviour (MenuBar.tsx):

- Click a `.mbtn` toggles it (line 316). Hover another `.mbtn` while one is open switches to it at once (line 317). No hover-open when none is open.
- Mouse down anywhere outside `.mwrap` and `.tool-more` closes (lines 334-338, window `mousedown`).
- Keys while a menu is open, window capture `keydown` (lines 340-371): ArrowDown / ArrowUp move focus between enabled items and wrap; ArrowLeft / ArrowRight switch to the previous / next menu and focus its first item (next animation frame); Enter / Space on an item click it; Esc closes (global command `escape`).
- A menu item click runs `onDone()` (closes) then `c.run()` (line 273).
- Fly-out submenus (lines 240-265): a command whose `menuPath` has three parts becomes a `▸` row. Opens on hover (mouseenter) or click, closes on mouseleave. Panel is `position:fixed`, `min-width:280px`, `z-index:40`, placed at the row's right edge, flips left when `right + 280 > window width`, top = row top - 6, clamped to the window. Keyboard: ArrowRight / Enter / Space on a `▸` row opens it and focuses the first item; ArrowLeft closes it and refocuses the row.
- Wide menu is shifted back inside the window after layout (`useLayoutEffect`, lines 306-312, 8px margin).
- F10 opens File and focuses its first item (command `view.menuBar`).
- Right side of the bar: update pill (section 14), doc name `title` + state text, view switch (`.viewsw`, 26px high, `button.on` = `--raised` + `inset 0 -2px 0 --accent`).

PA now (`Menus.tsx`): custom list, `onPointerDown` opens, `onPointerEnter` switches (lines 169-172). Esc closes (line 143). No arrow-key navigation, no focus on items, no `role="menu"`, no fly-outs, no accelerators from a registry (keys are hand-coded in `useEffect`, lines 149-161), items are `div`s not buttons, panel is a fixed 300px wide (line 175), disabled reasons appear as `title` (good, same as BS). The mockup menu (`board/12-menu.html`) is the layout spec for items; the behaviour comes from BS.

Accelerators shown in PA menus (current): F5 record, Ctrl+W close recording, Ctrl+O output off, A auto range, Ctrl+, settings, F11 full screen. Add through the registry (section 4).

## 3. Toolbar

BS `ui/src/shell/Toolbar.tsx` (224 lines), CSS `shell.css` lines 47-89.

- `.tool`: grid area tool, flex, padding 0 8px, border-bottom 1px `--rule`, `z-index:27`, `role="toolbar" aria-label="Tools"`. Inside `.tool-row` (flex 1, overflow hidden) holds groups.
- Group `.tg`: flex, gap 1px, padding 0 8px, `border-right:1px solid --rule`, height 32. `.tg.last` no border. `.tg.wide` gap 6.
- Icon button `.tb`: 34 x 32, radius 2, no border, colour `--muted`, grid-centred. Hover: `--text` on `--raised`. `.on` (active tool): `--on-accent` on `--accent`; hover `--accent-hi`. Disabled: opacity .4.
- Run button `.run`: height 32, padding 0 14px, background `--accent`, text `--on-accent`, weight 700, min-width 96, icon 16px + label. Hover `--accent-hi`. Disabled: `--raised` / `--muted`, opacity 1. Halted state: transparent with `inset 0 0 0 1px --danger`, `--danger` text.
- Readout `.read`: column, `small` 9.5px weight 500 tracking .14em upper `--muted`; value `.figure` 16px 600 tabular. min-width 92.
- Segmented `.seg`: height 30, 1px `--rule` border, radius 2; button `aria-pressed=true` = `--raised` + `inset 0 -2px 0 --text`. (BS toolbar uses `--text` underline in `.seg`, orange underline in `.viewsw` and dialog `.tabs`.)
- Simulate group `.simgrp`: 1px `--accent` border, label + two `.simfield` inputs (height 22, width 64, `--ground` background, 13px 600 tabular, focus border `--accent`) + `.simbtn` (orange text, left border `--accent`).
- Every `TB` button: `title = label + " (" + first hotkey + ")"`, `aria-label=label`, `disabled` follows `command.enabled()` (lines 30-35). Button runs `runCommand(id)`.
- Overflow (lines 166-202): every group has a `prio`. A `ResizeObserver` on `.tool-row` measures each group's width once, sums them, and while the sum exceeds `clientWidth - 46` it folds the lowest `prio` group into a "More" menu (`.tool-more`, `…` icon `more`, `.drop` right-aligned at `top:36px`). Groups with `prio: Infinity` never fold. Groups with `compact` forms (timebase, simulate) switch to the compact form before folding. Folded groups' commands are re-listed as menu rows via `MenuItems`, one separator per group. Back-fill restores smaller groups when room appears.
- The toolbar offers nothing a menu or key does not also offer: toolbar, menu, palette and key all call one command id.

Icon set (BS `shell/icons.tsx` lines 3-57): hand-drawn line icons on a 20 x 20 grid, `fill:none; stroke:currentColor; stroke-width:1.6; stroke-linecap:square; stroke-linejoin:miter`, default size 19 (16 inside `.run`). Paths are stored as one `d` string per name. About 55 names. PA `shell/icons.tsx` already copies the grid and adds `power rec zero edgel edger edgeb float` (27 lines). Missing from PA (needed by the BS-style shell): `new open save import undo redo cut copy paste rotate del search close check chevron more plus link download`. Copy the paths from BS and draw any extras in the same grid.

PA now (`App.tsx` `ToolBar()` lines 83-128): fixed groups (output button + state pill, Set / Limit fields, Voltage / Current readouts, Range seg, Zero, Record group, Trigger, Export icon, Settings). No folding: at 1024 px wide it clips. No `title` on most buttons. Not driven by commands. The group content follows the mockup and stays; the container behaviour (prio folding, More menu, `role=toolbar`, titles) is what is missing.

## 4. Command registry and palette

BS `ui/src/shell/commands.ts` (282 lines), `Palette.tsx` (78 lines), `coreCommands.ts` (387 lines).

Command record (lines 7-35): `id`, `label`, `hotkey` (display form, `"Ctrl+Y / Ctrl+Shift+Z"` lists alternates), `defaultHotkey`, `run`, `menuPath` (`"File/Save"`: first part is the menu, last part ignored, a middle part makes a fly-out), `group` (number: a separator is drawn when the number changes; decimals like 1.5 are used), `after`, `enabled()`, `disabledHint` (toast text when the key or palette runs it while disabled), `disabledTitle()` (menu row hover text), `checked()`, `scope` (`shell` | `editor` | `dialog`), `priority`, `keepFocus`.

API: `register(id, label, hotkey, run, menuPath, extra)`, `registerAll([...])`, `unregister`, `getCommand`, `allCommands`, `runCommand(id)` (checks `enabled`, toasts `disabledHint`), `menuCommands(menu)` (filter by first path part, sort by `group`, then move `after` entries), `hotkeyOf(id)`, `hotkeyParen(id)` (`" (Ctrl+S)"`), `commandsVersion` signal (bumped on any change; menus and palette read it to redraw).

Key handling `installHotkeys(isBlocked, isSuspended)` (lines 208-256): two window listeners, capture and bubble.
- `eventToHotkey` (159-175): `Ctrl` for Ctrl or Meta (not AltGr), `Alt`, then `Shift` only for letters, digits and named keys, key name `Space`, `Esc`, `Del`, letters upper-case.
- While a text field has focus, only `Ctrl+...`, `F1..F12` and `Esc` reach commands. Commands with `scope:'editor'` do not run from a field, except Ctrl+S, Ctrl+Shift+S, Ctrl+O.
- While a dialog or menu is open (`isBlocked`), only `priority` commands and Ctrl+K run.
- Browser reload keys (F5, Ctrl+R, Ctrl+Shift+R, Ctrl+F5) are `preventDefault`ed when no command takes them (line 193, 225).
- A command run from a text field blurs the field first, unless `keepFocus`.
- User rebinding: `keyOverrides` signal saved as pref `keys`; `setBinding`, `conflictsFor`, `reservedReason` (Esc, F1, Ctrl+Shift+R cannot be rebound). Shortcuts dialog (`KeyBindings.tsx`, 141 lines) lists every command by menu with Edit / Reset / Reset all and a search box (`.keys-q`, shell.css line 171). PA may leave rebinding for later, but the registry must not block it.

Palette (`Palette.tsx`, CSS `shell.css` lines 169-180):
- Opens with Ctrl+K (command `palette`, `priority:true`, toggles). Opens as a dialog via `Modal`.
- `.backdrop.pal-back`: `align-items:flex-start; padding-top:14vh`. Box `.pal`: `width:min(620px, 100vw-32px)`, `--surface`, 1px `--rule`, 2px top `--accent`.
- Input: height 48, padding 0 16px, 15px, border-bottom 1px `--rule`, transparent, placeholder "Search commands, parts, models".
- List `ul[role=listbox]`: max-height 52vh, padding 6px 0. Row `li[role=option]`: grid `1fr auto auto`, gap 12, min-height 36, padding 4px 16px. Selected row `.on`: `--raised` + `inset 2px 0 0 --accent`. Path text (menu name) 11px `--muted-on-raised`. Hotkey `kbd`. Disabled rows `.dis` have muted labels.
- Keys: ArrowDown / ArrowUp move and clamp (no wrap), Enter runs, mouse move selects, click runs, click on backdrop closes, Esc closes. Selected row scrolls into view (`block:'nearest'`).
- Empty query: last 5 run commands first under path "Recent" (pref `bs.palRecent`), then enabled commands in menu order (menu, group, registration), then disabled ones; capped at 60.
- Query: `fuzzyScore` (lines 261-282): exact substring scores `1000 - 2*pos - 0.1*len`; else subsequence with +15 for adjacent hits and +20 for word starts; disabled rows lose 40; `path + label` match loses 5; top 60.
- Running a disabled row toasts `whyNot(id)` or `disabledHint` instead (3500 ms).

PA now: no registry, no palette. `Menus.tsx` holds an `items()` switch of closures and a `SHORTCUTS` array. First task: one `commands.ts` (copy as is, drop `editor`-scope parts, keep `scope` field), register every menu item, toolbar button and key through it, then `MenuBar`, `Toolbar` and `Palette` read it.

## 5. Dialogs and modals

BS `ui/src/shell/Modal.tsx` (71 lines), CSS `base.css` lines 110-132, `shell.css` line 265.

Frame (all dialogs):
- `.backdrop`: `position:fixed; inset:0; z-index:40; background: color-mix(in srgb, var(--ground) 72%, transparent); display:flex; center; padding:16px`. Click on the backdrop itself (mousedown, target equals currentTarget) closes unless busy.
- `.dlg`: `--surface`, 1px `--rule`, `border-top:2px solid --accent`, radius 0, flex column, `max-width:calc(100vw-32px)`, `max-height:calc(100vh-32px)`. `shell.css` adds `resize:both; overflow:hidden; min-width:360px; min-height:220px` (drag the bottom-right corner).
- `.dlg-h`: padding 16px 22px 12px, gap 14. `h2` 20px 700. `.x` ("Esc to close") right-aligned 12px `--muted`.
- Body `.about-b` (padding 4px 22px), `.tabs` row (padding 0 22px, gap 18, tab button height 38, active `inset 0 -2px 0 --accent`), `.steps`.
- `.dlg-f`: padding 10px 22px, `border-top:1px solid --rule`, flex gap 10, `.grow` pushes buttons right. Order: secondary buttons, then primary last (`btn2 pri`).
- Buttons `.btn2`: height 36, padding 0 14px, 1px `--rule`, radius 2, transparent, weight 600; hover border `--muted`; `.pri` orange fill with `--on-accent` text, hover `--accent-hi`; `.sm` height 28, 12px.
- Roles: the box has `role="dialog" aria-label="..."`; `Modal` adds `aria-modal="true"`.

Behaviour (`Modal`):
1. On open, remember `document.activeElement`.
2. Focus the first visible text field (not checkbox, radio, file), else the primary button (`.btn2.pri` or `[data-primary]`), else the dialog itself (`tabIndex -1`). A dialog that already focused its own field is left alone. A `MutationObserver` re-runs this when a lazy dialog appears.
3. Tab and Shift+Tab wrap inside the dialog (capture `keydown` on the host).
4. Enter outside textarea, button, select, link and checkbox clicks the primary button (`setTimeout` 0 so a number field commits first, skipped when `defaultPrevented`).
5. On close focus returns to the opener unless something else took it, else to the canvas.
6. Esc closes: the global `escape` command (App level) closes the open dialog. A text field handles Esc first (cancels its edit); the dialog closes only if the field lets the key through (commands.ts lines 236-244).
7. A dialog is one signal: `dialog = signal<DialogId|null>`; `openDialog(id)` also closes any menu; App renders `{dialog.value==='x' && <Modal><X/></Modal>}` (App.tsx lines 179-206). One dialog at a time. A crash prompt (`CrashPrompt.tsx`) renders over every other dialog.
8. Busy dialogs (update download) ignore backdrop clicks and hide the "Esc to close" hint.

Sub-pieces: `InterfaceSizeDialog` is a small dialog near the top with a transparent backdrop (`.backdrop.clear`, padding-top 96) so the window stays visible while the slider moves (shell.css lines 379-387).

PA now: `.back` is `position:absolute; inset:0` inside `.win` (`app.css` line 188), has no focus move, no Tab trap, no Enter-primary, no focus restore, no `role="dialog"`, no resize handle. Esc is handled by ad-hoc window listeners in `Menus.tsx` line 158 and `Settings.tsx` line 57. About and Shortcuts boxes are inlined in `Menus.tsx` (lines 189-202). Fix: copy `Modal.tsx`, change `.back` to `.backdrop` (position fixed), give each dialog `role="dialog"`.

## 6. Toasts, busy note, banners

BS `state/ui.ts` lines 115-185, `App.tsx` lines 210-222, `base.css` lines 76-91.

- API: `showToast(text, ms=2400, {kind, action, link})`. Kinds `info` (default), `ok`, `warn`, `error`; kind is guessed `error` when text matches `failed|cannot|could not|error|refused|not found`.
- Duration: `max(ms, min(10000, 1000 + 45 * chars), action ? 6000 : 0)`.
- At most 3 on screen, oldest dropped. The same text and kind while still up restarts that toast's timer instead of stacking.
- Pause on hover (`onMouseEnter` pauses, `onMouseLeave` resumes with at least 1200 ms), click dismisses. A toast may carry one `.btn2.sm` action (Undo) or link.
- Position: `.toasts { position:fixed; bottom:34px; left:16px; z-index:90; display:grid; gap:6px; max-width:min(520px, 100vw-32px) }`. Newest at the bottom. `role="status" aria-live="polite"`.
- `.toast`: flex, gap 10, padding 8px 12px, `--surface`, 1px `--rule`, `border-left:3px solid --info` (`.ok` `--ok`, `.warn` `--warn`, `.error` `--danger`), radius 2, weight 500, `cursor:pointer`.
- Every toast is also logged to the Activity list (`logActivity('notice', text)`) so it can be read again.
- Busy note: `.busy-note` fixed centre at 40% height, spinner 18px (2px `--rule` ring with `--accent` top, `simspin .8s linear infinite`), for long opens. Banners (`.lq-banner`, `.lk-banner`): full-width strips above the canvas, 12px, `border-bottom:1px solid --warn` (or `--accent`), background `color-mix(in srgb, --warn 12%, transparent)`, bold lead word, optional `.mini-btn` (height 24, 12px 600, 1px `--rule`).
- Held-key notice and report progress cards are `position:fixed` cards with a 3px left colour bar and `box-shadow: 0 6px 24px rgba(0,0,0,.35)`. Only these two use a shadow; the brand says no shadows elsewhere.

PA now: `.toast` exists in `app.css` lines 183-185 (absolute, centred, `box-shadow: inset 3px 0 0` for the bar). There is no `showToast`, no stack, no timers. Errors are shown inline (`lastError` in the status bar, `openErr` in the tab strip).

## 7. Themes and switching

BS `state/ui.ts` lines 38-81, `styles/tokens.css`, `App.tsx` line 88.

- Five ids: `dark`, `graphite`, `slate` (dark base), `gray`, `light` (light base). Each has `base`. `theme = computed(base)`.
- Applied as `<html data-ground="dark|light" data-theme="<id>" data-vcolor="standard|design">`. Plain Dark sets `data-ground="dark"` and `data-theme="dark"` (no CSS selector for it).
- Saved in `localStorage["bs.view"]` as JSON `{theme, themeId, vcolor, look}` by one `effect`. First run reads it; automated runs (`navigator.webdriver` or `?e2e`) ignore it.
- Commands: `view.theme` (Ctrl+Shift+L, next theme in order Dark, Graphite, Slate, Gray, Light), one menu row per theme under `View/Theme/<name>` with `checked`, and `view.vcolor` (Ctrl+Shift+K).
- Canvas colours read tokens, never constants: `getComputedStyle(html).getPropertyValue('--scope-bg')` etc., cached per theme (`colourCache` in WaveView.tsx line 112, cleared when `themeId` or `voltageColours` changes; the draw key includes `themeId.value`). Every canvas redraws on theme change.
- Tauri window: `tauri.conf.json` has `backgroundColor:"#0D0D0D"` and `theme:"Dark"` so the first paint is dark.
- `prefers-reduced-motion` forces 1 ms transitions (tokens.css last rule).

PA now: tokens contain all five themes. Nothing selects them. `plot.ts` reads tokens through `css()` at every draw (no cache, fine) so it will follow a theme once `themeId` triggers a redraw (add `themeId.value` to the draw effect deps). `index.html` hard-codes `#0D0D0D`/`#F2F2F2` in the splash (fine, the splash is always dark).

## 8. Fonts

BS: `ui/public/fonts/` (woff2 files, `fonts.css`), linked from `index.html` line 8 `<link href="/fonts/fonts.css">` so the splash and first paint have Barlow. Files: Barlow latin 400/500/600/700/800 and latin-ext 400-800, JetBrains Mono latin 400/500. `font-display: swap`. Canvas drawing uses `'500 10px Barlow, sans-serif'` etc.

PA: `ui/src/assets/fonts/` (same latin files, no latin-ext), imported in `main.tsx` line 2 (bundled by Vite, so hashed and loaded after JS). `plot.ts` lines 12-17 bumps `fontTick` when `document.fonts.ready` and `loadingdone` fire so canvases redraw with the real face. Good. Missing: latin-ext files (needed for German names like "Zähler"; copy `barlow-latin-ext-*.woff2` and add the `unicode-range` blocks from BS `fonts.css`), and a `<link>`/preload so the splash and first frame use Barlow without a flash (for the SD-card web build, 8.3 names make hashed names a problem: keep fonts in `public/` or `assetFileNames` mapped as `pack-device.mjs` already does).

## 9. Scrollbars, forms, focus

BS `base.css`:
- Scrollbars (lines 23-26): `::-webkit-scrollbar {width:8px; height:8px}`, thumb `--rule` pill radius, transparent track and corner. No Firefox rule. Same file exists in PA (identical `base.css`), so scrollbars already match.
- Focus ring (line 14): `:focus-visible { outline:1px solid var(--focus); outline-offset:-1px }`. `--focus` = `--accent` (`--accent-text` on light grounds). Inside resizers the 7px handle gets a tinted fill instead (shell.css line 260). Inputs additionally switch `border-color:--accent` on `:focus` (`.input`, `.srch input`, `.simfield`).
- `button:disabled {cursor:default; opacity:.4}`. `[hidden]` always hides. `button {cursor:pointer}`.
- `.input`: height 30, 1px `--rule`, radius 2, `--ground`, padding 0 8px, no outline. `select.input` padding-right 4px. `.srch`: wrapper with icon at `left:9px` and `kbd` hint at `right:8px`, input height 34 on `--surface`.
- `.chip` (filter and toggle): height 22, padding 0 9px, pill radius, 11px 500, 1px `--rule`; `.on` orange fill with `--on-accent`.
- `.pill` status chip: height 26, pill radius, 12px 500, 7px dot (`--ok`, `i.off` `--faint`, `i.err` `--danger`).
- `kbd`: 10px 600, min 18 x 18, border `--rule`, radius 2, `--muted` on `--ground`.
- Native range and checkbox: `accent-color: var(--accent)` (inspector sliders height 18, no custom track). No custom toggle switch, no custom select arrow in BS. PA's `.tog` (toggle) and `.dd` (drop-down) are mockup parts, keep them.
- Engineering number field `EngInput.tsx` (166 lines) is the one rich control: shows "200 ms" idle; accepts `200m`, `0.2`, `1u`, `4k7`, `1meg`; Enter applies, Esc restores, Tab applies and moves on; ArrowUp / ArrowDown step (Shift finer, Ctrl a decade; PageUp / PageDown next preset); wheel over the field steps it (`wheelStep.ts`: 1-2-5 sequence, Shift fine, Alt x10); `validate(v)` returns a reason string shown while typing. `wheelNumbers.ts` installs the wheel behaviour on every slider and number field and shows a small ring badge. PA `Fld` (App.tsx lines 61-80) is Enter / Esc only: no arrows, no wheel, no SI input parser, no validation text.
- Unit and number formatting: `shell/format.ts` `eng(value, unit, digits)` with thin-space (`TS`) between number and unit, prefixes from p to G, true minus U+2212. PA has its own `format.ts` (53 lines, `eng`, `engParts`, `hms`, `span`, `parseSpan`); compare before merging.

## 10. Context menus and right click

- Global: `document.addEventListener('contextmenu', ..., true)` in BS `main.tsx` lines 20-24 blocks the browser menu everywhere except text inputs, textareas and contenteditable (but not range, checkbox, radio, button inputs). PA `main.tsx` line 11 blocks it everywhere except input and textarea, in the bubble phase (a menu may already be under the cursor on Windows; use capture as BS does).
- App context menu `.ctx-menu`: `position:fixed; z-index:60; min-width:300px; max-height:calc(100vh-16px); overflow-y:auto`, reuses `.drop` look. Parts: `.ctx-h` section header (10px 500 tracking .14em upper `--muted`), `.ctx-note`, `.ctx-hint`, disabled `--faint`. Opens at the pointer, clamps to the window, closes on any outside mouse down or Esc. Tab strip: right click, the Menu key or Shift+F10 on a tab opens a tab menu (`DocTabs.tsx`: close, close others, close all, rename).
- PA should use it on: live plot (copy value, copy image, hold, log I), tab (close, close others, rename), readings (copy), channel rows (show or hide).

## 11. Panels, resizers, dock

BS `shell/Resizer.tsx` (97 lines), `shell.css` lines 247-263.

- Resizer is a 7px invisible strip just inside a pane edge (`.rsz-left|right` width 7 `col-resize`; `.rsz-top|bottom` height 7 `row-resize`), `z-index:26`. A 2px `--accent` line fades in (`opacity .15s`) on hover, drag (`.on`), or keyboard focus. `role="separator"`, `aria-orientation`, `tabIndex 0`, `title="Drag to resize <name> · double-click to reset"`.
- Drag: pointer capture; moves are batched in `requestAnimationFrame`; sets a CSS variable on `<html>` (`--lib-w`, `--side-w`, `--dock-h`, `--split-h`, `--wave-read-w`) and fires `resize` so canvases and the toolbar re-measure; `body.resizing-x|y` forces the cursor and disables selection. Release saves to `localStorage["bs.layout"]` only if the size changed.
- Double click resets (variable removed). Arrow keys nudge 16 px (Shift 64).
- Clamps (`fitted()`): library and inspector at most 45% of the window, canvas keeps at least 320 px (the two shrink in proportion), minimum 200 (library) and 260 (inspector); dock height between 90 and window height - 260. A saved size larger than the window is applied clamped and returns when the window grows (window `resize` listener re-applies).
- `View > Reset pane sizes` clears all.
- Hiding: Ctrl+B library, Ctrl+Shift+B inspector, Ctrl+J dock (`hiddenPanes`, saved in `bs.panes`). Ctrl+F6 / Ctrl+Shift+F6 cycle the pane that holds focus and announce it in `#pane-live`.
- Dock header `.scope-h`: height 38 (grid row), tabs `.stabs` (gap 16, button height 37, active `inset 0 -2px 0 --accent`), right-aligned `.r` tool buttons (30 x 28). Tabs wider than the dock scroll with `ScrollTabs.tsx` (22px arrows at the side with more). Container queries at 1000, 880 and 760 px drop labels to icons, hide the legend, shrink gaps.
- Pop-out: `popout.ts` moves the dock into its own OS window (`Popouts`, `.app.dock-out` collapses the row, pop-out window label not `main`, closed with the main window in `desktop.rs on_window_event` lines 599-613).

PA now: own system in `Dock.tsx` (196 lines): each of three panels is `dock | rail | float`, fly-outs from a rail, floating windows with drop targets, saved in `localStorage` (`Dock.tsx` lines 26-46). This follows mockup round 7 (screens 31-33) and goes beyond BS; keep it. Gaps: no drag resizers at all (fixed `SIZE = {lib:300, side:340, dock:236}`), no keyboard pane cycling, no Hide shortcuts, no min-size clamping against the window. Add `Resizer` (copy as is) on the three docked panels, write the sizes to the same CSS variables, and let `gridStyle()` read them.

## 12. Status bar

BS `StatusBar.tsx` (90 lines), CSS `shell.css` lines 148-167.

- `<footer class="status">`: height 26 (grid), flex, gap 22, padding 0 14, `border-top:1px solid --rule`, 11px `--muted`, `white-space:nowrap`. Values `<b>` are `--text` 600 tabular.
- Left readouts (`span`, each with a `title` that explains it), optional ones carry `.opt` (hidden below 1180 px wide, `.opt-wide` below 1365 px, all spans hidden below 960 px except the buttons). Readout spans shrink with ellipsis; the right-side buttons never shrink (`.diag`, `.f1-hint {flex:none}`).
- `Diagnostics` button (`.diag`): shows red `.count` pill (min 18 x 16, `#D62323` white 10px 700) for errors and amber for warnings, or `<b>none</b>`. Click runs `view.diagnostics`.
- `.grow` spacer, then a key-hint line (`.hint-keys`: "Space run · F5 simulate · ... Ctrl+K everything", hidden below 1600 px) which turns into the active tool's instructions (`.tool-on`, `--text` 500) while a tool is active ("Wire: click to start ... Esc stops"), then `F1 help` button (`kbd` + word).
- All hint keys are read from the registry (`hotkeyOf`), so a rebound key shows in the bar.

PA now (`App.tsx` `StatusBar` lines 252-272): the right cluster, Link / Stream / Live / Record / Buffer / Lost / Range / Faults / Render. Lost count and faults use inline `color:var(--danger)` (fine). Missing: `title` on each readout, responsive hiding (`.opt` classes), a Diagnostics or Faults button with count pills, tool hint, hotkeys from registry. `F1` shows but opens nothing.

## 13. Error boundary, bug report, logging, crash recovery

BS:
- `shell/ErrorBoundary.tsx` (`PanelBoundary`): class component with `getDerivedStateFromError`; on catch it logs `console.error("[name] message")` and calls the sink (App sets it to push the message to the Console panel as an error). It renders `.panel-error` (grid, gap 6, padding 14, 12px `--muted`; `b` in `--warn` 13px: "<Panel> stopped after an error"; message in monospace, first 200 chars; "The rest of the window keeps working."; `.btn2.sm` "Reload panel", which remounts the panel with a new key). One boundary around the whole window (`.panel-error-window`: `position:fixed; inset:0; padding:40px; background:--ground`) and one around every panel (Library, Inspector, Measurements, Analysis, Dock). PA has a single 12-line `ErrorBoundary` around the app that offers a full page reload.
- Report a problem (`ReportProblem.tsx`, `reportSend.ts`, `bugreport.rs`): a dialog where the user writes what happened and sees exactly what Send would send (version, system, diagnostics text; the circuit file, a screenshot and a contact address only if ticked, all off at open). Nothing is sent by opening the dialog. Only the Send button sends, once. The desktop app sends from Rust (`send_report` command, 16 lines in `bugreport.rs`, uses `bs_update::bugreport::send`) so the page CSP stays closed. Copy and "Open the issue page" are the ways that send nothing.
- Logging (`src-tauri/src/desktop.rs` lines 53-69, 82-90): `log_line(msg)` writes to stderr and appends `"<timestamp> <msg>"` to `%APPDATA%/BetterSPICE/betterspice.log`; at over 1 MiB it renames to `betterspice.log.old`. `log_panics()` installs a panic hook that logs the thread name and text (the release app has no console). Startup timings are logged (`lib.rs` line 258). `last_panic_note()` appends the real panic text to a crashed worker's error.
- Crash recovery: `note_start()` / `note_clean_exit_in()` mark each run; an unclean previous exit raises the `CrashPrompt` dialog on the next start ("reopen unsaved work or start fresh", `CrashPrompt.tsx`). Autosave copies live in the config folder; File > Recover unsaved circuits.
- Diagnostics panel and `diagnostics.ts`/`diagnosticsText.ts` build the text that the report and "Copy diagnostics" use.

PA now: none of the above. `src-tauri/src/lib.rs` is 118 lines (single-instance only). PA's equivalent of "unsaved work" is a running recording (`state/record.ts`): the crash prompt should offer to open the partial `.pacap`.

## 14. Update UI and packaging

BS update UI (`shell/Updates.tsx`, 241 lines; Rust `src-tauri/src/update.rs`, 828 lines; crate `crates/bs-update`). Another agent owns PA's update; this section is the BS reference they copy.

What the user sees (states of `step`, line 16-21):
1. Two seconds after the window shows (`startUpdates`, line 101: `setTimeout(check(true), 2000)`), a quiet check runs (`update_check {quiet:true}`) if "Check for updates automatically" is on (pref `bs.update.auto`, default on). Nothing shows when there is no newer version.
2. If there is one, the menu bar shows the pill `Update 1.2.1` (`.update-pill`: height 22, padding 0 10px, radius 11, 1px `--accent` border, `--accent-text`; hover fills `--accent`, text `--on-accent`). Click opens the dialog.
3. Dialog "Updates" (`.dlg.update`, width `min(560px, 94vw)`): `found`: "BetterSPICE 1.2.1 is ready (date). You have 1.2.0." + release notes list (`.update-notes`, max-height 240, scrolls) + one line on what is downloaded (patch: only what changed; setup: full installer). Buttons: Close, **Update** (or "Download and open setup").
4. `work`: "Downloading 12.3 MB of 40 MB · 31 %" (percent rounded down, held under 100), a 4px bar (`.update-bar`, `--rule` track, `--accent` fill, width transition 150 ms linear; indeterminate sweep animation `an-sweep 1.2s` when the total is unknown, e.g. "Checking the signature and the files…"), "You can keep working: nothing changes in the open app until it starts again." Only Cancel (download stage). Backdrop clicks are ignored while busy.
5. `restart`: "<message>. Start BetterSPICE again to use it. If you have unsaved work, it asks first." Buttons Close, **Restart now** (`update_restart`).
6. `none`: "You have the newest version (x)". `error`: red `.update-err` sentence with a capital and full stop (`sentence()` helper). `checking`: "Asking the releases server…".
7. `patch`: Help > Install patch file opens a file dialog (`patch_pick`), shows file count, size, notes and a refusal reason if it does not fit; "Install patch".
8. `back`: "Go back to <previous>" explains the manual way (a patch only goes forward) and opens the release page.
9. After a restart, a toast "Updated to x (from y)" (8 s) or, if an update was cut off, "An update to x was cut off: the earlier version was put back" (`recover_at_start`).
10. Footer always has the checkbox "Check for updates automatically" left and buttons right.
- First run: `UpdateNote.tsx` on the Welcome card says what the check sends. "What's new" dialog (`WhatsNewDialog.tsx`, `whatsnew.ts`, key `bs.whatsnew.seen`) shows once after the version changes and from Help.

Rust side commands (update.rs): `update_status`, `update_check`, `update_install`, `update_cancel`, `patch_pick`, `patch_info`, `patch_apply`, `update_restart`, `open_release_page`; event `update://progress {stage, done, total}`; staged files are applied with rollback (`recover_at_start` puts the old files back when a start finds a half-applied update); signature check with a trusted public key.

Packaging (BS `src-tauri`):
- `tauri.conf.json`: `productName`, `version`, `identifier "app.betterspice.desktop"`, window label `main` with `"create": false` (the window is built in Rust, `create_main_window`, hidden; `restore_window` sets size and position, then `show()`, so it never appears centred and jumps), `width 1600 height 1000 minWidth 1024 minHeight 640 center true`, `backgroundColor "#0D0D0D"`, `theme "Dark"`, `dragDropEnabled false`, `additionalBrowserArgs` for WebView2, a closed CSP (lines 30-33) with the `bslive` scheme.
- `bundle`: `targets ["nsis"]`, `icon` list (`32x32.png`, `128x128.png`, `128x128@2x.png`, `icon.icns`, `icon.ico`), `fileAssociations` for `.bsc`, `.bspart`, `.bssym` (name, description, role Editor, mimeType), `shortDescription`, `longDescription`, `category`, `copyright`, `publisher`, `resources` map (examples, parts, manual PDF, file-type icons), `windows.webviewInstallMode {embedBootstrapper}`, `windows.nsis {installMode currentUser, displayLanguageSelector false, installerIcon, headerImage installer/header.bmp, sidebarImage installer/sidebar.bmp, installerHooks installer/installer-hooks.nsh, compression lzma}`.
- Variant overlays: `tauri.bundle.json` (adds sidecar `externalBin`), `tauri.full.json`, `tauri.update.json`, `tauri.linux.conf.json`, `tauri.macos.conf.json`, `tauri.ti*.json`.
- `capabilities/default.json`: `core:default`, `core:event:default`, `core:window:default`, `dialog:default`, `core:webview:allow-set-webview-zoom`.
- Installer art in `src-tauri/installer/` (`header.bmp` 150 x 57, `sidebar.bmp` 164 x 314 are the NSIS sizes), `installer-hooks.nsh`, `installer-images.json`.
- Window state (`desktop.rs` lines 261-317): file `%APPDATA%/BetterSPICE/window.json` = `{x,y,w,h,maximized}`. Saved on `CloseRequested` (before the unsaved-changes prompt) except in browser mode. Not saved while minimized (Windows reports a minimized window as not maximized); not overwriting x,y,w,h while maximized. Restore refuses a rectangle that is not on a monitor (`on_screen`: width at least 400, height at least 300, the top 40 px and the centre inside a monitor) and keeps the centred default. Unit-tested (lines 786-798).
- Close with unsaved changes: native dialog "Unsaved changes" with Save / Don't save / Cancel (`desktop.rs` lines 615-650). PA equivalent: "A recording is running. Stop and save it?" before close.
- Single instance: `tauri_plugin_single_instance` hands files from a second launch to the running window.

PA now (`src-tauri/tauri.conf.json`): same window values and a closed CSP (scheme `palive`). Missing: `create:false` + hidden build + `restore_window`; `window.json`; `icon` list beyond `icon.ico`/`icon.png` (needs 32x32, 128x128, 128x128@2x, icns for later); `fileAssociations` for `.pacap`; `publisher`, `copyright`, `longDescription`; `webviewInstallMode`; NSIS header and sidebar images, hooks; `resources`; version still `0.1.0`. `lib.rs` (118 lines) has no commands for update, patch, window state, log or report. `UpdatePanel` returns `null`.

## 15. About box, splash, start screen

- About (`HelpDialogs.tsx` lines 137-158): `.dlg.about`, header "BetterSPICE" + "Esc to close". Body: one paragraph of what it is, a website line with link, then a version table (`Version`, `Engine`, `ngspice`, `WebView2`, `Tauri`, `System`, `Settings and parts` path; selectable text, 12px muted, `userSelect:text; wordBreak:break-all`; rows with no value are skipped). Footer: Close (primary). Contact dialog beside it: four mail addresses each with Copy, and "Report a problem…". Source of values: Tauri command `app_info`.
- PA About (`Menus.tsx` lines 194-197): 4 rows (App, Build, Unit, Firmware). Add: Engine (pa-wasm version), WebView2, Tauri, System, Settings folder, Unit address and serial, `.pacap` format version, website line.
- Splash: `index.html` `#splash` is `position:fixed; inset:0; z-index:9999; background:#0D0D0D; transition: opacity 300ms ease-out`, contains the banner SVG at `min(720px, 80vw)`. `main.tsx` lines 31-37: after two nested `requestAnimationFrame`s (UI drawn) it sets opacity 0 and removes the node after 320 ms. PA matches this (`main.tsx` lines 14-19, one rAF, text wordmark 44px). Use two rAFs.
- Start screen: BS has no start page; it opens the last session (`restoreOnStart`) or one blank sheet, plus a first-run Welcome/tutorial card (`tutorial/`, `installTutorial()`), shown only the first time and from Help. For PA the equivalent is the Live tab with "No instrument" and the connect prompt (`board/05-connect.html`).
- Welcome/privacy: first-run note about the update check (`UpdateNote.tsx`, `.tut-privacy`).

## 16. Waveform viewer: WaveView and plotGl against PA `plot.ts`

BS `ui/src/panels/analysis/WaveView.tsx` (908 lines), `plotGl.ts` (589), `waveDraw.ts`, `decimate.ts`, `tipFit.ts`, `ScrubTrack.tsx`.

Rendering pipeline (WaveView):
1. One `<canvas aria-label="Waveform plot" role="img">` inside `.wave-plot` (`position:relative; overflow:hidden; cursor:crosshair`). Size comes from a `ResizeObserver` (`size.w/h` in CSS px). Backing store = `size * devicePixelRatio * uiZoom` (line 304); resized only when the pixel size changed; `g.setTransform(dpr,...)` so drawing is in CSS px. A plot with 0 width or height returns without drawing (a thrown `drawImage` of a 0-high picture once froze the whole app, lines 306-309).
2. Layout constants (line 108): `PAD_L=56, PAD_R=14, PAD_T=10, PAD_B=24, GAP=18 (between panes), HEAD_H=30 (pane header), NEW_PANE_H=34`. Panes stacked, each with own y range; shared x range.
3. Colours read from tokens once per theme: `--rule` grid, `--muted` labels, `--text`, `--scope-bg` background, trace colours `--tr1..--tr6` in order (`TRVARS`, `seriesColor`). Font `500 10px Barlow` for labels, `500 10px` for the cursor letters A and B.
4. Static layer (grid, axes, traces) is painted into an off-screen canvas `baseCv` and cached under a key built from object ids, size, dpr, x range, y ranges, `themeId`, `voltageColours`, `fontTick`, drawing mode (line 685). A pointer move only copies that picture (`drawImage`) and draws the overlay: crosshair (dashed `[3,3]` in `--muted`), dots on traces, cursors (solid for A, dashed `[4,3]` for B, letters), playhead (`--accent` 1.5 px), zoom box (`--accent` dashed). Static layer is used for `linked` plots only; live plots repaint fully.
5. Decimation: when visible sample count exceeds about 2.2 samples per pixel (1.2 for scrolling live plots, 0.9 with many traces; hysteresis 0.4) it draws bars: one filled column per pixel, from per-column min and max found by a min/max pyramid (`decimate.ts pyramid`, `bands()`), at least 1.5 px high (3 px for the hovered trace), neighbouring columns share edges so no gaps; whole runs of columns are one polygon path (thousands of separate `fillRect`s were several times slower). Otherwise a 1.5 px polyline through samples. A kept reference trace is always a dashed polyline `[6,4]`. A single sample draws a 3.5 px dot. Log x axes skip x <= 0.
6. Scrolling live plot: columns snap to a fixed time step (`timeColumns`) and finished columns are cached per trace (`colCache`) so a column does not change while it scrolls.
7. GPU path (`plotGl.ts`): WebGL2 draws the same picture: trace data stays in float32 textures per trace (offsets from a per-trace centre, y transform applied in the shader, x positions in f64 on the CPU), min/max pyramid levels uploaded as is; bars and lines are covered analytically per pixel for anti-aliasing equal to Canvas2D. The result canvas is copied into the 2D picture. Auto-falls back to Canvas2D for: no WebGL2, a software renderer (regex `SwiftShader|llvmpipe|softpipe|Software|WARP|Basic Render|lavapipe`), non-finite values, a vertical zoom deeper than float32 resolves (`amp * 2.4e-7 > px/50`), fewer than 2 points, more than the 1 GiB budget, `?plotgl=0`. User choice `View > Plot drawing` (Automatic / Graphics card / Processor, `bs.plotDrawing`). Status string `plotGlStatus` for diagnostics. Display only: no number shown to the user comes from the GPU path. Context loss is handled (`webglcontextlost` / `restored`).
8. Tick labels: `niceTicks` (x about one per 110 px), values with one SI prefix per axis; hover readout one digit finer than tick labels; a time offset `off` is subtracted so a long run labels from zero.

Interaction (lines 700-815):
- Wheel: zoom x about the pointer, factor 0.8 per tick in and 1.25 out; ticks inside one animation frame are multiplied and applied once (`wheelZoom` coalescing). `preventDefault` on wheel.
- Drag (left): box zoom. A box wider than 6 px sets the x range; taller than 12 px also sets that pane's y range (and the second axis). Ctrl, Shift, middle or right button drag: pan x.
- Drag a cursor line (within 6 px) moves it; drag the playhead likewise.
- Double click: reset x and y zoom.
- Cursors: on toggle two cursors A and B appear at 30% and 70% of the view; a readout table (`.wave-read`, width `--wave-read-w` 300, resizable by `Resizer`, columns Cursor, A, B, Δ, `th` 10px tracking .12em upper, `td` 600 tabular) lists every trace. Hint line below: "Drag A / B to move · drag to box-zoom · Ctrl drag or right drag to pan · wheel zooms · double-click resets".
- Hover card `.wave-tip` (lines 791-805): `position:absolute; z-index:4; pointer-events:none; min-width:150; max-width:320; padding:5px 9px 6px; --surface; 1px --rule; radius 2; 12px`. Header `.wt-x` (10px tracking .1em `--muted`, tabular) with the x value; rows `grid 12px 1fr auto` (colour line 12 x 2, name `--muted`, value `b` 600 tabular right); the row of the trace nearest the pointer (within `NEAR_PX=28`) turns its name to `--text` (`.hot`) and that trace draws 3 px thick. Up to 16 traces are all listed (`TIP_ROWS`); beyond that the 10 nearest in the pane (`NEAR_ROWS`) plus a "N more" line. Card flips to the left of the pointer within 230 px of the right edge; `fitTip` (`tipFit.ts`) drops rows when the pane is too short, `compact` one-line form for very short panes.
- Legend `.wave-legend` above the plot: `padding 8px 14px 0 56px`, items `.lg` (12px `--muted`, 14 x 2 colour line) with a name, hover on an item highlights the trace (`onSeriesHover`).
- Scrub bar `ScrubTrack.tsx` (`.wave-scrub`): time field, rail 4px `--rule`, thumb 12px `--accent`, window handle `color-mix(--accent 35%)`, ends tabular.
- Right click: menu from the owner (`props.onContextMenu`) with the nearest trace name.
- Drag and drop of signals onto a pane (`dropType`), "new pane" drop strip.
- Export: `exportPlotPng(host, kind)` (`AnalysisView.tsx` lines 201-242): finds the canvas, builds a legend strip above it (wraps onto as many 22 px rows as needed, 11 px Barlow, 12 x 8 colour swatch), fills `--scope-bg`, draws the plot, `toBlob('image/png')`, saves through the Tauri save dialog (`saveUserFile`) or a download; toasts "Saved <path>" or "Could not save". Too small a plot toasts "Plot too small to export. Make the Analysis pane larger." CSV: `csvWrite.ts`, one header row then one row per sample; desktop writes in pieces of a few MB through `csv_begin`/`csv_append` Rust commands (never holds the text), browser builds text thinned to 200 000 rows (`CSV_ROWS`); fields quoted per RFC 4180.

PA `shell/plot.ts` (322 lines) matches only parts of steps 1, 3, 5 (per-column min/max, no pyramid) and the card: Canvas2D, labels `500 10px Barlow` in `--muted`, 1 px `--rule` grid, headers, `niceTicks`, `tickLabels` (one prefix per axis), `valueLabel`, fonts-ready redraw, `useCanvasSize` that redraws on resize and screen-scale change (the 12-21 fix). Gaps listed in section 19, items 6-9. `Review.tsx` (194 lines) has A and B cursors, a table and zoom to cursors (`reviewCursors`; not audited line by line). Constants differ: PA `L=64, R=14, T=4, B=22, HEAD=16, GAP=6` against BS `56, 14, 10, 24, 30, 18`.

Mapping for PA data: live stream is a scrolling plot (`scrolling` mode in BS, line 336), so copy that branch and its `colCache`, not the Analysis branch. Gaps stay gaps (existing rule, keep). The engine already supplies per-column min and max (`windowCols`), so the CPU path needs no pyramid for live; the Review view with a long `.pacap` does (millions of rows): port `decimate.ts` (`pyramid`, `bands`, `edgeIndex`, `columnRange`) and compute the pyramid in WASM (`pa-dsp`) or a worker. plotGl is optional: add it when a 100+ MSample record is opened; until then keep the CPU path.

## 17. Branding for PowerAnalyzer

### 17.1 What the unit shows

- LCD home screen (`firmware/main-h417/src/display/Home.cpp` lines 194-235; look in `firmware/main-h417/pc/board/home-v2.src.html`): 480 x 320. Background `#0D0D0D`. Status bar y 0-23: pills (capsule ring 1 px `--rule`, 24 px high) "OUT ON" with a 7 px dot (`kOk` `#22C55E` when on, `kMuted` off), mode pill "CV", right pills "REC", "USB3", temperature (dot `kDanger` for the first). Two readout cards 402 x 84 at y 28 and 116 (border `--rule`, focus card `--accent`): eyebrow (Barlow 600 23 px, 1 px tracking, `--muted`), value Barlow 700 54 px `--text` with unit Barlow 600 32 px `--muted`, divider at x 255, second eyebrow and value on the right (SET, LIMIT). Two tiles 199 x 82 at y 204 (POWER, ENERGY). Right soft keys 66 wide at x 410 (RANGE, RESET ENERGY, HOLD). Bottom tabs y 290: HOME, GRAPH, STATS, LOG, SETUP (92 x 28, active tab `--raised` with a 2 px `--accent` underline). Colours `Ui.h` lines 11-20: ground `#0D0D0D`, surface `#1A1A1A`, raised `#222222`, rule `#2A2A2A`, text `#FFFFFF`, muted `#888888`, dim `#6E6E6E`, accent `#FF6B00`, ok `#22C55E`, danger `#EF4444`. These equal the Dark tokens, so the app's Dark theme is already the LCD palette. There is no wordmark or logo on this screen.
- Fonts: Barlow 1.408, six sizes (`Fonts.h` lines 54-59: 54 / 32 / 23 / 19 / 17 px, weights 700 / 600), tabular digits, from `tools/gen_lcd_font.py`.

### 17.2 The wordmark (boot animation, the only mark on the unit)

Source `SMU/marketing/boot-animation/boot.html` (lines 37-80) and `REPORT.md`; origin `SMU/marketing/PowerAnalyzer.html` `h1.word` (lines 55-59).

- Text "PowerAnalyzer", no space, one word. "Power" in ink `#F2F2F2`, "Analyzer" in accent `#FF6B00` (split after 5 letters).
- Font Barlow ExtraBold, weight 800 (not 700), size 58 px on the 480 x 320 boot screen, letter-spacing -0.035em (-2.03 px at 58 px), kerning kept.
- Baseline at y 157 on a 320 px high screen, horizontally centred on the ink box. Orange rule 1 px high under it at baseline + 19 (y 176), as wide as the ink, drawn left to right. Tagline "SOURCE · MEASURE · STREAM" at baseline + 43, Barlow 700 13 px, letter-spacing 0.34em, colour `#8C8C8C`, centred.
- On the marketing cover: `h1.word` 58 pt, 800, -0.035em, line-height .92; eyebrow 8 pt 700 tracking .34em upper; a 3 px x 68 px accent bar above.
- Motion (boot only, 5.0 s at 30 fps): letters slide in from the right 40 px with 42 ms stagger, light sweep, rule draw, tagline fade. The app splash does not need it; a 300 ms fade is enough.
- Rules: no logo, no symbol, no "PA" monogram (owner: BetterSPICE look, never the BetterSPICE logo). The text wordmark IS the mark.

### 17.3 Where PA uses it now and what to change

- Menu bar `.mark` (`app.css` line 21): `font-size:17px; font-weight:800; letter-spacing:-.035em; line-height:1; margin-right:18px`, "Power" `--text`, "Analyzer" `--accent`. Correct. (BS `.menu .mark` is a 20 px SVG wordmark in `icons.tsx` `Wordmark`; the PA text version matches the boot mark and needs no SVG.) Colour note: the boot mark uses `#F2F2F2` for "Power"; the app uses `--text` `#FFFFFF`. On light themes "Analyzer" should use `--accent-text` (it uses `--accent` now).
- Splash (`index.html` line 12): 44 px, `#F2F2F2` / `#FF6B00`, weight 800, -0.035em. Correct. Add the 1 px orange rule and the tagline (13 px 700 .34em `#8C8C8C`) to match the boot frame; keep the fade.
- Window icon and favicon: today `src-tauri/icons/icon.ico` and `icon.png` (placeholder "PA" text, GAMEPLAN open item) and no `<link rel="icon">`. The wordmark has no symbol, so a small icon needs a text tile, which is an owner decision (open item in GAMEPLAN). Proposal: square tile, no rounding, `#0D0D0D` ground, the two letters "PA" set in Barlow 800, -0.035em, "P" `#F2F2F2`, "A" `#FF6B00`, centred, filling about 70% of the tile, no other shape. Sizes 16, 32, 48, 64, 128, 256 PNG into `icon.ico`; `32x32.png`, `128x128.png`, `128x128@2x.png`, `icon.png` for the bundle; `favicon.svg` is the same two letters as outlines (embed the Barlow 800 outlines, no web-font dependency). Show the tile to the owner before release; the "no PA monogram" line in 17.2 means no monogram on the boot and splash screens, where the full wordmark is used.
- NSIS: `headerImage` 150 x 57 and `sidebarImage` 164 x 314 BMPs: `#0D0D0D` ground, the wordmark at 58 px scale-down in the same colours, tagline in `#8C8C8C`, 1 px orange rule. BS makes these from its brand banner (`installer-images.json` lists the sources).
- Window title: "PowerAnalyzer" (`tauri.conf.json`); BS appends the document and a dot for unsaved: `<capture name> • - PowerAnalyzer`.

## 18. Mockup checks (what the 33 screens ask of the shell)

Screens in `MOCK/board`: 01 live, 02 review, 03 trigger, 04 sequence, 05 connect, 06 fault, 07 calibrate, 08 settings, 09 update (firmware), 10 export, 11 console, 12 menu, 13 light, 14 hardware, 15-17 settings pages, 18 to 33 variants (left panel variants 27, tabs 28-30, dock 31-33). Notes for the shell:

- 08 Settings dialog: header "Settings" + "Stored in PA-0142" + "Esc to close"; left page list Output, Protection, Measurement, Sampling, Network, Front panel, Storage, System, Service (LOCKED badge); rows with name, one-line hint, field with unit; footer "Changes apply when saved." left, Undo, Cancel, Save right (Save primary). PA `Settings.tsx` (217 lines) already follows this; it needs `Modal` (focus, trap, Enter = Save, Esc = Cancel), and Ctrl+, from the registry.
- 09 Firmware update dialog (unit, not the app): table of "On the unit" against "New" (build, main core image size and CRC, display core image, file, signed, link, output), progress "Writing main core, page 212 of 426, read back" with time left, note "Both cores are written together. A broken update resumes on the next try. Keep the USB cable in.", buttons Cancel, Update. Use the same `.update-bar` look as the app updater. The H417 loader work is separate firmware.
- 12 Menu: Instrument menu content. 13 Light: the Light theme must work everywhere (cursor colours, trace colours `--tr1..6` change, LCD preview unchanged).
- Mockup `app/app.js` (not read line by line) holds the interaction prototypes; the board HTML was produced from `app.css` which PA already copies, so DOM and class names match except dialogs (`.back`) and menus (`.it` rows).

## 19. Gap list, most visible first

Estimates are Claude Code time. Each row: PA file to change, BS file to copy from.

1. Themes cannot be switched (only Dark). Add `themeId`, `pickTheme`, `nextTheme`, Ctrl+Shift+L, View > Theme submenu, save in `localStorage["pa.view"]`, set `data-ground` and `data-theme` on `<html>`, redraw canvases on change, `backgroundColor` stays `#0D0D0D`. PA: new `state/ui.ts`, `shell/Menus.tsx`, `shell/App.tsx`, `shell/plot.ts` (cache colours per theme). BS: `state/ui.ts` lines 38-81, `App.tsx` line 88. About 30 minutes of one chat.
2. Menus are not keyboard-operable and have no fly-outs. Replace `Menus.tsx` by BS `MenuBar.tsx` + `MenuItems`, driven by the registry (gap 3). Arrow keys, hover switch, focus, `role=menu`, columns, shift back inside the window, F10. PA: `shell/Menus.tsx`, `styles/app.css` (drop `.drop`, load `shell.css` rules for `.drop`, `.mbtn`, `.mwrap`, `.msub`). BS: `shell/MenuBar.tsx`, `styles/shell.css` lines 19-45, 282-286. 1 hour.
3. No command registry, no Ctrl+K palette, scattered key handlers. Copy `commands.ts` (drop editor-only parts), write `shell/coreCommands.ts` for PA (file, record, output, range, view, panels, themes, help), `Palette.tsx` and `Modal.tsx`. Move the key code from `Menus.tsx` lines 149-161 and `App.tsx` lines 281-284 into commands. PA: new files; `App.tsx`, `Menus.tsx`. BS: `commands.ts`, `Palette.tsx`, `Modal.tsx`, `shell.css` lines 169-180. 1 to 2 hours.
4. Dialogs have no focus handling and are `position:absolute`. Wrap every dialog in `Modal`, switch `.back` to `.backdrop` (fixed, `z-index 40`), add `role="dialog"`, `aria-label`, Esc through the registry, `resize:both`. PA: `Settings.tsx`, `Menus.tsx` About and Shortcuts (move to `HelpDialogs.tsx`), `styles/app.css` lines 188-195. BS: `shell/Modal.tsx`, `base.css` lines 110-132, `HelpDialogs.tsx`. 45 minutes.
5. Toolbar does not fold and has few tooltips: at 1024 px wide it clips. Add group `prio`, `ResizeObserver` fold, More menu, `role=toolbar`, `title` and `aria-label` on every button from the command label plus hotkey. PA: `App.tsx` `ToolBar()`. BS: `shell/Toolbar.tsx` lines 166-222. 1 hour.
6. Plot interaction: no zoom box, no pan, no double-click reset, wheel zoom is not anchored at the pointer (PA `App.tsx` line 401 scales the window length only), no live cursors, no legend hover, no right-click menu. PA: `shell/plot.ts`, `App.tsx` plot wrapper, `Review.tsx` for review. BS: `WaveView.tsx` lines 700-815, `tipFit.ts`. 1 session.
7. Plot export missing (toolbar Export is disabled). Add Export image (PNG with the legend strip, `--scope-bg` fill) and CSV (pieces written by a Rust command), toasts on success and failure. PA: new `shell/exportPlot.ts`, `src-tauri/src/lib.rs` (`save_bytes`, `csv_begin`, `csv_append`), `Menus.tsx` File > Export. BS: `AnalysisView.tsx` lines 193-242, `csvWrite.ts`, `shell/files.ts`, `src-tauri/src/commands.rs` (`save_bytes`). 1 hour.
8. Plot fidelity: no bars-to-line switch when zoomed in (always the column band; a zoomed-in trace should be a 1.5 px polyline with miter joins), no off-screen cached static layer (every pointer move repaints all), constants differ from BS, no `devicePixelRatio * uiZoom`, no pyramid for long `.pacap` files, no WebGL path. PA: `shell/plot.ts`. BS: `WaveView.tsx` lines 108, 304-345, 685-698, `decimate.ts`, `waveDraw.ts`, `plotGl.ts`. 1 session for CPU parts; GL optional, 1 further session.
9. Hover card differs (PA `hoverCard` in `plot.ts` line 152 draws on the canvas; BS uses an HTML `.wave-tip` card with a hot row, flip near the edge and a row limit). Copy the HTML card and CSS (`panels.css` lines 791-805). 30 minutes.
10. No toasts, no busy note, no banners. Add `toasts` signal and `showToast`, render stack (`.toasts`, `.toast`), replace `lastError`, `openErr`, `recError` inline text with toasts plus the status bar value. PA: new `state/ui.ts`, `App.tsx` (render), `styles/app.css` lines 183-185. BS: `state/ui.ts` lines 115-185, `App.tsx` lines 210-222, `base.css` lines 76-91. 30 minutes.
11. Panel resizers missing (fixed 300 / 340 / 236 px). Add `Resizer` (copy as is) at the inner edge of the three docked panels, variables `--lib-w`, `--side-w`, `--dock-h`, double-click reset, arrows, saved clamp, View > Reset pane sizes, Ctrl+B / Ctrl+Shift+B / Ctrl+J hide, Ctrl+F6 cycling. PA: `Dock.tsx` `gridStyle()`, `App.tsx`. BS: `shell/Resizer.tsx`, `shell.css` lines 247-263, 1-16. 45 minutes.
12. Window state not saved; window appears centred then jumps. Add `window.json`, `restore_window` and `save_window` (copy the `on_screen` rule and its tests), set the window `create:false` and build it hidden, show after restore. Also close-with-running-recording prompt. PA: `src-tauri/src/lib.rs`, `tauri.conf.json`. BS: `src-tauri/src/desktop.rs` lines 261-317, 599-660, `lib.rs` lines 207-270. 45 minutes.
13. Logging and crash safety missing: no log file, no panic hook, no crash prompt. Add `log_line` (`%APPDATA%/PowerAnalyzer/poweranalyzer.log`, rotate over 1 MiB), `log_panics`, `note_start` / `note_clean_exit`, `CrashPrompt` offering the partial `.pacap`. PA: `src-tauri/src/lib.rs`, new `shell/CrashPrompt.tsx`. BS: `desktop.rs` lines 53-95, `CrashPrompt.tsx`. 45 minutes.
14. Error boundary is one global boundary. Replace with `PanelBoundary` around the library, readings, dock and plot; "Reload panel"; sink to the Console dock. PA: `shell/ErrorBoundary.tsx`, `App.tsx`, `main.tsx`. BS: `shell/ErrorBoundary.tsx`, `App.tsx` lines 96, 169-172. 20 minutes.
15. Report a problem and Contact missing. Dialog with explicit preview, opt-in attachments, Send from Rust. PA: new `shell/ReportProblem.tsx`, `src-tauri/src/bugreport.rs`, a report endpoint (owner to name it; until then Copy and Open issue page only). BS: `ReportProblem.tsx`, `reportSend.ts`, `bugreport.rs`. 1 hour, send part waits for the endpoint.
16. Update UI is a stub (`update/UpdatePanel.tsx` returns null). Pill, dialog states, progress bar, restart, auto-check checkbox, What's new, rollback toasts (section 14). Owned by the update agent. PA: `update/UpdatePanel.tsx`, `src-tauri/src/lib.rs`, new `update.rs`, `crates/pa-update`. BS: `shell/Updates.tsx`, `src-tauri/src/update.rs`, `crates/bs-update`.
17. Status bar lacks tooltips, responsive hiding, a Faults button with count pills, tool hints and registry-driven key hints. PA: `App.tsx` `StatusBar`. BS: `StatusBar.tsx`, `shell.css` lines 148-167. 30 minutes.
18. Form controls: `Fld` has no arrow-key or wheel stepping, no SI input (`4k7`), no inline validation text. Copy `EngInput.tsx`, `wheelStep.ts`, `wheelNumbers.ts` and use for Set, Limit and Settings fields. Keep the `cmd` send-on-Enter wrapper around it. PA: `App.tsx` `Fld`, `WinFld`, `Settings.tsx`. BS: `shell/EngInput.tsx`, `wheelStep.ts`, `wheelNumbers.ts`. 45 minutes.
19. Bundle and installer incomplete (icons list, `.pacap` association, publisher, installer art and hooks, WebView2 bootstrapper, version). PA: `src-tauri/tauri.conf.json`, `src-tauri/icons/`, new `src-tauri/installer/`. BS: `tauri.conf.json` lines 40-100, `installer/`. 30 minutes plus icon approval.
20. Icons: add the missing names to `shell/icons.tsx` (list in section 3). 15 minutes.
21. Fonts: add latin-ext files and `unicode-range`; load fonts from `public/` with a `<link>` so the first frame has Barlow. PA: `assets/fonts/fonts.css`, `index.html`. BS: `ui/public/fonts/fonts.css`, `index.html` line 8. 10 minutes.
22. Splash: two rAFs, add rule and tagline, add favicon. PA: `index.html`, `main.tsx`. BS: `index.html`, `main.tsx` lines 31-37. 10 minutes.
23. Context menus: global `contextmenu` guard in capture phase with BS's input-type exclusions, `.ctx-menu` component, tab menu, plot menu. PA: `main.tsx`, new `shell/ContextMenu.tsx`. BS: `main.tsx` lines 20-24, `panels.css` lines 718-726, `DocTabs.tsx`. 30 minutes.
24. About box: add engine, WebView2, Tauri, system, settings folder, unit address, format version, website. PA: `Menus.tsx` (move to `HelpDialogs.tsx`), `src-tauri/src/lib.rs` (`app_info` command). BS: `HelpDialogs.tsx` lines 137-177. 20 minutes.
25. Interface size (View > Interface size, webview zoom, `core:webview:allow-set-webview-zoom`) and CSS media rules for 1024 px. PA: new `shell/interfaceSize.ts`, `capabilities/default.json`. BS: `shell/interfaceSize.ts`, `InterfaceSizeDialog.tsx`, `uiZoom.ts`. 30 minutes, can wait.
26. All new UI text follows the `concise-text` skill. The BetterSPICE name and logo must not appear in any PA text or asset.

Suggested order for the builder: 3 (registry) and 4 (Modal) first, then 2, 5, 10, 1, 11, 17, 18, then 12-14, 6-9, then the rest. Items 1, 10 and 20-22 are quick and the most visible in a screenshot.

STATUS: DONE
