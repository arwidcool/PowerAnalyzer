# User manual

The manual and the guide inside the app (F1) are built from the same texts.

| Path | What |
|---|---|
| `content/` | The chapters, in a small Markdown of their own (`lib.mjs`) |
| `img/` | Pictures of the app with its demo signal |
| `structure.mjs` | Order of parts and chapters |
| `STYLE.md` | How to write it |
| `build.mjs` | Makes `out/manual.html` and `out/PowerAnalyzer-User-Manual.pdf`, and the in-app guide |
| `gen.mjs`, `commands.json` | Lists made from the app: menus, keys, messages, commands |
| `guide.mjs`, `helpmap.mjs`, `shows.mjs` | The in-app guide: what F1 opens, what "Show me" points at |
| `capture.mjs`, `screens.mjs`, `page.mjs` | Take the pictures from the running app |
| `f1walk.mjs`, `guidecheck.mjs`, `manual.test.mjs` | Checks |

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
```
