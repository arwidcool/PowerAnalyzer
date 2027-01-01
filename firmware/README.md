# Firmware

PowerAnalyzer has two boards with firmware. Both are C++17 PlatformIO projects and talk over a 1 Mbaud serial link.

| Folder | What it is |
|---|---|
| [`main-h417/`](main-h417/README.md) | Main board, CH32H417: source control, measurement, protection, USB, Ethernet, display |
| [`front-panel-v203/`](front-panel-v203/README.md) | Front panel, CH32V203: keys, knob, lights, clock, POWER key |
| `tools/` | Shared by both: pick a WCH-LinkE programmer by board, check the version number |
| `evt-dualcore/` | A minimal two-core CH32H417 project, a starting point for the chip. Not part of the instrument |

![Flowchart: start, output on, and the loop of every sample](../docs/readme/diagrams/firmware-flow.svg)

## Build

You need [PlatformIO](https://platformio.org/) with the [CH32V platform](https://github.com/Community-PIO-CH32V/platform-ch32v). Set the environment variable `PLATFORMIO_BUILD_DIR` to the folder for the build output.

```
cd firmware/main-h417
pio run

cd ../front-panel-v203
pio run -e panel_v203
```

## Update a unit

One file, `.pafw`, holds the main board, the front panel and the loader. Turn the output off, then use **Instrument > Update firmware...** in the app.

To make one from your builds, run this in `firmware/main-h417`. `<main>` and `<panel>` are the build folders of the two projects.

```
python tools/fw_file.py make <main>/main_v3f <panel>/panel_v203 poweranalyzer.pafw
```

The file carries checksums and no signature.
