<p align="center">
  <img src="docs/readme/brand/poweranalyzer-banner.svg" width="100%" alt="PowerAnalyzer: source, measure, stream">
</p>

<p align="center">
  <b>Power your board and see its sleep current and its bursts on one trace.</b><br>
  A source-measure unit for battery and IoT boards: 0 to 15 V, up to 3 A.<br>
  The app runs in your browser, served by the unit itself over USB or Ethernet.
</p>

<p align="center">
  <img src="docs/readme/brand/badge-output.svg" alt="Output: 0 to 15 V, 3 A">
  <img src="docs/readme/brand/badge-sample-rate.svg" alt="Current: 400 kSPS">
</p>

<p align="center">
  <a href="docs/PowerAnalyzer-User-Manual.pdf"><img src="docs/readme/brand/button-manual.svg" alt="Open the manual" height="44"></a>
  <a href="https://github.com/arwidcool/PowerAnalyzer/releases/latest"><img src="docs/readme/brand/button-download.svg" alt="Latest release" height="44"></a>
</p>

<p align="center">
  <a href="#one-trace-from-sleep-to-burst">Sleep to burst</a> ·
  <a href="#the-app">App</a> ·
  <a href="#two-products">Two products</a> ·
  <a href="#open-the-circuits">Circuits</a> ·
  <a href="#get-started">Get started</a> ·
  <a href="#limits">Limits</a>
</p>

<p align="center">
  <img src="docs/readme/hero.jpg" width="100%" alt="The PowerAnalyzer app in a browser: a current trace with microamp sleep and radio bursts, the voltage below it and the controls at the side">
</p>

<p align="center"><sub>The app with its built-in demo signal: a board that sleeps and wakes to send.</sub></p>

## What it is

A bench supply and a current meter in one box. You set a voltage and a current limit, switch the output on, and see what your board draws from the first moment. It changes its three measuring ranges by itself, so you never pick a shunt. It also works without a computer, from its own display, keys and knob.

<img src="docs/readme/hero-both.jpg" width="100%" alt="Render of the two PowerAnalyzer cases: the tall full instrument with display and the small flat standalone">

<p align="center"><sub>Render: the full instrument, and the standalone, coming soon.</sub></p>

<p align="center">
  <img src="docs/readme/photo-sleeping-board.svg" width="70%" alt="Photo: measuring a sleeping board">
</p>

## Figures

Figures are typical measurements, not guaranteed limits.

| Figure | What it means | Condition |
|---|---|---|
| **0 to 15 V, 3 A** | Set voltage and current limit | 24 V DC supply. 5 W limit in the output stage: 3 A from about 3.5 V |
| **400 kSPS** | Current points a second, voltage 200,000 | Each point is the mean of two 16-bit conversions |
| **400 µA, 20 mA, 3 A** | Three ranges, changed by the unit | Default ends, they can be moved |
| **Under 15 µs** | Switching to another range | Electronic load |
| **0.7 to 1.6 µA rms** | Noise of the Low range, every sample | 5 to 12 V output, 24 V DC supply, nothing connected |
| **35 nA rms** | The same at 10 readings a second | 8.25 V output, 24 V DC supply, nothing connected |
| **Within 1 mV** | Output voltage, 1 to 12 V | No load, settled |
| **238 µV and 839 µA** | Step of the set voltage and of the limit | Design value |

| Accuracy | Current or voltage | Result |
|---|---|---|
| Low range | 129 to 302 µA | within 0.06 µA |
| Mid range | 1.5 to 5.5 mA | within 0.7 µA |
| Mid range | up to 20 mA | within 50 µA |
| High range | up to 1.5 A | within 0.5 mA |
| High range | 2.5 A at 14.7 V | within 1.5 mA |
| Voltage reading | 0.4 to 14.5 V | within 0.5 mV |

Accuracy is after calibration, against a 6.5 digit multimeter.

## One trace from sleep to burst

A sensor that sleeps at 10 µA and sends at 150 mA spans 15,000 to 1. PowerAnalyzer keeps both on one trace. Zoom from hours down to 50 µs.

<img src="docs/readme/zoom.gif" width="100%" alt="The app zooming from several seconds of bursts down into single samples">

<p align="center"><sub>Zooming into one burst of the demo signal.</sub></p>

<img src="docs/readme/pulses.png" width="100%" alt="Pulse types found in the current trace with length, peak and charge">

<p align="center"><sub><b>Pulses</b> groups alike bursts, gives each group's share of the charge and the sleep current between them. Demo signal.</sub></p>

<p align="center">
  <img src="docs/readme/battery-life.png" width="45%" alt="Battery life estimate with charge per pulse type">
