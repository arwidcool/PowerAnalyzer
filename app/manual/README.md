# User manual

The manual and the guide inside the app (F1) are built from the same texts.

| Path | What |
|---|---|
| `content/` | The chapters, in a small Markdown of their own (`lib.mjs`) |
| `img/` | Pictures of the app with its demo signal |
| `structure.mjs` | Order of parts and chapters |
| `STYLE.md` | How to write it |
| `content-hw/`, `structure-hw.mjs` | Texts and order of the two hardware manuals |
| `content-prog/`, `scpidoc.mjs` | Texts, order and answers of the programming manual |
| `books.mjs` | The books `build.mjs` makes |
| `hwdraw.mjs`, `hw-lines.json` | Draws `img/hw-*.svg`, the drawings of the hardware manuals, from the edges of the 3D models |
| `build.mjs` | Makes `out/manual.html` and `out/PowerAnalyzer-User-Manual.pdf`, and the in-app guide |
| `gen.mjs`, `commands.json` | Lists made from the app: menus, keys, messages, commands |
| `guide.mjs`, `helpmap.mjs`, `shows.mjs` | The in-app guide: what F1 opens, what "Show me" points at |
| `capture.mjs`, `screens.mjs`, `page.mjs` | Take the pictures from the running app |
| `f1walk.mjs`, `guidecheck.mjs`, `manual.test.mjs` | Checks |
| `examples.py` | Runs the programs of the programming manual against a stand-in for the unit |

## Build

Run in `app/`. The in-app guide needs Node alone:

```
node manual/build.mjs guide
node manual/build.mjs check
```

The full manual also needs Chrome and `puppeteer-core`. Set `PA_PUPPETEER` to a folder whose `node_modules` holds it, `CHROME` to the browser if it is elsewhere, and `PA_MANUAL_OUT` for another output folder:

```
node manual/build.mjs
node --test manual/manual.test.mjs
python manual/examples.py
```

The hardware manuals and the programming manual are books of the same build. Copy the PDFs to `docs/manuals/`:

```
node manual/hwdraw.mjs
node manual/build.mjs hardware
node manual/build.mjs standalone
node manual/build.mjs programming
```