</p>

<p align="center"><sub><b>Battery</b> turns the measured load into battery life, and shows what another send interval would give. Demo signal.</sub></p>

## Three ranges

| Range | Shunt | Used up to | One converter step | Drop across the shunt |
|---|---|---|---|---|
| Low | 200 Ω | 400 µA | 9.5 nA | up to 80 mV |
| Mid | 2 Ω | 20 mA | 954 nA | up to 40 mV |
| High | 20 mΩ | 3 A | 95 µA | up to 60 mV |

The shunts sit inside the voltage loop, so the output is regulated after them. The unit picks the range from every sample, or you fix it at Low, Mid or High. After a load goes, the Low range reading is within 10 % after 0.1 to 1.7 ms. After a voltage step down it can take some hundred milliseconds before the Low range is used again.

<img src="docs/readme/ranges.png" width="100%" alt="Current trace over a burst with the range track below it, showing Low, Mid and High">

<p align="center"><sub>The range track shows which range measured each sample. Demo signal.</sub></p>

## Source and limits

Constant voltage turns into constant current by itself when your board asks for more than the limit. You choose what happens then.

| At the limit | What it does |
|---|---|
| **Hold current** | Stays at the limit. Into a wire short it holds the set current up to 1 A, and higher limits come down to about 1.05 A |
| **Fold back** | When the voltage falls under about 1 V, as into a short, drops to 100 mA and tries the set limit once a second |
| **Turn off** | Switches the output off after 1 ms to 10 s, 100 ms by default, and shows a fault |

Over-voltage and over-current trips, a short guard, ceilings for voltage and current and a watchdog stand behind it. The output is always off at power-up. A relay disconnects the posts, and a discharge circuit can pull them down after switch-off.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/source-wide.png" width="100%" alt="The set voltage panel of the app with presets"><br><sub>Set voltage, with presets.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/protection.png" width="100%" alt="The protection settings: limit mode, over-voltage and over-current trips"><br><sub>Limit mode and trips.</sub></td>
</tr>
</table>

Two sense wires hold the voltage at your board instead of at the posts. They add at most 1 V.

## The app

Open `http://10.77.0.1` over USB, or the unit's address over Ethernet. There is nothing to install.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/record-compare.png" width="100%" alt="Two recordings drawn over each other"><br><sub><b>Record and compare:</b> lay up to 5 recordings over one. Demo signal.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/sequence.png" width="100%" alt="Voltage sequence with ramp, hold and step"><br><sub><b>Sequence:</b> 256 steps of level, ramp, sine or square, timed by the unit. Demo signal.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/startup-runs.png" width="100%" alt="Current of ten start-ups drawn together with their spread"><br><sub><b>Repeat start-up:</b> 2 to 100 starts over each other. Demo signal.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/battery-emulator.png" width="100%" alt="Choosing a battery type and curve to emulate"><br><sub><b>Battery mode:</b> the output follows a battery curve as charge is drawn. Demo signal.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/statistics-histogram.png" width="100%" alt="Current statistics beside a histogram from 1 uA to 1 A"><br><sub><b>Statistics and histogram:</b> mean, charge, energy and peak of a selection. Demo signal.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/spectrum.png" width="100%" alt="Current spectrum with the strongest lines"><br><sub><b>Spectrum:</b> the current up to 200 kHz. Demo signal.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/trigger-captures.png" width="100%" alt="Captures taken by a current trigger, with the selected pulse"><br><sub><b>Trigger:</b> edge, longer, shorter or missing. Demo signal.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/logic.png" width="100%" alt="Eight logic inputs with levels and traces"><br><sub><b>Logic:</b> eight inputs with UART, I2C and SPI decode. Demo signal.</sub></td>
</tr>
</table>

Also there: an I/V sweep, math traces, cursors, marks, pass and fail checks, a simulated battery (NMC, LiPo, LFP, alkaline, CR2032 and more, or your own curve), windows for a second screen, five themes and a guide on **F1**.

## Recordings and captures

**Record** keeps every sample at 400 kSPS for a set time or until you stop, or the mean, lowest and highest of each block for long runs. **Record from power-on** catches the start-up, and **Keep last 30 s** saves what you just saw.

| File | Holds |
|---|---|
| `.pacap` | Every sample as it came from the unit, about 2.4 MB a second, or block means |
| `.paproj` | A project: recordings, notes, checks and layout |
| `.csv`, `.png`, `.html` | Table, picture, report |

The unit sends every sample it takes. A computer at full load or a page reload can lose some, and the app counts them and marks the place.

## The front panel

A 3.5 inch display (480 x 320), 22 keys, a knob and a POWER key. Set, switch, zero, plot with cursors, read statistics and run a sequence with no computer at all. Hold the knob for 1.5 s and the output goes off from any page. The graph moves at about 62 frames a second.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/display-home.png" width="100%" alt="The home page of the display with volts, amps, watts and energy"><br><sub><b>Home:</b> volts, amps, watts, energy, range and state.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/display-graph.png" width="100%" alt="The graph page of the display with moving traces and cursors"><br><sub><b>Graph:</b> traces with cursors.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/display-stats.png" width="100%" alt="The statistics page of the display"><br><sub><b>Stats:</b> the figures of the run.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/display-output.png" width="100%" alt="The output setup page of the display"><br><sub><b>Output:</b> set values and limits.</sub></td>
</tr>
</table>

<p align="center"><sub>Display pages with demo values.</sub></p>

<p align="center">
  <img src="docs/readme/photo-panel-lit.svg" width="70%" alt="Photo: front panel lit">
</p>

## Automation

| Way in | What you get |
|---|---|
| **SCPI**, port 5025 | Over 100 commands, 3 programs at once |
| **HiSLIP**, port 4880 | VISA programs |
| **Raw samples**, port 5026 | The sample stream, one program at a time |
| **Python** | The package in [`python/`](python/README.md), Python 3.9 or newer, no other packages |

SCPI and the app work over Ethernet and over USB. Install the package from the source folder with `pip install ./python`, then:

```python
import poweranalyzer

with poweranalyzer.connect("10.77.0.1") as pa:
    pa.voltage = 3.3
    pa.current_limit = 0.1
    with pa.powered():              # off after the block, also on an error
        rec = pa.record(5, "run.pacap")
    print(rec.mean_current, rec.max_current)   # A
    print(rec.charge, rec.energy)              # C, J
```

## Two products

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/case-full.jpg" width="100%" alt="Render of the full instrument: tall black case with display, keys, knob and binding posts"><br><sub><b>Full instrument.</b> Main board, front panel, display, keys and knob. Render.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/case-standalone-4x3.jpg" width="100%" alt="Render of the standalone: a small flat black case with orange accents"><br><sub><b>Standalone. Coming soon.</b> The main board alone in a flat case. Render.</sub></td>
</tr>
</table>

| | Full instrument | Standalone, coming soon |
|---|---|---|
| Control | Its own panel, or the app | The app, over USB or Ethernet |
| Power | USB-C PD, 20 or 21 V at 3 A | USB-C PD, on as soon as it has power |
| Display and keys | 3.5 inch display, 22 keys, knob | None |

<img src="docs/readme/ports-standalone.jpg" width="100%" alt="Labelled render of the ports of the standalone unit">

The full instrument is powered over USB-C. The board's 24 V DC screw terminal sits inside its case.

## Inside

<img src="docs/readme/diagrams/block-diagram.svg" width="100%" alt="Block diagram: power input, pre-regulator, linear stage, shunts, output, converters, two processors, front panel and computer links">

A buck pre-regulator keeps about 0.4 V above the output, and a linear stage sets the exact voltage and limit. A hardware timer starts each conversion, so keys, knob and lights never move a sample.

<img src="docs/readme/diagrams/signal-path.svg" width="100%" alt="Signal path from the shunts through the current amplifiers and the 16-bit converter to the computer">

| Job | Part |
|---|---|
| Main processor | WCH CH32H417, two RISC-V cores at 400 and 200 MHz |
| Panel processor | WCH CH32V203 |
| Converter | 3PEAK TPC51701, 16 bit, 1 MSPS |
| Set voltage | TI DAC8551, 16 bit |
| Current amplifiers | 3 x TI INA240A1 |
| Shunts | 20 mΩ, 2 Ω 0.1 %, 200 Ω 0.1 % |
| Pre-regulator | TI LMR51450 |

The bill of materials of the two boards lists 608 parts, each with an LCSC number. [Hardware](hardware/README.md) gives the boards and the values to fit.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/board-main-5x4.jpg" width="100%" alt="Render of the main board"><br><sub>Main board. Render.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/board-panel.jpg" width="100%" alt="Render of the front panel board"><br><sub>Front panel board. Render.</sub></td>
</tr>
</table>

<img src="docs/readme/case-full-exploded.jpg" width="100%" alt="Exploded render of the full instrument with case parts and both boards">

<p align="center"><sub>Render: how the full instrument goes together.</sub></p>

## Open the circuits

The hard analog parts, redrawn in [BetterSPICE](https://github.com/arwidcool/BetterSPICE). Each link opens the circuit in the browser, running. All of them are in [hardware/circuits](hardware/circuits/README.md).

<!-- circuits gallery: 6 to 8 rows of brief/CIRCUITS-LIST.md, two columns, each cell:
<td width="50%" valign="top"><a href="LINK"><img src="hardware/circuits/NAME.png" width="100%" alt="TITLE"></a><br><sub><b>TITLE.</b> WHAT IT SHOWS. <a href="LINK">Open in the browser</a></sub></td>
-->

## Firmware and updates

**Help > Check for updates** installs the app, main board and front panel. A firmware file goes in through **Unit > Update firmware...**, over USB or Ethernet, in about 20 to 30 s with the output off. If power fails while it writes, the next start finishes or goes back. A firmware that does not start is replaced by the old one by itself.

<p align="center">
  <img src="docs/readme/update.png" width="75%" alt="Firmware update dialog for the main board and front panel">
</p>

## Get started

You need the unit, a USB-C PD charger with 20 or 21 V at 3 A, and a USB-A to USB-B cable or a network cable. No kit or finished unit is sold.

1. Plug the charger into **USB-C**.
2. Connect **USB-B** or **Ethernet** to your computer.
3. Open `http://10.77.0.1` over USB, or the address shown on the display.
4. Set the voltage and the current limit.
5. Connect your board to the posts and switch the output on.

<img src="docs/readme/ports-full.jpg" width="100%" alt="Render of the full instrument with each connector labelled">

<details>
<summary>Build the firmware and the app</summary>

The main board firmware builds with PlatformIO:

```
cd firmware/main-h417
pio run
```

The front panel firmware is in `firmware/front-panel-v203`. The app is in `app/`: a TypeScript interface and a Rust engine compiled to WebAssembly.

</details>

## Repository map

| Folder | What is in it |
|---|---|
| [`firmware/main-h417`](firmware/main-h417) | Main board firmware, two cores |
| [`firmware/front-panel-v203`](firmware/front-panel-v203) | Keys, knob, lights, buzzer, clock and POWER |
| [`app`](app) | Browser app, desktop app, engine and manual text |
| [`python`](python) | Python package |
| [`hardware`](hardware/README.md) | Boards, parts and circuits |
| [`docs`](docs) | User manual |
| [`tools`](tools) | Scripts |

## Documentation

| Read | For |
|---|---|
| [User manual (PDF)](docs/PowerAnalyzer-User-Manual.pdf) | Every page, tool and command |
| [Hardware](hardware/README.md) | Boards, parts and cases |
| [Firmware](firmware/README.md) | Building both boards and the update file |
| [App](app/README.md) | Building and running the app |
| [Python package](python/README.md) | Automation from Python |

Coming: the standalone, a mains module for the full case.

## Limits

- Sources only. It cannot sink current and is no electronic load. Do not connect a battery or another supply to the output.
- Not isolated. The black post is connected to the ground of USB, trigger and logic port.
- No password on the network. Anyone on the same network can control the unit.
- One output. At output voltages under 3.5 V the 5 W limit applies: about 1.3 A at 1 V and 1.8 A at 2 V.
- Figures at 3 A are for a 24 V DC supply.
- For the lowest noise use a 24 V DC supply. USB-C chargers add some hum.
- It is not a nanoammeter. Low range noise is 0.7 to 1.6 µA rms at full speed, 35 nA rms at 10 readings a second.
- A range change can move the output. About 17 mV for under half a millisecond with 10 mA pulses.
- At a range change a few samples, under 0.1 ms, are not measured. The app draws a straight line there.
- A load switched on hard can pass the current limit for up to about a millisecond.
- After a voltage change the unit's own 44 µF settles. For the lowest currents wait a few seconds.
- A USB-C charger without 20 or 21 V at 3 A does not run the output.
- Logic lines are inputs, 3.3 to 5.5 V.
- No Wi-Fi, Bluetooth or battery.
- No calibration certificate and no EMC or safety certification.

## Licence

The hardware project on [OSHWLab](https://oshwlab.com/arwidvasilev/project_vmssunlh) is published under the MIT License.

## BetterSPICE and OSHWLab

PowerAnalyzer is my project on [OSHWLab](https://oshwlab.com/arwidvasilev/project_vmssunlh) for EasyEDA Spark 2026, designed in [EasyEDA Pro](https://easyeda.com). I wanted to change a capacitor and watch the control loop settle in front of me, so I wrote [BetterSPICE](https://bspicesim.com), a circuit simulator that runs while you draw. It is free, and it opens the circuits above.

Full disclosure, I built BetterSPICE with Claude, but all the concepts, ideas and the arguing back and forth were definitely mine. There was a lot of arguing.

Arwid
