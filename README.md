<p align="center">
  <img src="docs/readme/brand/poweranalyzer-banner.svg" width="100%" alt="PowerAnalyzer: source, measure, stream">
</p>

<p align="center">
  <b>Power your board and see its sleep current and its bursts on one trace.</b><br>
  A source-measure unit for battery and IoT boards: 0 to 15 V, up to 3 A.<br>
  The app lives inside the unit: connect it anywhere, open your browser and measure.
</p>

<p align="center">
  <b><a href="https://oshwlab.com/arwidvasilev/project_ouufawou">This is my EasyEDA Spark 2026 entry. Tell me on the project page what you think or what you'd change. I answer every comment.</a></b>
</p>

<p align="center">
  <img src="docs/readme/brand/badge-version.svg" alt="Version">
  <img src="docs/readme/brand/badge-main-firmware.svg" alt="Main board firmware">
  <img src="docs/readme/brand/badge-panel-firmware.svg" alt="Front panel firmware">
  <img src="docs/readme/brand/badge-app.svg" alt="The app runs in your browser">
  <br>
  <img src="docs/readme/brand/badge-output.svg" alt="Output: 0 to 15 V, 3 A">
  <img src="docs/readme/brand/badge-sample-rate.svg" alt="Current: 800 kSPS">
  <img src="docs/readme/brand/badge-resolution.svg" alt="Current resolution: 5 nA">
</p>

<p align="center">
  <a href="https://poweranalyzer.bspicesim.com/"><img src="docs/readme/brand/button-website.svg" alt="Try it in your browser" height="44"></a>
  <a href="#get-poweranalyzer"><img src="docs/readme/brand/button-download.svg" alt="Download PowerAnalyzer" height="44"></a>
  <a href="docs/manuals/README.md"><img src="docs/readme/brand/button-manual.svg" alt="Open the manuals" height="44"></a>
</p>

<p align="center">
  <b>Website: <a href="https://poweranalyzer.bspicesim.com/">poweranalyzer.bspicesim.com</a></b> ·
  <b>Project page: <a href="https://oshwlab.com/arwidvasilev/project_ouufawou">OSHWLab</a></b> ·
  <a href="docs/manuals/PowerAnalyzer-User-Manual.pdf">User manual</a> ·
  <a href="docs/manuals/PowerAnalyzer-Hardware-Manual.pdf">Hardware manual</a> ·
  <a href="docs/manuals/PowerAnalyzer-Programming-Manual.pdf">Programming manual</a> ·
  <a href="https://github.com/arwidcool/PowerAnalyzer/releases">Releases</a>
</p>

<p align="center">
  <a href="https://oshwlab.com/arwidvasilev/project_ouufawou"><img src="docs/readme/brand/easyeda-spark.png" height="40" alt="EasyEDA Spark 2026"></a>
  &nbsp;&nbsp;&nbsp;
  <a href="https://easyeda.com"><picture><source media="(prefers-color-scheme: dark)" srcset="docs/readme/brand/easyeda-white.svg"><img src="docs/readme/brand/easyeda-dark.svg" height="34" alt="EasyEDA"></picture></a>
  <br>
  <sub>PowerAnalyzer is my <a href="https://oshwlab.com/arwidvasilev/project_ouufawou">EasyEDA Spark 2026 project</a>, designed in <a href="https://easyeda.com">EasyEDA Pro</a>.<br>Its circuits run in <a href="https://github.com/arwidcool/BetterSPICE">BetterSPICE</a>, the simulator I wrote for it.</sub>
</p>

<p align="center">
  <a href="#one-trace-from-sleep-to-burst">Sleep to burst</a> ·
  <a href="#the-app">App</a> ·
  <a href="#two-products">Two products</a> ·
  <a href="#open-the-circuits">Circuits</a> ·
  <a href="#get-poweranalyzer">Get it</a> ·
  <a href="#whats-new">What's new</a> ·
  <a href="#limits">Limits</a>
</p>

<br>

<p align="center">
  <a href="https://poweranalyzer.bspicesim.com/"><img src="docs/readme/website.jpg" width="100%" alt="PowerAnalyzer website: the bench supply that shows what it feeds. Photo of the full instrument and the standalone"></a>
</p>

<p align="center"><b><a href="https://poweranalyzer.bspicesim.com/">Try the real app on the website</a></b><br><sub>It plays a real recording. No unit needed.</sub></p>

<p align="center">
  <a href="https://poweranalyzer.bspicesim.com/#video"><img src="docs/readme/video.jpg" width="100%" alt="Video: PowerAnalyzer at work"></a>
</p>

<p align="center"><b><a href="https://poweranalyzer.bspicesim.com/#video">Watch the video</a></b><br><sub>Seven minutes on the bench: the instrument, the app and a real board.</sub></p>

<p align="center">
  <img src="docs/readme/hero.jpg" width="100%" alt="The PowerAnalyzer app in a browser: the current of a board that is awake and asleep in turn, the voltage below it and the controls at the side">
</p>

<p align="center"><sub>A real recording: one of my battery boards on the unit, with its processor on, then awake and asleep in turn.</sub></p>

PowerAnalyzer is a bench supply and a current meter in one box. You set a voltage and a current limit, switch the output on, and see what your board draws from the first moment. It changes its three measuring ranges by itself, so you never pick a shunt. It also works without a computer, from its own display, keys and knob.

## The app travels with the instrument

<img src="docs/readme/app-inside.jpg" width="100%" alt="The app lives inside the unit: on the SD card, opens in your browser, updates itself and the firmware from GitHub releases or files. Render of both instruments with the app and an SD card">

<p align="center"><sub>Render: both instruments, the app and its SD card, drawn larger.</sub></p>

The app lives on the SD card inside the unit. Wherever you take PowerAnalyzer, the app comes along: connect it to a computer over USB or Ethernet and open your browser. There is nothing to install, and measuring needs no internet.

It updates itself and the firmware of both boards, straight from the GitHub releases or from files you already have:

| | From GitHub | From files |
|---|---|---|
| **The app** | **Update app** gets the newest release and puts it on the card | **Pick files** |
| **Main board and front panel** | **GitHub** gets the newest firmware | **Choose file**, a `.pafw` file |

If the power fails during a firmware update, the next start finishes it or goes back to the version before.

## In numbers

| | | |
|---|---|---|
| **0 to 15 V, 3 A** source with a current limit | **800,000** current samples a second, every one sent to the computer | **3** current ranges, changed by the unit in under 15 µs |
| **5 nA** current resolution, up to 3 A on the same trace | **Within 1 mV** of the set voltage, 0.1 to 15 V, no load | **608** parts on two boards, each with an LCSC number |
| **0.45 mV rms** output noise, 20 MHz, at 1 V | **0.02 % + 0.5 mV** voltage accuracy, typical | **0.1 % + 0.1 µA** current accuracy in the Low range, typical |
| **App inside**, on the SD card | **Nothing to install**, it opens in your browser | **Updates itself** and both boards, from GitHub or files |

<!-- version -->
**Version 0.2.3**, with main board 0.2.5 and front panel 0.3.2. **Calibration**: A power cut while it is saved leaves the old one or the new one, never a mix. **Guided calibration**: Closing the window always leaves the output off. A slip at the first voltages is asked about. **Front panel update**: One that did not begin leaves the panel as it was. **Display**: A screenshot no longer freezes it. **Long measurements**: Statistics say which time they cover. Lost samples are counted as the samples beside them. [All changes](#whats-new)
<!-- /version -->

## Accuracy

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/readme/accuracy-dark.png">
  <img src="docs/readme/accuracy-light.png" width="100%" alt="Accuracy table. Typical: Low range 0.1 percent plus 0.1 microamps, Mid 0.1 percent plus 10 microamps, High 0.1 percent plus 0.5 milliamps, voltage 0.02 percent plus 0.5 millivolts. Output noise 0.45 millivolts rms. Below it the measured error at every point">
</picture>

<img src="docs/readme/photo-bench.jpg" width="100%" alt="PowerAnalyzer on the bench with leads to a bench multimeter, the app on a monitor behind">
<sub>Same 4 V output: my bench multimeter reads 3.9997 V, PowerAnalyzer shows 3.9996 V.</sub>

<img src="docs/readme/calibration.png" width="100%" alt="The Calibrate window of the app at the step Voltage: a drawing of two leads from the multimeter to the unit, and the same in three lines">
<sub>The app calibrates the unit with any good multimeter, step by step, with a picture of every connection.</sub>

## I built BetterSPICE to finish this project

I was designing a power analyzer and got sick of edit, run, wait, plot. I wanted to change a capacitor and watch the control loop settle in front of me, and still trust the numbers at the end. Nothing I had did both, so I wrote my own simulator. It got a bit out of hand. I called it BetterSPICE, because it's better.

<img src="docs/readme/betterspice-app.jpg" width="100%" alt="BetterSPICE, the whole app with a circuit running">

*[BetterSPICE](https://bspicesim.com) runs the circuit while you draw it. Wires are coloured by their voltage, and one key press runs a full SPICE analysis.*

Because of this project and this competition, BetterSPICE is free for everyone: [website](https://bspicesim.com), [GitHub](https://github.com/arwidcool/BetterSPICE). [The circuits of this design](#open-the-circuits) open in it.

## One trace from sleep to burst

A sensor might sleep at 10 µA and send at 150 mA, which is 15,000 times more. PowerAnalyzer shows both on the same trace and switches ranges on its own.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/readme/chart-span-dark.png">
  <img src="docs/readme/chart-span-light.png" width="100%" alt="Chart from 5 nanoamps to 3 amps: a sleeping board at 10 microamps and its radio at 150 milliamps lie 15,000 to 1 apart, covered by the Low, Mid and High range">
</picture>

You can zoom from hours down to 50 µs.

<img src="docs/readme/zoom.gif" width="100%" alt="The app zooming from 21 seconds of a recording down to two single pulses">

<p align="center"><sub>A real recording, from 21 s down to two pulses of 0.14 ms.</sub></p>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/readme/chart-tour-dark.png">
  <img src="docs/readme/chart-tour-light.png" width="100%" alt="The app with labels: processor on, asleep, awake, the range of every sample, the pulses counted, charge and energy, the output and its relays">
</picture>

<details>
<summary><b>Ranges, shunts and settling</b></summary>
<br>

| Range | Shunt | Up to, you set it | At the start | One ADC step | Step of a reading | Drop across the shunt |
|---|---|---|---|---|---|---|
| Low | 200 Ω | 200 to 450 µA | 400 µA | 9.5 nA | 4.8 nA | up to 90 mV |
| Mid | 2 Ω | 20 to 50 mA | 20 mA | 954 nA | 477 nA | up to 100 mV |
| High | 20 mΩ | 3 A | 3 A | 95 µA | 48 µA | up to 60 mV |

A reading is the mean of two samples, 400,000 readings a second.

The shunts sit inside the voltage loop, so the output is regulated after them. The unit picks the range from every sample, or you fix it at Low, Mid or High. After a load goes, the Low range reading is within 10 % after 0.1 to 1.7 ms. After a voltage step down it can take some hundred milliseconds before the Low range is used again.

<img src="docs/readme/ranges.png" width="100%" alt="Current trace of a board going to sleep with the range track below it, showing High, Mid and Low">

<p align="center"><sub>The range track shows which range measured each sample. A real board going to sleep.</sub></p>

</details>

## Pulses and battery life

<img src="docs/readme/pulses.png" width="100%" alt="Pulse types found in the current trace with length, peak and charge">

<p align="center"><sub><b>Pulses</b> groups alike bursts, gives each group's share of the charge and the sleep current between them. A real board waking up.</sub></p>

<p align="center">
  <img src="docs/readme/battery-life.png" width="45%" alt="Battery life estimate with charge per pulse type">
</p>

<p align="center"><sub><b>Battery</b> turns the measured load into battery life, and shows what another send interval would give. Real load, with a 2,600 mAh cell entered.</sub></p>

## How it compares

PowerAnalyzer has the smallest current error at 300 µA, 100 mA and 1 A. At 5 mA it is level with the Arc Pro. My figures are measured on one unit and the others are published limits.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/readme/chart-error-dark.png">
  <img src="docs/readme/chart-error-light.png" width="100%" alt="Chart of the current error as a share of the reading at 300 microamps, 5 milliamps, 100 milliamps and 1 amp. PowerAnalyzer 0.07, 0.12, 0.04 and 0.1 percent, beside Joulescope JS320, Otii Arc Pro and Nordic PPK2">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/readme/comparison-dark.png">
  <img src="docs/readme/comparison-light.png" width="100%" alt="Table: PowerAnalyzer beside Nordic PPK2, Otii Arc Pro and Joulescope JS320. Output, accuracy, connections, sample rate and resolution">
</picture>

PowerAnalyzer: averages, measured on one unit after calibration, at the nearest measured points, against a 6.5 digit multimeter, whose own error is not included. Others: limits from the makers' published specifications, worked out at the same point.

Short peaks: PowerAnalyzer passed 5 A for about 25 µs in tests, into an empty capacitor. Arc Pro as its maker states it. Current resolution: for PowerAnalyzer the smallest step of a reading in the Low range, at 400,000 readings a second. A reading is the mean of two samples, and one ADC step is 9.5 nA. JS320 at 10 readings a second, PPK2 and Arc Pro as their makers state it. 3 A needs a 24 V DC supply, less current at very low voltages. December 2026.

Sources: [PPK2](https://docs.nordicsemi.com/r/bundle/ug_ppk2/page/ug/ppk/ppk_measure_accuracy.html), [Otii Arc Pro](https://docs.qoitech.com/en/user-manual/arc), [Joulescope JS320](https://docs.joulescope.com/en/products/js320/guide/specifications.html).

<details>
<summary><b>The table as text</b></summary>
<br>

| | **PowerAnalyzer** | Nordic PPK2 | Otii Arc Pro | Joulescope JS320 |
|---|---|---|---|---|
| **Source** | | | | |
| Output voltage | **0 to 15 V** | 0.8 to 5 V | 0.5 to 5 V | Measures only |
| Output current, continuous | **3 A** | 1 A | 2.4 A | Measures only |
| Output current, short peaks | **5 A** | 1 A | **5 A** | Measures only |
| Output power, continuous | **45 W** | 5 W | 12 W | Measures only |
| **Accuracy** | | | | |
| Voltage error, at 5 V | **0.3 mV** | Not stated | 6.5 mV | 5.5 mV |
| Current error, at 300 µA | **0.2 µA** | 36 µA | 0.35 µA | 1.25 µA |
| Current error, at 5 mA | Under 6 µA | 600 µA | **5 µA** | 17.5 µA |
| Current error, at 100 mA | **0.04 mA** | 20 mA | 0.25 mA | 0.3 mA |
| Current error, at 1 A | **1 mA** | 200 mA | 1.15 mA | 3 mA |
| **Connections** | | | | |
| Logic lines | **8 in or out** | 8 in | 2 in, 2 out | 4 in, 2 out |
| Connection | **USB 3.0, Ethernet** | USB | USB | USB |
| **Speed and resolution** | | | | |
| Current samples, per second, at most | 800,000 | 100,000 | 4,000 | **1,000,000** |
| Voltage samples, per second, at most | 200,000 | Not stated | 1,000 | **1,000,000** |
| Current resolution | 5 nA | 200 nA | 5 nA | **0.1 nA** |

</details>

## Resolution and noise

These are typical measurements from one unit, so please don't read them as guaranteed limits.

<details>
<summary><b>All figures and their conditions</b></summary>
<br>

| Figure | What it means | Condition |
|---|---|---|
| **0 to 15 V, 3 A** | Set voltage and current limit | 24 V DC supply. Less current at very low voltages, see [Limits](#limits) |
| **5 nA** | Current resolution, the smallest step of a reading | Low range, 400,000 readings a second. One ADC step is 9.5 nA |
| **800 kSPS** | Current samples a second, 16 bit, voltage 200,000 | All sent to the computer. The app shows the mean of two |
| **450 µA, 50 mA, 3 A** | Highest end of the three ranges | Low can be set from 200 µA and starts at 400 µA. Mid can be set from 20 mA and starts there |
| **Under 15 µs** | Switching to another range | Electronic load |
| **0.7 to 1.6 µA rms** | Noise of the Low range, every sample | 5 to 12 V output, 24 V DC supply, nothing connected |
| **35 nA rms** | The same at 10 readings a second | 8.25 V output, 24 V DC supply, nothing connected |
| **5 nA rms** | The same as 1 s averages | 3.3 V output, nothing connected |
| **Within 1 mV** | Output voltage, 0.1 to 15 V | No load, settled, remote sense off |
| **0.45 mV rms, 3.9 mV peak to peak** | Output noise, 20 MHz | At 1 and 10 V, 10 µF at the posts, 1x probe, over 20 µs, no load. 0.59 mV rms at 15 V |
| **238 µV and 839 µA** | Step of the set voltage and of the limit | Design value |

</details>

## The app

Open `http://10.77.0.1` over USB, or the unit's address over Ethernet. There is nothing to install.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/pulse-overlay.png" width="100%" alt="3,622 pulses of a board drawn over each other"><br><sub><b>Overlay:</b> 3,622 real pulses of one board over each other. Recordings can be laid over each other too, up to 5 over one.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/sequence.png" width="100%" alt="Voltage sequence with ramp, hold and step"><br><sub><b>Sequence:</b> 256 steps of level, ramp, sine or square, timed by the unit. Demo signal.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/startup-runs.png" width="100%" alt="Current of ten start-ups drawn together with their spread"><br><sub><b>Repeat start-up:</b> 2 to 100 starts over each other. Demo signal.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/battery-emulator.png" width="100%" alt="Choosing a battery type and curve to emulate"><br><sub><b>Battery mode:</b> the output follows a battery curve as charge is drawn. Demo signal.</sub></td>
</tr>
</table>

The app also has an I/V sweep, math traces, cursors, marks, pass and fail checks, a simulated battery (NMC, LiPo, LFP, alkaline, CR2032 and more, or your own curve), windows for a second screen, five themes and a guide on **F1**.

<details>
<summary><b>Statistics, spectrum, trigger and logic</b></summary>
<br>

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/statistics-histogram.png" width="100%" alt="Current statistics beside a histogram from 1 uA to 1 A"><br><sub><b>Statistics and histogram:</b> mean, charge, energy and peak of a selection. Real recording.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/spectrum.png" width="100%" alt="Current spectrum with the strongest lines"><br><sub><b>Spectrum:</b> the current up to 200 kHz. Real recording.</sub></td>
</tr>
<tr>
<td width="50%" valign="top"><img src="docs/readme/trigger-captures.png" width="100%" alt="Captures taken by a current trigger, with the selected pulse"><br><sub><b>Trigger:</b> edge, longer, shorter or missing. Two real wake-ups.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/logic.png" width="100%" alt="Eight logic lines with levels and traces"><br><sub><b>Logic:</b> eight lines, in or out. Reads and sends UART, I2C and SPI. Demo signal.</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Recordings and files</b></summary>
<br>

**Record** keeps every reading at 400 kSPS for a set time or until you stop, or the mean, lowest and highest of each block for long runs. **Record from power-on** catches the start-up, and **Keep last 30 s** saves what you just saw.

| File | Holds |
|---|---|
| `.pacap` | Every sample as it came from the unit, about 3 MB a second, or block means |
| `.paproj` | A project: recordings, notes, checks and layout |
| `.csv`, `.png`, `.html` | Table, picture, report |

The unit sends every sample it takes. A computer at full load or a page reload can lose some, and the app counts them and marks the place.

</details>

## Current limit and protection

<p align="center">
  <img src="docs/readme/diagrams/output-area.jpg" width="75%" alt="Diagram: output current against output voltage">
</p>

<p align="center"><sub>You get 3 A over nearly the whole range and less at very low voltages.</sub></p>

<img src="docs/readme/diagrams/limit-modes.jpg" width="100%" alt="Diagram: voltage and current at the limit in the three modes">

<p align="center"><sub>Voltage and current at the limit, in each mode.</sub></p>

There are also over-voltage and over-current trips, a short guard, ceilings for voltage and current, and a watchdog. The output is always off when you power up. A relay disconnects the posts, and a discharge circuit can pull them down after you switch off.

<details>
<summary><b>What happens at the limit</b></summary>
<br>

If your board tries to draw more than the limit, the supply switches from constant voltage to constant current. You pick what it does from there.

| At the limit | What it does |
|---|---|
| **Hold current** | Stays at the limit. Into a wire short it holds the set current up to 1 A, and higher limits come down to about 1.05 A |
| **Fold back** | When the voltage falls under about 1 V, as into a short, drops to 100 mA and tries the set limit once a second |
| **Turn off** | Switches the output off after 1 ms to 10 s, 100 ms by default, and shows a fault |

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/source-wide.png" width="100%" alt="The set voltage panel of the app with presets"><br><sub>Set voltage, with presets.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/protection.png" width="100%" alt="The protection settings: over-voltage and over-current trips, short guard and ceilings"><br><sub>Trips, short guard and ceilings.</sub></td>
</tr>
</table>

</details>

<details>
<summary><b>Sense wires</b></summary>
<br>

Two sense wires hold the voltage at your board instead of at the posts. They follow the load and add at most 1 V.

<p align="center">
  <img src="docs/readme/diagrams/sense-wires.jpg" width="65%" alt="Diagram: two leads and two thin sense wires from the unit to a board">
</p>

<p align="center"><sub>Sense wires go to the same two points as the leads.</sub></p>

</details>

## Using it without a computer

A 3.5 inch display (480 x 320), 22 keys, a knob and a POWER key. From the panel you can set and switch the output, zero the reading, plot with cursors, read statistics and run a sequence. Hold the knob for 1.5 s and the output goes off from any page. The graph moves at about 62 frames a second.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/display-home.png" width="100%" alt="The home page of the display with volts, amps, watts and energy"><br><sub><b>Home:</b> volts, amps, watts, energy, range and state.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/display-graph.png" width="100%" alt="The graph page of the display with moving traces and cursors"><br><sub><b>Graph:</b> traces with cursors.</sub></td>
</tr>
</table>

<details>
<summary><b>More pages of the display, and the panel</b></summary>
<br>

<p align="center">
  <img src="docs/readme/scene-panel.jpg" width="70%" alt="Render of the front panel, switched on: display, keys, knob and the green POWER key">
</p>

<p align="center"><sub>Render: the front panel, switched on.</sub></p>

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/display-stats.png" width="100%" alt="The statistics page of the display"><br><sub><b>Stats:</b> the figures of the run.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/display-output.png" width="100%" alt="The output setup page of the display"><br><sub><b>Output:</b> set values and limits.</sub></td>
</tr>
</table>

<p align="center"><sub>Display pages with demo values.</sub></p>

</details>

## Automation

| Way in | What you get |
|---|---|
| **SCPI**, port 5025 | 156 commands, 3 programs at once |
| **HiSLIP**, port 4880 | VISA programs |
| **Raw samples**, port 5026 | The sample stream, one program at a time |
| **Python** | The package in [`python/`](python/README.md), Python 3.9 or newer, no other packages |

Every command is in the [programming manual](docs/manuals/PowerAnalyzer-Programming-Manual.pdf). SCPI and the app work over Ethernet and over USB. Install the package from the source folder with `pip install ./python`, then:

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

## Inside

<img src="docs/readme/photo-inside.jpg" width="100%" alt="The full instrument open: display board, main board and power supply module">
<sub>The full instrument, open: display board, main board and the AC to DC module.</sub>

<img src="docs/readme/diagrams/block-diagram.svg" width="100%" alt="Block diagram: power input, pre-regulator, linear stage, shunts, output, converters, two processors, front panel and computer links">

A buck pre-regulator keeps about 0.4 V above the output, and a linear stage sets the exact voltage and limit. A hardware timer starts each conversion, so using the keys or the knob doesn't shift the samples.

The bill of materials of the two boards lists 608 parts, each with an LCSC number. [Hardware](hardware/README.md) gives the boards and the values to fit.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/board-main-5x4.jpg" width="100%" alt="Render of the main board"><br><sub>Main board. Render.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/board-panel.jpg" width="100%" alt="Render of the front panel board"><br><sub>Front panel board. Render.</sub></td>
</tr>
</table>

<details>
<summary><b>Signal path and key parts</b></summary>
<br>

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

</details>

<details>
<summary><b>How the case goes together</b></summary>
<br>

<img src="docs/readme/case-full-exploded.jpg" width="100%" alt="Exploded render of the full instrument: case parts, both boards, the AC to DC module and the mains inlet">

<p align="center"><sub>Render: how the full instrument goes together, with the AC to DC module and mains inlet at the left.</sub></p>

</details>

## Open the circuits

I redrew the analog sections like the schematic pages, with the same part names. They run in your browser in [BetterSPICE](https://github.com/arwidcool/BetterSPICE) with real part models. Where a part has no model, the circuit says what stands in for it.

<table>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=aOwVYZ1Y3W7duBF-FYK9pbUkJVKU7pxkvWiRdLN20BRIjUBH4rFl60gCRf8l8APtA_QF-gD7TMUM9Zv6pIv4wjwjcb4ZznwcjviV7oaS5oLRtjhYmtOLbu_J4Avnc9J2pLxzzraeuLvhmtSt74i_tmRfN946sivaW8poWXh71bknmtP33YN1p23RPH2xjjJa2aF0de_rrqU5_XBtSQ8zyPBQ-_KalE032IF0gGtSTv7z7zPS7Yk99P6JlEVflLXv3BCRUyIjSd798TtxdqgH3znS3zXNgN5cFd6SqntoydB0D80TI0Nw892vF2c_fyBdb9thfEeKtsJ308IGXzwN5K6trCMJOY3Ix2vb4ozRR9RmpCDeFe1oGxys7cr67CvZdw4ft_ZxjGNEPrinnAzWk_OU-I4ITm7_-B09eSjAxNofCHREGR3qA82_0srTnEeccy4YHXprK5QNo_fnRXtlaS4VTr5rCm9B42D9dVfRnF7ZAlIw-K4HHcXooXi88LafEZ-fGe0L5weaf_pKa1D6R91SRv1TD1y4r0rKaF-3MOGTZjK7ZJ80i-PLS0Z7MHZPc5k8P7NR-0KslEP8VgBCMwEIQo6jYiKFMYZxhgSqSHD3vtvvR88dPOQRl_ATngo-_S3W3zs7DCsH-rtmsCv7sWRCXTIcs8WeoDln9F7SXDH6UFf-GkzFjPbW1V01elDZpniafagHG6KoGN0XTTMKiy9v5OJIVXfV2g-JIWQwysWPepjywhPFE8Noi_vS4XNpeKoZ3d3TPBZRxmgNP2G-YPTQVbaB8L97_TepT2FL3nQQxDRVwp4YRuvb_Ygea2FiRuvBTeakZvQAgtGMtg6N3t_Ag0Qy2tQ7mtNDXbquLPoTIX_6tf18YQ91BG_w_UV350pYqCse6OjNXyEIWtuytLudMXy_y7iYXr6tWyCuFFlqnhm9L1xdtJ7m9IttraNzEM_jJYjODutUaiaBOrFmsZhD6EZeLGl4vUpDWfQrhCQJCEmyRighatKepBu36soWzeLWG3E8twrhGIwy3eRW2BMh10nNQjrh4ZRMuUrmu3fio5Bv6fcC9NvKk_7QrSOkJZNAds2ZNOCQAXkmve9ofiIiI2NGb3uaxzGj9xVAgHtNcdhVBboEzoaaI-KJjEh7d0VzATujvBogarGK7UkGYnWoYZVRKu2J4OFJ8Uhzie8RVig2ByUZ6SoihRMC98xISsWo9zjRLLH557nk73nyBgjlHaYgH2O7CRceNis-Jcf4pBMWY7QMjN_yaUWo8_QoBGeJDAFP9BpCym8wflu50bdrUqaGxUDKVLEYKmRqWLKQcwd1TwsoTVMgXr02KoUNv3M011FqIJYl_IwzHQhX3liIbSyVPREC5AELnsX8wZN9iQHPjJgLBebnNpQIKEW1283VaUpdJNKQvRo7iEhxsIi1BS2mWo7vfSg-Wcro4QaNxcC3ww0W0TjLMhCG-UVbBo8ZbRFJa-hPECTLUhmqFPzWKaM9ojMKHgocD1jJHRoCTYdmtMkYhbkGjARmekfzFJl1X-xprrJIS-QPzYWKEuAiokhh4Hnw1yiBb9DfFM4pQNWRBN3HMmhoaQyjj36Hvj3CDBklAn7WNI-nuloe-p8GX7RV4apod-O_KaiNH_q6tJuiqjJZJio1pYqlUbt4W1QF55sdUNl9cdf4VfHSx4tXKoBuDEe1KV4m4sok9kTosMsiLhM9lwMVKlmG7OOwUh24NtP09CIRms4bPeNcBnYuxxgcNutjSoItPKZklJlMBW5hTYiVyOJQF0ZOCg6FDCqHiGQqXzy3-uvPuOA_cXAZm3Bry6Qye7vTqdnGWBm5ibGzpa_39abSCH6sTkBwsxBkFf9vqdmcXmOD_eIBZnQ4aWBU6wMMQ2JSRu14xsffO8zedkV1zNVsNJHpb6piYhYnf_n7-jy8aqtNy7j0ihsNeUxj05ttVOKjKuaYSnJMRa4XtFFRx1SSlCn-ooo-pgKZSV9USY-pZFuVS2hIISeTz2zqHaEBUmxqg6CZUWxqabD3YPBfBZ7FGdtsbTZxELnDgp9jmlk2StCcMj02EQAveBBwBCk08TCyuaWHFp_J8R2OIAU9aPcZ_J8kxaaWHD8BGPyPRylmkFdcqpmkEVNiGBBThjCMFnDEoKg5RMkYhhCiKSgqSGZByWZM7AhBL3QEMDLNRwlGQIlHlFjNM7H1m99h37XWS-QiQZfBUhOkdJbmo59h0qYiAZJKRymF1aKE47J22KuwdsWDpDgLnGWBu2AdJWxQZglbDLCuRZC0gNyihCNI8ZjpOJtZgP0lUAclLEZrSSKRUMIqMkqX0FvubBO-OMcrh_cfzz9fUEYLT_Ng5RKY37tuZ8PE27qFnXNPR3X41lndIFST8kgnWnZN52hO__I6O5USdttQdrDdOOzCF9DOi7ohxR4uNYb5AmRCHSvtgnp2pl9x_v9Rf4FP8hFkbA8XkPjNqTo7exmkXoG8Hi8G5suX8VCAD_fVGTHjyrNXZ6lYcAXE8soV_XVdbqLp7eO8RMnAN3zyQ1dAQ_0ltOD2sW8KaP-9u7OrFW2NqcXYh-WmJdwGMYR3kBD4zB7mS53v3drMLogjNoVkWbQy-351DbUoQ2v9bZaPACYJ1qM5Zk33gFdBPwomxQI23XXBDZGUnLRnMyqPsiMYRkLTNmOc28H6H3IGgNIF6Oejd13_ah9euiv7M75ug3e2cAnX3ISe5IfiqJNVUqCzPqnbnEwfjGTvugOp_UCqwhfDtbWe7OurO2eHaOP35fN_AQ"><img src="docs/readme/circuits/circuit-soft-start.jpg" width="100%" alt="Schematic: Soft start"></a><br><sub><b>Soft start.</b> A slow gate lets the power switch fill the input capacitors without a current rush. <a href="https://app.bspicesim.com/#c=aOwVYZ1Y3W7duBF-FYK9pbUkJVKU7pxkvWiRdLN20BRIjUBH4rFl60gCRf8l8APtA_QF-gD7TMUM9Zv6pIv4wjwjcb4ZznwcjviV7oaS5oLRtjhYmtOLbu_J4Avnc9J2pLxzzraeuLvhmtSt74i_tmRfN946sivaW8poWXh71bknmtP33YN1p23RPH2xjjJa2aF0de_rrqU5_XBtSQ8zyPBQ-_KalE032IF0gGtSTv7z7zPS7Yk99P6JlEVflLXv3BCRUyIjSd798TtxdqgH3znS3zXNgN5cFd6SqntoydB0D80TI0Nw892vF2c_fyBdb9thfEeKtsJ308IGXzwN5K6trCMJOY3Ix2vb4ozRR9RmpCDeFe1oGxys7cr67CvZdw4ft_ZxjGNEPrinnAzWk_OU-I4ITm7_-B09eSjAxNofCHREGR3qA82_0srTnEeccy4YHXprK5QNo_fnRXtlaS4VTr5rCm9B42D9dVfRnF7ZAlIw-K4HHcXooXi88LafEZ-fGe0L5weaf_pKa1D6R91SRv1TD1y4r0rKaF-3MOGTZjK7ZJ80i-PLS0Z7MHZPc5k8P7NR-0KslEP8VgBCMwEIQo6jYiKFMYZxhgSqSHD3vtvvR88dPOQRl_ATngo-_S3W3zs7DCsH-rtmsCv7sWRCXTIcs8WeoDln9F7SXDH6UFf-GkzFjPbW1V01elDZpniafagHG6KoGN0XTTMKiy9v5OJIVXfV2g-JIWQwysWPepjywhPFE8Noi_vS4XNpeKoZ3d3TPBZRxmgNP2G-YPTQVbaB8L97_TepT2FL3nQQxDRVwp4YRuvb_Ygea2FiRuvBTeakZvQAgtGMtg6N3t_Ag0Qy2tQ7mtNDXbquLPoTIX_6tf18YQ91BG_w_UV350pYqCse6OjNXyEIWtuytLudMXy_y7iYXr6tWyCuFFlqnhm9L1xdtJ7m9IttraNzEM_jJYjODutUaiaBOrFmsZhD6EZeLGl4vUpDWfQrhCQJCEmyRighatKepBu36soWzeLWG3E8twrhGIwy3eRW2BMh10nNQjrh4ZRMuUrmu3fio5Bv6fcC9NvKk_7QrSOkJZNAds2ZNOCQAXkmve9ofiIiI2NGb3uaxzGj9xVAgHtNcdhVBboEzoaaI-KJjEh7d0VzATujvBogarGK7UkGYnWoYZVRKu2J4OFJ8Uhzie8RVig2ByUZ6SoihRMC98xISsWo9zjRLLH557nk73nyBgjlHaYgH2O7CRceNis-Jcf4pBMWY7QMjN_yaUWo8_QoBGeJDAFP9BpCym8wflu50bdrUqaGxUDKVLEYKmRqWLKQcwd1TwsoTVMgXr02KoUNv3M011FqIJYl_IwzHQhX3liIbSyVPREC5AELnsX8wZN9iQHPjJgLBebnNpQIKEW1283VaUpdJNKQvRo7iEhxsIi1BS2mWo7vfSg-Wcro4QaNxcC3ww0W0TjLMhCG-UVbBo8ZbRFJa-hPECTLUhmqFPzWKaM9ojMKHgocD1jJHRoCTYdmtMkYhbkGjARmekfzFJl1X-xprrJIS-QPzYWKEuAiokhh4Hnw1yiBb9DfFM4pQNWRBN3HMmhoaQyjj36Hvj3CDBklAn7WNI-nuloe-p8GX7RV4apod-O_KaiNH_q6tJuiqjJZJio1pYqlUbt4W1QF55sdUNl9cdf4VfHSx4tXKoBuDEe1KV4m4sok9kTosMsiLhM9lwMVKlmG7OOwUh24NtP09CIRms4bPeNcBnYuxxgcNutjSoItPKZklJlMBW5hTYiVyOJQF0ZOCg6FDCqHiGQqXzy3-uvPuOA_cXAZm3Bry6Qye7vTqdnGWBm5ibGzpa_39abSCH6sTkBwsxBkFf9vqdmcXmOD_eIBZnQ4aWBU6wMMQ2JSRu14xsffO8zedkV1zNVsNJHpb6piYhYnf_n7-jy8aqtNy7j0ihsNeUxj05ttVOKjKuaYSnJMRa4XtFFRx1SSlCn-ooo-pgKZSV9USY-pZFuVS2hIISeTz2zqHaEBUmxqg6CZUWxqabD3YPBfBZ7FGdtsbTZxELnDgp9jmlk2StCcMj02EQAveBBwBCk08TCyuaWHFp_J8R2OIAU9aPcZ_J8kxaaWHD8BGPyPRylmkFdcqpmkEVNiGBBThjCMFnDEoKg5RMkYhhCiKSgqSGZByWZM7AhBL3QEMDLNRwlGQIlHlFjNM7H1m99h37XWS-QiQZfBUhOkdJbmo59h0qYiAZJKRymF1aKE47J22KuwdsWDpDgLnGWBu2AdJWxQZglbDLCuRZC0gNyihCNI8ZjpOJtZgP0lUAclLEZrSSKRUMIqMkqX0FvubBO-OMcrh_cfzz9fUEYLT_Ng5RKY37tuZ8PE27qFnXNPR3X41lndIFST8kgnWnZN52hO__I6O5USdttQdrDdOOzCF9DOi7ohxR4uNYb5AmRCHSvtgnp2pl9x_v9Rf4FP8hFkbA8XkPjNqTo7exmkXoG8Hi8G5suX8VCAD_fVGTHjyrNXZ6lYcAXE8soV_XVdbqLp7eO8RMnAN3zyQ1dAQ_0ltOD2sW8KaP-9u7OrFW2NqcXYh-WmJdwGMYR3kBD4zB7mS53v3drMLogjNoVkWbQy-351DbUoQ2v9bZaPACYJ1qM5Zk33gFdBPwomxQI23XXBDZGUnLRnMyqPsiMYRkLTNmOc28H6H3IGgNIF6Oejd13_ah9euiv7M75ug3e2cAnX3ISe5IfiqJNVUqCzPqnbnEwfjGTvugOp_UCqwhfDtbWe7OurO2eHaOP35fN_AQ">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=0GJ1_uVYzW7bOBB-FWL2uGNVpEj93ZwGzRbYzQZJmj0ERiFLjK1GlgSKtpsWeaB9mX2mBUnJlpK4KPa6uTBjznwcfvNjjr_DssshpQh1tpGQwq0qVyupSFm3W52SVjVa5loWRDeE-uQOEPJMy1WjniCFq2Yv1bzOqqdvUgFCIbtcla0um9pgrSXRPZ6WalPWWUV09ig70m6rTnbkQTUb0mx1VxbSI3PSbdVKkrzKNi3pSt2RTBNtUHprJIz55J-_SVVuzLbZy7dKyVqTrC6I3jek22RVRYqyKWRH1k1VWK3l9uFhuBZZSr2XsiYr1WzrwloGXkDuPHK7VlIO3mVKlTuZuj2017e6m7Ledlb0yK16SgkV5O5gVBdkn-l8bY-dXEhnShse94169AChzZTuIL3_DmUBKVx3zVblEhD0U2tioWRntMraKN0zH5m_wHvGzbpAaCH9DgpS4T8_Y49xZZ04QuzafTXCCHxkbIF2DQ8YbVPW1pF7H80JvuebPzoRfD-Z_GHgBcdtxqe78YttMbWOxtB8IvgU6UgW4oU48WqCE_kUZ2PlWLyUx8bm_wUaAkf8XVye0yN7q7p4Qd6BtKPJOfPnRxObdyOjGLnhIcYgOfC93EFKAy-KWYhQGsl4RBHKDlLmURYGVM4oQ6ghpR6LfYGgOqvGRcSiCGHTFLKCFG7--ECZOd9-8NE4lPhJGFAqw4eCR3EYA0JVLiGFNqu_lPpd--WdH3rkypV22dTkXO7KXHbvwlngkdu7m3cO1dNftTO-cZmZgsr27nKbrIX03ke6QMi_-JAyOaP-M8IuU2VWa0jhm6ylgjFPZz_BE4_-5zxdXJ6zUyk4pueYgdcJO9U0KDeJh_d0koAKUsb8cQrTF5Fh48bDkIeu8XBu1tDIA5aLBfODxMSC2lj4nohEIvgQjUTEEQ_RBlSECFqbeFEWMy5nUU8M9QaEx7I2XnX5utH68QmOUTyb3wp-AxP6OqlK2U34C07xZ64Sv0UgP0VgwJFT0zE5cjEmkNqWMukc_GTn4G_G7RMbOVrtqm5dPuiRmaAYRAu8F8yY4z1PnC9CIGe9bIpGBEZv8E23BaRCzhKEh2xTVk8WPJ-SRjUXE8rEKd_d4a98fx-PfM-zdmTBKQYmT7gw6-CWeWXIWTRG4KcQROIQwuCHCBeX5-Ept7mPgXjt9sXleXTKJBRvmlwnwankiPqKMGv8o-S4Uk0uu65Rp5DC0IXSrNFrpGmexSdvEE5itUDYl-Yc2zmYj7FrBvZ_GrrnhPkMKevbBLPS0DSMCg7vDttCjGT37Iqs17QtAl119S8UDI7vFafpmoeVgsEutHahs7MWeHijDJpD_QUJ8t5PW43oygptrDm6iB-kIQlZb2dR7IpDHTkIMWiaEBh3BDtKfYXZTzFkbs9a4KE6ncQcilnZROIogl4KBik6Sn2q25rG0HeVbVc04bSSBYy4O90WBYaiLxExSKJPH2cX9GnpGzuLYlecpKzF9J0k_P6EBUKVLWXlXqbDWHD98eLzx8vPf366BYRMQ-qyY2Hycqxz_vF6UHB0vVT44_2ng4K9rUnTVjVL6Q60Z0MK8-nLHw5fC7vB3GUzdHljSsFHyJuqUZDCL_F8zs9i298GuLPR-_8NrD4h3wL78CE88_0J2G1jfWtHVf0SsI_kAEhHgO-TOWMR2Hub-cnxLE1b_jXwgrsBoi8L6PRTZehbZuYg1WhIGcIO0sALLLuvTW0WvjL9oYlNlhcmxsWVytp1mbvg9LfU0j54nJcYLNB98lPTY1d-k_YC8mtbZWUNqVZbaZx6E1wcwf8yU1X6eprrdPbUHWa6me_xfqKLzNQ2CRTppOxIXsmsdlMdkcVKdt7BL3rSkeToyNXr4fUI4AVv586boNT3xGQw4sdTRlMnktmEPd9LTkDyGGn8Oh6Or__kpEFMTnv5W7lak6YmQ_GnLige-b3Zp4YdI_yE4wzFKNQ3OquLWVmnkwHavrbfz0nW2UHfPb7JMssfTX6ZFSc_LGRE2B8LDnP10QmT6OXGfMcW2j4rEoSulbJwM4YZDwXC7jqrV4Yvar5J66LZD9vU2m-rTEsD0ummHW1tsq83WrbDM2wj9boxF15JU1TPz_8C"><img src="docs/readme/circuits/circuit-trigger-input.jpg" width="100%" alt="Schematic: Trigger input"></a><br><sub><b>Trigger input.</b> A clamp, a resistor and two diodes protect the buffer behind the trigger terminal. <a href="https://app.bspicesim.com/#c=0GJ1_uVYzW7bOBB-FWL2uGNVpEj93ZwGzRbYzQZJmj0ERiFLjK1GlgSKtpsWeaB9mX2mBUnJlpK4KPa6uTBjznwcfvNjjr_DssshpQh1tpGQwq0qVyupSFm3W52SVjVa5loWRDeE-uQOEPJMy1WjniCFq2Yv1bzOqqdvUgFCIbtcla0um9pgrSXRPZ6WalPWWUV09ig70m6rTnbkQTUb0mx1VxbSI3PSbdVKkrzKNi3pSt2RTBNtUHprJIz55J-_SVVuzLbZy7dKyVqTrC6I3jek22RVRYqyKWRH1k1VWK3l9uFhuBZZSr2XsiYr1WzrwloGXkDuPHK7VlIO3mVKlTuZuj2017e6m7Ledlb0yK16SgkV5O5gVBdkn-l8bY-dXEhnShse94169AChzZTuIL3_DmUBKVx3zVblEhD0U2tioWRntMraKN0zH5m_wHvGzbpAaCH9DgpS4T8_Y49xZZ04QuzafTXCCHxkbIF2DQ8YbVPW1pF7H80JvuebPzoRfD-Z_GHgBcdtxqe78YttMbWOxtB8IvgU6UgW4oU48WqCE_kUZ2PlWLyUx8bm_wUaAkf8XVye0yN7q7p4Qd6BtKPJOfPnRxObdyOjGLnhIcYgOfC93EFKAy-KWYhQGsl4RBHKDlLmURYGVM4oQ6ghpR6LfYGgOqvGRcSiCGHTFLKCFG7--ECZOd9-8NE4lPhJGFAqw4eCR3EYA0JVLiGFNqu_lPpd--WdH3rkypV22dTkXO7KXHbvwlngkdu7m3cO1dNftTO-cZmZgsr27nKbrIX03ke6QMi_-JAyOaP-M8IuU2VWa0jhm6ylgjFPZz_BE4_-5zxdXJ6zUyk4pueYgdcJO9U0KDeJh_d0koAKUsb8cQrTF5Fh48bDkIeu8XBu1tDIA5aLBfODxMSC2lj4nohEIvgQjUTEEQ_RBlSECFqbeFEWMy5nUU8M9QaEx7I2XnX5utH68QmOUTyb3wp-AxP6OqlK2U34C07xZ64Sv0UgP0VgwJFT0zE5cjEmkNqWMukc_GTn4G_G7RMbOVrtqm5dPuiRmaAYRAu8F8yY4z1PnC9CIGe9bIpGBEZv8E23BaRCzhKEh2xTVk8WPJ-SRjUXE8rEKd_d4a98fx-PfM-zdmTBKQYmT7gw6-CWeWXIWTRG4KcQROIQwuCHCBeX5-Ept7mPgXjt9sXleXTKJBRvmlwnwankiPqKMGv8o-S4Uk0uu65Rp5DC0IXSrNFrpGmexSdvEE5itUDYl-Yc2zmYj7FrBvZ_GrrnhPkMKevbBLPS0DSMCg7vDttCjGT37Iqs17QtAl119S8UDI7vFafpmoeVgsEutHahs7MWeHijDJpD_QUJ8t5PW43oygptrDm6iB-kIQlZb2dR7IpDHTkIMWiaEBh3BDtKfYXZTzFkbs9a4KE6ncQcilnZROIogl4KBik6Sn2q25rG0HeVbVc04bSSBYy4O90WBYaiLxExSKJPH2cX9GnpGzuLYlecpKzF9J0k_P6EBUKVLWXlXqbDWHD98eLzx8vPf366BYRMQ-qyY2Hycqxz_vF6UHB0vVT44_2ng4K9rUnTVjVL6Q60Z0MK8-nLHw5fC7vB3GUzdHljSsFHyJuqUZDCL_F8zs9i298GuLPR-_8NrD4h3wL78CE88_0J2G1jfWtHVf0SsI_kAEhHgO-TOWMR2Hub-cnxLE1b_jXwgrsBoi8L6PRTZehbZuYg1WhIGcIO0sALLLuvTW0WvjL9oYlNlhcmxsWVytp1mbvg9LfU0j54nJcYLNB98lPTY1d-k_YC8mtbZWUNqVZbaZx6E1wcwf8yU1X6eprrdPbUHWa6me_xfqKLzNQ2CRTppOxIXsmsdlMdkcVKdt7BL3rSkeToyNXr4fUI4AVv586boNT3xGQw4sdTRlMnktmEPd9LTkDyGGn8Oh6Or__kpEFMTnv5W7lak6YmQ_GnLige-b3Zp4YdI_yE4wzFKNQ3OquLWVmnkwHavrbfz0nW2UHfPb7JMssfTX6ZFSc_LGRE2B8LDnP10QmT6OXGfMcW2j4rEoSulbJwM4YZDwXC7jqrV4Yvar5J66LZD9vU2m-rTEsD0ummHW1tsq83WrbDM2wj9boxF15JU1TPz_8C">Open and run</a></sub></td>
</tr>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=iXg9AZ1ZW1PcyA7-K64-L5BonL769kYgSWUrC1uBsFu1h0N5PD2ME4_t2J4BNsV_P6VuXwkmyfJAj2zpa0ktq6Xub2RZJyRiQPJ4q0lELousiW-0kxVFGTmb4tZpNtopdk25a5xNka1qRzmXBEgSN_qmqO5JRP4obnV1lMfZ_T-6IkBWuk6qtGzSIicRudhoJ96WWbpOdeUkxbaMK12PYW_TZmPoWjfOPs522onzlVM3WleWMUtzHVdOpW92WdwUlescOVkRr5xi7QjnyKlv0ybZ6NopciNarNeuczHMsErL2lkXlRM722Kr88ZwJcVW184yTr64zkV1HznJJs5vtJ0R0ZNdVSFzmjsfingFTlE52_iLdo5F6NTbOMt05RIgdbol0Teyakik9MIHUpdar0hEXUqpArL_iLgkYtTwog0aBba62RQrEpEbHaPj6qYorZQEso3vzhtdWsiHByBlXDU1if7-RlKUuSwrTYA09yWu236VECBlmiPH34ICC64AR86vroCUON2eRMr1Hh6gRfjExABQ75bJl2aEISkweQVm9HAUwEIcvfa5h8877DLNi11DIvL-NMqcN_jv3elJtHTOPl1ElXN08luEFjZpk-Fsx2fnPPQVJ0D01126R4hWke0ua1ICJC9WuiaRBLLL09bwlqXSNWnnrdCr3d9Drz0DfoV2tgJJXHYCCYm4XjA-8Mop77Kuko7ZmoTa6LuyIhExKxqG3AuYUuzFwf6AAztcMJfLQ9S5JtFICwUc5Bh7qrignDPm-pxNROYVF26oF2ye-0eqsxe7Kt6WB_sDarQ-XIwe4m-1sK-etuX5qfbDVNYrrw7YS31XHmzT_EBS2MZ3BwtJYXGwPxDWad7hK-rS4PDwqQk94KCAzbuPTVbcA3_MukqLle6Y05pETC-YBJKb70sNcj4Ez08xmiMAb35xgunSBL-0NOrFQeiqF-g4cfgSXdUtEnWZ8ZKQQA9fou5B8CLLW98u4mX9HSvlh4eHi_pr1RyMUBezqIufRz38H3-JnqSHhy-VXnjfLxsFAb9iO9MLD82ijD0TMPwnAoYCx3C5AhKXZVXckWgdZ7UGsiluSUT-rNKm0bmzroqtSfGruInrjdZN5OD3S51Lp9JrXek80eBQVyjn0llVRVnsGiduzEaTZHFdOyX-W-l9iow6j5eZRgbmes6l65wWCF9t48zJ0m3auORhnHPlkHPbAGoTrgqA-VeAI2d9Yk3abYRKH4iuqz5-93GVxrnx5krHGemneL9N82GOdLIxeB5iA47M7-dIDSjjg5ofGWUDRvtRtBi-tBuAH-B4NXwt1KV8bGkwZ2nQWhr82FIePGfqRxXMack4eKgl83AcaRnSkI4MVeEcAm8R-GMEFvhjBI_PIlDwcBvmFHw-RvADfwTw17yrQaGfGMNxJM_pSIHjsfzU0Uy2AMEYICGRdH2sKp5x7SemjgbYooy3Y2AZgjRFQAiyLQ6kskWB9NtR9BPexGlOIhb6IvQokJvlLYlCj1IuKJBtsdIZ1okfLkNqfJl-7UonEQCp4jQjEQVSmdzBmO9yyoDsi7plE8z3JQdSZ_qWRFKJgEkKZF1yEvFAep5J40DW_3ASLQSnHhNIl2m-jUuTORhI4CCugGTpkkSkSRdlXaaJfnX--uz3o3fsVZPtUT0X3xuu82JXJWbJ4lvSmvEePUfFWtGYBSpmSnimxjEvP6S5JpEQE6-rMs1H8Sxno1G1nvYEjlePy58hHC5r3czVhb60IL4ERcd1IXUD6vvBKKhEOBdUkoMK7BqrYBxUTC_C579WNWedDC2mEmPMJ6w7_ovP6uWBEohBcXwc7GZvnlftr9mP2KMW1pNjWFO-TRUTc4p5gUXw-VOKPZ_g5KzLAgoCXRZQkPx7l01yHH0GxAREQMcBgSAhe2Te7L7lc6uIz8eKmHJV_CgipDenWdiaFz42T_rf2ceUnIXxbCcUeuNOqC_thnQn6Xy2CxkI3DVDBhxboECBoO3-FdhR8MfZTnpU0i7bMaq4yUFdtjv744iHIR1nO8YFpX6f8FzKBQ-7tMeF6_Nx0uOhLy3v9Sa1-RF_Z4V5Lz0VdAlRsTD0eJ8QpfS532fDUIow_LVkeOq_KsoYtf-ZZBgz7YVLsaKJiiX3fiEZnrDRN9nX812H69nNWfDx5oyFPnc5FSEWqawt95WvQoXOMr4LVeBLD8gS22EPSPKZkoi5pqod1uf10YWSx3jO8bnA1x1g8rm0vQQFom8Qz6OBpB6QtalfFJB0ue8qGaS-rC3FPeGxEEiKlY1yPSaV1IsAyOf61kIGQLbIy0MhhA9ka94YzBwj1uXc9z0g5cacEgRAmrzYkoj7QJqq7ssnz5eBMo9498wPJQ04kKYxtvKAS3NQsf9sJhRUYjTdNalpMhXDwLOLX2-ThXF-_cr6xG3umh8s-oqtgrUIJZfK94NETBd9mojrZFM0zZf7Yd3xqGVUv653-XgLY7QtYfHHqIZdV_oriRSGclqWGAYh2qD3OqsxZe3qptji4dSuuW-dWqW17hyES7WOs2xMl5vYMOCJVhbfm1-38d6clnzdxeb4pVivcb-NmKseVeUtS2_Wu9OTUZ12k6-m5zVDdnoYi_A5EXsc85SImBPBxuLpWeSciOfNiag5kWB2Fm9OBOtj-aSIPycyqWAmIsFzIuJJkXDWFgrqaVsYfcZ-MSMzu_4mqEdCV0BuU9zI2lVjYNcO7IJA18aZBgqC9h22GxL6tgWbDrCubasXmFQiYB3SVhCA_2VLSZgUBmD90G7xCGs4cYv2YLJRI2XeWYug_1rNiSSI9kzRjNCdMJqGEm0ylBnB4y2FI1pvKDNCdwJpGub-nWlpexTTnEKgLGVG9JOlzLuw5TSjUZTJPq0MtOlVe1FzGIpW2yNRHNGThjIjUqY2MCO631BmNFTbD4oAKdOcmRHM4rWLGPSU6V4HCpcW2p3Ps78NBA4wbhZh0vn1U4kApMK5ZdhSIVJ2J8URun3VNHSGE9s603yAUjYmzAhy3JBA11mYZhlt9dp1RopPKGpLfTPCpJmASRuA81lKdRRGq5Ewch1lFBhK_57Tm1BW6x4FG1iMMtlGmZR9XJvx0ffQxbWpJ8exwzlStjzEESbFIlJctZRCTEOZESlbRmI5OVAmOPB_O7swugjeUnzCabQWrdYiaCks3eKl2fn-_tZd7Zx9unhJgMQNnk6aDwOTU_vy-Oz8-ujkt-69jdTx-8vrs08X3WsbQaPXl-dvTs_fdK-tW0evcerr15_e9tMbezDNlXh3ZLXEbZRc_vGxh2mzBambe3NpsIwrs51azjen18dn5z2v_SQnvFg7NyQSgB2ucMUge_nh5Gyk7DOzTDjNRzTD-O70pOOzhx8Do831Rhc-CLxUl2MB_2nluVFejRR6f3r98c2768GXtgl5JLzHSn80GXfV9eXHN72Uyd1PSrnKrEtVLLUNny9pvmrP901Q4Xraa7W9vSwcaYLHeiQpsgKPdv_z9q33muJGWScF7noUFWrh0hHch9FlG7EXXcMZZI_G375-67MBjY3Qxsod9ZeN9vav97I9oxoAxcmRevt2AORo-E0Vl5s0mZje6LsehQO_AvvkF25L6_QfbRZT35WZ6Q-baqdHBkynUMMUP3HR-WfcJJvxzKu07C847f1mrwKbmVMIU0N0s354dOE6yLvi-wV-BlMOmL8XlTkmb1MN_DfPdF3jk0H1fh7qhjOongfBAHq-2bW3uY8AfkXR0JRsPWYb3cvdeq3_neUcFBst4erzrm6cXDe3RfXlXwGqwOaeR3HX36v_a9BwAD3uruZtMn_iWv4nVkcF4I9MP2_ifLVI88jpbnzt_Uva1MP9i7NOb3aVrt0J_tXD_wE"><img src="docs/readme/circuits/circuit-voltage-loop.jpg" width="100%" alt="Schematic: Voltage loop"></a><br><sub><b>Voltage loop.</b> An amplifier steers the linear regulator and holds 5 V while a 3 A load switches. <a href="https://app.bspicesim.com/#c=iXg9AZ1ZW1PcyA7-K64-L5BonL769kYgSWUrC1uBsFu1h0N5PD2ME4_t2J4BNsV_P6VuXwkmyfJAj2zpa0ktq6Xub2RZJyRiQPJ4q0lELousiW-0kxVFGTmb4tZpNtopdk25a5xNka1qRzmXBEgSN_qmqO5JRP4obnV1lMfZ_T-6IkBWuk6qtGzSIicRudhoJ96WWbpOdeUkxbaMK12PYW_TZmPoWjfOPs522onzlVM3WleWMUtzHVdOpW92WdwUlescOVkRr5xi7QjnyKlv0ybZ6NopciNarNeuczHMsErL2lkXlRM722Kr88ZwJcVW184yTr64zkV1HznJJs5vtJ0R0ZNdVSFzmjsfingFTlE52_iLdo5F6NTbOMt05RIgdbol0Teyakik9MIHUpdar0hEXUqpArL_iLgkYtTwog0aBba62RQrEpEbHaPj6qYorZQEso3vzhtdWsiHByBlXDU1if7-RlKUuSwrTYA09yWu236VECBlmiPH34ICC64AR86vroCUON2eRMr1Hh6gRfjExABQ75bJl2aEISkweQVm9HAUwEIcvfa5h8877DLNi11DIvL-NMqcN_jv3elJtHTOPl1ElXN08luEFjZpk-Fsx2fnPPQVJ0D01126R4hWke0ua1ICJC9WuiaRBLLL09bwlqXSNWnnrdCr3d9Drz0DfoV2tgJJXHYCCYm4XjA-8Mop77Kuko7ZmoTa6LuyIhExKxqG3AuYUuzFwf6AAztcMJfLQ9S5JtFICwUc5Bh7qrignDPm-pxNROYVF26oF2ye-0eqsxe7Kt6WB_sDarQ-XIwe4m-1sK-etuX5qfbDVNYrrw7YS31XHmzT_EBS2MZ3BwtJYXGwPxDWad7hK-rS4PDwqQk94KCAzbuPTVbcA3_MukqLle6Y05pETC-YBJKb70sNcj4Ez08xmiMAb35xgunSBL-0NOrFQeiqF-g4cfgSXdUtEnWZ8ZKQQA9fou5B8CLLW98u4mX9HSvlh4eHi_pr1RyMUBezqIufRz38H3-JnqSHhy-VXnjfLxsFAb9iO9MLD82ijD0TMPwnAoYCx3C5AhKXZVXckWgdZ7UGsiluSUT-rNKm0bmzroqtSfGruInrjdZN5OD3S51Lp9JrXek80eBQVyjn0llVRVnsGiduzEaTZHFdOyX-W-l9iow6j5eZRgbmes6l65wWCF9t48zJ0m3auORhnHPlkHPbAGoTrgqA-VeAI2d9Yk3abYRKH4iuqz5-93GVxrnx5krHGemneL9N82GOdLIxeB5iA47M7-dIDSjjg5ofGWUDRvtRtBi-tBuAH-B4NXwt1KV8bGkwZ2nQWhr82FIePGfqRxXMack4eKgl83AcaRnSkI4MVeEcAm8R-GMEFvhjBI_PIlDwcBvmFHw-RvADfwTw17yrQaGfGMNxJM_pSIHjsfzU0Uy2AMEYICGRdH2sKp5x7SemjgbYooy3Y2AZgjRFQAiyLQ6kskWB9NtR9BPexGlOIhb6IvQokJvlLYlCj1IuKJBtsdIZ1okfLkNqfJl-7UonEQCp4jQjEQVSmdzBmO9yyoDsi7plE8z3JQdSZ_qWRFKJgEkKZF1yEvFAep5J40DW_3ASLQSnHhNIl2m-jUuTORhI4CCugGTpkkSkSRdlXaaJfnX--uz3o3fsVZPtUT0X3xuu82JXJWbJ4lvSmvEePUfFWtGYBSpmSnimxjEvP6S5JpEQE6-rMs1H8Sxno1G1nvYEjlePy58hHC5r3czVhb60IL4ERcd1IXUD6vvBKKhEOBdUkoMK7BqrYBxUTC_C579WNWedDC2mEmPMJ6w7_ovP6uWBEohBcXwc7GZvnlftr9mP2KMW1pNjWFO-TRUTc4p5gUXw-VOKPZ_g5KzLAgoCXRZQkPx7l01yHH0GxAREQMcBgSAhe2Te7L7lc6uIz8eKmHJV_CgipDenWdiaFz42T_rf2ceUnIXxbCcUeuNOqC_thnQn6Xy2CxkI3DVDBhxboECBoO3-FdhR8MfZTnpU0i7bMaq4yUFdtjv744iHIR1nO8YFpX6f8FzKBQ-7tMeF6_Nx0uOhLy3v9Sa1-RF_Z4V5Lz0VdAlRsTD0eJ8QpfS532fDUIow_LVkeOq_KsoYtf-ZZBgz7YVLsaKJiiX3fiEZnrDRN9nX812H69nNWfDx5oyFPnc5FSEWqawt95WvQoXOMr4LVeBLD8gS22EPSPKZkoi5pqod1uf10YWSx3jO8bnA1x1g8rm0vQQFom8Qz6OBpB6QtalfFJB0ue8qGaS-rC3FPeGxEEiKlY1yPSaV1IsAyOf61kIGQLbIy0MhhA9ka94YzBwj1uXc9z0g5cacEgRAmrzYkoj7QJqq7ssnz5eBMo9498wPJQ04kKYxtvKAS3NQsf9sJhRUYjTdNalpMhXDwLOLX2-ThXF-_cr6xG3umh8s-oqtgrUIJZfK94NETBd9mojrZFM0zZf7Yd3xqGVUv653-XgLY7QtYfHHqIZdV_oriRSGclqWGAYh2qD3OqsxZe3qptji4dSuuW-dWqW17hyES7WOs2xMl5vYMOCJVhbfm1-38d6clnzdxeb4pVivcb-NmKseVeUtS2_Wu9OTUZ12k6-m5zVDdnoYi_A5EXsc85SImBPBxuLpWeSciOfNiag5kWB2Fm9OBOtj-aSIPycyqWAmIsFzIuJJkXDWFgrqaVsYfcZ-MSMzu_4mqEdCV0BuU9zI2lVjYNcO7IJA18aZBgqC9h22GxL6tgWbDrCubasXmFQiYB3SVhCA_2VLSZgUBmD90G7xCGs4cYv2YLJRI2XeWYug_1rNiSSI9kzRjNCdMJqGEm0ylBnB4y2FI1pvKDNCdwJpGub-nWlpexTTnEKgLGVG9JOlzLuw5TSjUZTJPq0MtOlVe1FzGIpW2yNRHNGThjIjUqY2MCO631BmNFTbD4oAKdOcmRHM4rWLGPSU6V4HCpcW2p3Ps78NBA4wbhZh0vn1U4kApMK5ZdhSIVJ2J8URun3VNHSGE9s603yAUjYmzAhy3JBA11mYZhlt9dp1RopPKGpLfTPCpJmASRuA81lKdRRGq5Ewch1lFBhK_57Tm1BW6x4FG1iMMtlGmZR9XJvx0ffQxbWpJ8exwzlStjzEESbFIlJctZRCTEOZESlbRmI5OVAmOPB_O7swugjeUnzCabQWrdYiaCks3eKl2fn-_tZd7Zx9unhJgMQNnk6aDwOTU_vy-Oz8-ujkt-69jdTx-8vrs08X3WsbQaPXl-dvTs_fdK-tW0evcerr15_e9tMbezDNlXh3ZLXEbZRc_vGxh2mzBambe3NpsIwrs51azjen18dn5z2v_SQnvFg7NyQSgB2ucMUge_nh5Gyk7DOzTDjNRzTD-O70pOOzhx8Do831Rhc-CLxUl2MB_2nluVFejRR6f3r98c2768GXtgl5JLzHSn80GXfV9eXHN72Uyd1PSrnKrEtVLLUNny9pvmrP901Q4Xraa7W9vSwcaYLHeiQpsgKPdv_z9q33muJGWScF7noUFWrh0hHch9FlG7EXXcMZZI_G375-67MBjY3Qxsod9ZeN9vav97I9oxoAxcmRevt2AORo-E0Vl5s0mZje6LsehQO_AvvkF25L6_QfbRZT35WZ6Q-baqdHBkynUMMUP3HR-WfcJJvxzKu07C847f1mrwKbmVMIU0N0s354dOE6yLvi-wV-BlMOmL8XlTkmb1MN_DfPdF3jk0H1fh7qhjOongfBAHq-2bW3uY8AfkXR0JRsPWYb3cvdeq3_neUcFBst4erzrm6cXDe3RfXlXwGqwOaeR3HX36v_a9BwAD3uruZtMn_iWv4nVkcF4I9MP2_ifLVI88jpbnzt_Uva1MP9i7NOb3aVrt0J_tXD_wE">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=GWvqze0723LbOLK_wsJ5sROIAUAABPnmOJfKVsaZysU7VbNeFyVBNhNJ1JCUncxUPmh_5nzTqW6AJGibyqVqX05NHtxsAWg0uoG-AfmLzJsFyTkl22JjSU5e1NUmuqnWbXFlo7aKFvu6tts2WpebsqVRsV1GRdRcV3UbLcp6sS9bQsmiaO1VVX8hOfm1urX1ybZYf_nT1oSSpW0Wdblry2pLcvK0aq-jdVXtmqhoo9uq_hRH_yzb64iz6H__E7XXNqr27W7fRtfVetlEKjr3HUTXvq6KZXRb7dfLqC0-2UjEKjqhUVNha89uVe2wvYmqG1vDbDw6QfahW7fAVbFeN7BMARO9v7bbkIeycSu1y3xEvGmLL40nGUcnq9bW2O7EEhBYrMvNvInmxeITTKKi86jcRsW82rcRV9GmiaP39Zc8amwbvYI_bRXxWMk0Oo9WVR0VTuxRtYpEdBITSppyQ_K_yLIlOYsZ_BOUNDtrl-6HhJKbt8X2ypJcU9K0Rd2SnNS2ad3g_bpoLVDY2Pa6WpKcXNkC9LQvFyRv672FUdUOqSlKNsXnd63dDbN9_UrJrqjbhuS__0VKoHC-qy2hpP2ygw10s1wQSnblFnr8njDKzQUFKMTFBSU7mPyG5CrWX79ST-EDTwYCzX6--NQGNCSjXF5QhBpgQnkGUPvfNfze0d6V22oPi351lq-j5_Dn5dmzfB69-fA-r6OTZ__IYb1t2a5httM370SWKkEosX_syxsg4RnZ7NdtSSjZVkvbkFxSst-WfuG-S20b4uetSc5Z9-9rzz2n4gLW6Qcsil03YEFyYWdcDH3luO-8qRddZ7ck4MZ-3tUkJ6iPLBPacKX4o6ObI0H58YzHQh4Dzw3JAy4UFVSGtMeMJ0wIzuNU8NGQacaTOLMzPt37W6zzR_u62OyObo4Ycn08C36EbzVzTQ-v5fBUN8NUTipPjvhj-3l3tCm3R5LRTfH5aCYZnR3dHCVOaPr4CYuZOT5-aEJNBVWUT4uPjzSuaRp2XZbV0nady4bk3M64pGTrjtgwLqXm8BTBHIbqaeWYsWrMD6lGPTrKYvUIBJccPwZRdUpiMUcpJZKy48fAuzGP1lsv21kxb-51ZeL4-HjW_FG3RwHV2STV2fdTPf63eAySZMfHj5Wd6ftqYzShP7J2bmcalsU4P7BhxHdsGEYFbJcLSordrq4-k3xVrBtLyXV1S3Lyz7psW7uNVuBqwVssi7Zorq1t8wjOL4vOo9qubG23C0sjFifgOJZ1tQO_UbRREp1Ei3XRNNEO_iztTQkd7baYry36pViDPztDn1hvirXzIzH5GtpcOdhcv4G8wVWG8vSCAhS8N6yLzgnIlBLb1P3-vSnqstiiNJe2WJN-ilebcjvMUY4cg9ZAmwLkaT9HiUS5GNh8yxkfaPhD4WkY6RyAMQAvhtPCYibClZqplWZ-pdm3VyrMoaW-VWaKSy5oKi7o71wDDLjMWMaChapsioLwFMRdCtykIQUtJikwapACo0aHFFKTBgR-mxR1SrWCNXCAwXjBAgZOw_FjQXPpCZiQwILkMk7tLD0k2mdcnAxke3PaBRiapgwCDAHwIrCzIhYsycBGcG9tVaoyJSmp4bjGmTKp1JTMIRrRlCw-MpLzGI0KJZtqadcQsZ68V_IUYtyPFTR3BBcfd86UM0rsFdDTzEimKVnh9lGUlEDZbSTAPq0cJnSieUZJCRtLxZpLJe3MUPKxuXUkDSUb6CuyJElSSjbYgjS3oPVYiDTVlOyuMTAzlLTbakNykVLSusXh7tWpNAp_Et1vaSaZEZS0La5VGCHtLKXk5iNOmDCZSko-tyX6eMVFRsm6nENYtlnMUPjNEyeTuP0MUdq6nL-r9vUC90xxS7zoXoHqlnxpVkkmhVRpahZJ1_i63FqS85HWm8V11bafvowU__Sw4qVXvPxb8f-fFP-Bq-DEV7tiE5oSmVEFtgygdOmASlwaoJSHgy2_KsotyXmWJplmlFzNb0meacZEEuj6_evzjKH1LP_wAlOJoaQuyjXJGSU1Rgucp7FgnJKbqpN1wtNUQgq2trcklyoxXDJKVjtBcmGk1hi4UbL6U5B8lgimeQL4rtxuih3GCpxKKmhy0cm7LWe7Zlcu7JN3T9_8cvKSP2nXN8BeDO2H5c6SlWIFN6rgKtGY1QRyT5KR4NWu3AYeTE76H-UlrROAF3cTnsEBnDe2ncoEU-mIADRhJshiw9LUBG4kyabciBRUa6djrUM3wu0sO-yf1dTqZOZoqiSk-cDqTn8Tk3xpqiGaUQzgXffG-UHWfpt025o5slqGZDFhGzOWTDGmjaOQiocYOxzSyEmRZYxKEFnGqGL3RTaKatgBIrghAJoRkYzfWd5kpJoax0hqQkYwQU2-tSOknozYmF8ffIwXKNN7K-RKThPSrvwBH0Lck1QQo0o2bfE44zTJkAynCcariibGxa2JdlCyuzZPaiZZZ_M4UwItUWfz3vx6IrKMhTaPi4SxtDd7MRMJuAFn_EQSpyI0fSIDjwF9L69LZyXhe11hu9TKdGZR8SzTojeLUqYi7W1iJpMs-zGTeJY-qXYFcP89JrHgVmfzZMkWqpBC_4BJ_MDV04N-yHg_ZLwfMt4PGe-HzN9-6If90KmcPO1S0gwlbgAGp13EUEljh7OIZDqWBIJwrGCCdBRLGihISDvjGkNJHjMBoaOPtZQLIjPjg0gRaxckDkHkO8l1EEQyhjW_IEbkoLY-RmSJFjAXxogizkym7IwnPi5MFM8SF8P5eixnInFBHI9FKkSnvE25qKtFsZtx8WR3fYkL_g69GSuZtQu5NCs716kZ600ZMRJxbRdtuSptHWqPTVYVJE3BiAG8nwIettU6OeAi8RRqCXDawL7V6hAJ40mYQwHAW51O5sfMbU2A-jCNSbeTKsdHmt3hw4gRiVcHoixjHA0zOiIuyuLZQONZmKrfS60kTVNXtE_T_1Zq9XdmdS-z-o7EStilYnOll0uVCGnljyVWb3-bPEcidToXSahzt4GDMEWEpbSmCHeeoAIIAMxcnC98aCaEg4mP_4VxMLkbskCMAI5RMo3eavBvTt_zDjM6iFLQEy42l5viM8lNsM9enZ0IyU74SIJyvizEUhs1X_F5lmoy4e9O0yfd-Pj1q6cP6qX3npwKyqiimiZ4zxJo4boZ5H9e29VkfsRpgnLiENKNTi5TgwZeV8UyINHclu3iOowVuXa3ZPAhGH74Iid-ZANpuJHFIGK18sHFtvNqNf7GwyD8Gm8Vh5l3t-tRkVO6Szn4EMlwG1eVW7wy-51RYAaCyv4j-OKUxYlW6IXhB30X55S7z6T_YLwbLw3FrXSv9Pvy7Flg5662y_HV5BCSj4aIqSHu5vGhIcnUEGWmZpFTQ7SeGqKmhmSTs-ipIYIFXmY0JJ0aMkrdR0PMgSFD3jkakk2uhVHNHhzC2YH1y4kxk_oHV_3wavjkBhi51fGYyR0wOtDjMZNbwBnLB8dM7gF_4B8cNLkLuGDBzcd4UDo9KDzjX-Gi67YEd-L3O6fKG33cyrS768FbFpr5NsFoKmh_twE3E1QMoZjmdFS8oG4r-aIDhb_CY4KOagnU7SBfFaDwV_hkXkp6J7lHHNsxLqXwV3aBHHV7hLpnDDTxDxEQ0u5ZAt5CUSM8BhBWjBhCqn0bQmAQMYS0e8SAd259G96K9VTwfgtWxf0aAVMeU4j5cQgplh2kLzsAzjucD7gvG_C0H4zvK2ji2_BVBVWJwxAChmUHhKAsxBAChmJFCBje9yCkqGqvZIFY6jdA2rfh9diAwbag2iHafSNBADS8jaKjq6V-4sQ4bqlKPZYC5u6KANLRzRHotsckYl7THgM-8MoBqUhPxWFpV4XG-aAGgBVTqpTblQipDKuotCuH4p3eMAPrMOYx5AzrkwjpqAJKR7VLmM9hqsPgvOAIHNdhnI7qlX1PPcIc1z0VqLrDTsazgrA_WQjvnMj-WLka2HhPCoG4r2nBB71T43J40uEJUEcUIWKmq4MNGG49-Ov5kMiVZB5jo57Iv_T8S91jWMcBsljNQYiY8ZjBKYUvF4geQ4hYX0oYMKgRUaVdpQghYsZJ3Zgew9oGYEgT4agtxbbUt6V9T8yDQWHG2zIjaFehwsy7b8M0FzaWSzYhcR0wNWqDRJR2KSVmhf1-RzhIyR3lMIfoj7mziF164K0Xc0kCQhqmDIam3CcI3GMJ69KFAeMdJrpUA7jGhAMrAbgG0Ue_FOPT1MenHZ71QTEFP-jjV9bhzi-ui7ldu0df_onkmw_vHxNKipbkzvziExPfePrm3eXJs3907c4qhu3nl28-vO-anX0Kms_fPT9797xrdsctaIapL59-eNFPj7s76PDq7ORSsF_ehpM4wXy7kxlNdXp6-fb5i7DZ3GkerwOaISKA959OWhbSn_Nf3_bL8f6TNO0XfHs3L1zlyPV8fnZ5-uZd39e5oVFfyEtakkPBCyv8w9jz18_eBEI7MMuoJ7qKiY4vz551_dyN4tDRRUPIixgGPFbn4QD1MPMCmVcBQ6_OLt8-f3k56NTV9O8MvoHCeTCZiNXleaAgF908OCwOZgPVh2p1Z21CBI-TOOnX5PP4-_RHihhLzfyo1Mz3Si2Yx0dsD88DO7Ku5tYd4E_ldukfCOKxhhPlXur6B8GBDsBakEW1ruBt2P-8eKGfMkg_mkUFETEDVjy58j45_1KYuLeywzOmnp548fRFygd6PKAXsnfuHyoXm93alVo7Yblb74Fi8uxEvXgxUBQTFF_ji-KH6JkRvedMqvRpSO-Ckqu62F2Xi5E0W4tVK2fuKGwR_OUnn5I35Z8W9W0_79ZYFIJHycFaxtOpYTp8Qk7hxdsWX4v7Tz8Fvu6-97jc9-Hd4-o_76ginCxJ3AHw00HFraij2l7Bm-qqHsbHyf2Nc4CmHGj-UtX4fs87Efqv7do2-NJ8eFTez8PibIJqaqgZiL673m9blPYdAj_CKGcGfW1H1O_z-X61sj-3dEFVNtA7WX7cN220tS38p4CfImgY1YEsHzo5P0dUD0RPq82uqG0TOT8d3cJ_TcCn_7aNbor13n6HegzkpOFGunsgf4pNwx5gM_xfC8hr79W_xaS7ausIwtm5Lq-ubQ3_FwGotrfVv7Y90010W26b-LvocsaDzdkW2-Ws3OZR9xDfPYst22Z4Fhutyqt9be_Qv_j6fw"><img src="docs/readme/circuits/circuit-current-limit.jpg" width="100%" alt="Schematic: Voltage to current limit"></a><br><sub><b>Voltage to current limit.</b> The current loop takes over at the limit, through a short circuit and back. <a href="https://app.bspicesim.com/#c=GWvqze0723LbOLK_wsJ5sROIAUAABPnmOJfKVsaZysU7VbNeFyVBNhNJ1JCUncxUPmh_5nzTqW6AJGibyqVqX05NHtxsAWg0uoG-AfmLzJsFyTkl22JjSU5e1NUmuqnWbXFlo7aKFvu6tts2WpebsqVRsV1GRdRcV3UbLcp6sS9bQsmiaO1VVX8hOfm1urX1ybZYf_nT1oSSpW0Wdblry2pLcvK0aq-jdVXtmqhoo9uq_hRH_yzb64iz6H__E7XXNqr27W7fRtfVetlEKjr3HUTXvq6KZXRb7dfLqC0-2UjEKjqhUVNha89uVe2wvYmqG1vDbDw6QfahW7fAVbFeN7BMARO9v7bbkIeycSu1y3xEvGmLL40nGUcnq9bW2O7EEhBYrMvNvInmxeITTKKi86jcRsW82rcRV9GmiaP39Zc8amwbvYI_bRXxWMk0Oo9WVR0VTuxRtYpEdBITSppyQ_K_yLIlOYsZ_BOUNDtrl-6HhJKbt8X2ypJcU9K0Rd2SnNS2ad3g_bpoLVDY2Pa6WpKcXNkC9LQvFyRv672FUdUOqSlKNsXnd63dDbN9_UrJrqjbhuS__0VKoHC-qy2hpP2ygw10s1wQSnblFnr8njDKzQUFKMTFBSU7mPyG5CrWX79ST-EDTwYCzX6--NQGNCSjXF5QhBpgQnkGUPvfNfze0d6V22oPi351lq-j5_Dn5dmzfB69-fA-r6OTZ__IYb1t2a5httM370SWKkEosX_syxsg4RnZ7NdtSSjZVkvbkFxSst-WfuG-S20b4uetSc5Z9-9rzz2n4gLW6Qcsil03YEFyYWdcDH3luO-8qRddZ7ck4MZ-3tUkJ6iPLBPacKX4o6ObI0H58YzHQh4Dzw3JAy4UFVSGtMeMJ0wIzuNU8NGQacaTOLMzPt37W6zzR_u62OyObo4Ycn08C36EbzVzTQ-v5fBUN8NUTipPjvhj-3l3tCm3R5LRTfH5aCYZnR3dHCVOaPr4CYuZOT5-aEJNBVWUT4uPjzSuaRp2XZbV0nady4bk3M64pGTrjtgwLqXm8BTBHIbqaeWYsWrMD6lGPTrKYvUIBJccPwZRdUpiMUcpJZKy48fAuzGP1lsv21kxb-51ZeL4-HjW_FG3RwHV2STV2fdTPf63eAySZMfHj5Wd6ftqYzShP7J2bmcalsU4P7BhxHdsGEYFbJcLSordrq4-k3xVrBtLyXV1S3Lyz7psW7uNVuBqwVssi7Zorq1t8wjOL4vOo9qubG23C0sjFifgOJZ1tQO_UbRREp1Ei3XRNNEO_iztTQkd7baYry36pViDPztDn1hvirXzIzH5GtpcOdhcv4G8wVWG8vSCAhS8N6yLzgnIlBLb1P3-vSnqstiiNJe2WJN-ilebcjvMUY4cg9ZAmwLkaT9HiUS5GNh8yxkfaPhD4WkY6RyAMQAvhtPCYibClZqplWZ-pdm3VyrMoaW-VWaKSy5oKi7o71wDDLjMWMaChapsioLwFMRdCtykIQUtJikwapACo0aHFFKTBgR-mxR1SrWCNXCAwXjBAgZOw_FjQXPpCZiQwILkMk7tLD0k2mdcnAxke3PaBRiapgwCDAHwIrCzIhYsycBGcG9tVaoyJSmp4bjGmTKp1JTMIRrRlCw-MpLzGI0KJZtqadcQsZ68V_IUYtyPFTR3BBcfd86UM0rsFdDTzEimKVnh9lGUlEDZbSTAPq0cJnSieUZJCRtLxZpLJe3MUPKxuXUkDSUb6CuyJElSSjbYgjS3oPVYiDTVlOyuMTAzlLTbakNykVLSusXh7tWpNAp_Et1vaSaZEZS0La5VGCHtLKXk5iNOmDCZSko-tyX6eMVFRsm6nENYtlnMUPjNEyeTuP0MUdq6nL-r9vUC90xxS7zoXoHqlnxpVkkmhVRpahZJ1_i63FqS85HWm8V11bafvowU__Sw4qVXvPxb8f-fFP-Bq-DEV7tiE5oSmVEFtgygdOmASlwaoJSHgy2_KsotyXmWJplmlFzNb0meacZEEuj6_evzjKH1LP_wAlOJoaQuyjXJGSU1Rgucp7FgnJKbqpN1wtNUQgq2trcklyoxXDJKVjtBcmGk1hi4UbL6U5B8lgimeQL4rtxuih3GCpxKKmhy0cm7LWe7Zlcu7JN3T9_8cvKSP2nXN8BeDO2H5c6SlWIFN6rgKtGY1QRyT5KR4NWu3AYeTE76H-UlrROAF3cTnsEBnDe2ncoEU-mIADRhJshiw9LUBG4kyabciBRUa6djrUM3wu0sO-yf1dTqZOZoqiSk-cDqTn8Tk3xpqiGaUQzgXffG-UHWfpt025o5slqGZDFhGzOWTDGmjaOQiocYOxzSyEmRZYxKEFnGqGL3RTaKatgBIrghAJoRkYzfWd5kpJoax0hqQkYwQU2-tSOknozYmF8ffIwXKNN7K-RKThPSrvwBH0Lck1QQo0o2bfE44zTJkAynCcariibGxa2JdlCyuzZPaiZZZ_M4UwItUWfz3vx6IrKMhTaPi4SxtDd7MRMJuAFn_EQSpyI0fSIDjwF9L69LZyXhe11hu9TKdGZR8SzTojeLUqYi7W1iJpMs-zGTeJY-qXYFcP89JrHgVmfzZMkWqpBC_4BJ_MDV04N-yHg_ZLwfMt4PGe-HzN9-6If90KmcPO1S0gwlbgAGp13EUEljh7OIZDqWBIJwrGCCdBRLGihISDvjGkNJHjMBoaOPtZQLIjPjg0gRaxckDkHkO8l1EEQyhjW_IEbkoLY-RmSJFjAXxogizkym7IwnPi5MFM8SF8P5eixnInFBHI9FKkSnvE25qKtFsZtx8WR3fYkL_g69GSuZtQu5NCs716kZ600ZMRJxbRdtuSptHWqPTVYVJE3BiAG8nwIettU6OeAi8RRqCXDawL7V6hAJ40mYQwHAW51O5sfMbU2A-jCNSbeTKsdHmt3hw4gRiVcHoixjHA0zOiIuyuLZQONZmKrfS60kTVNXtE_T_1Zq9XdmdS-z-o7EStilYnOll0uVCGnljyVWb3-bPEcidToXSahzt4GDMEWEpbSmCHeeoAIIAMxcnC98aCaEg4mP_4VxMLkbskCMAI5RMo3eavBvTt_zDjM6iFLQEy42l5viM8lNsM9enZ0IyU74SIJyvizEUhs1X_F5lmoy4e9O0yfd-Pj1q6cP6qX3npwKyqiimiZ4zxJo4boZ5H9e29VkfsRpgnLiENKNTi5TgwZeV8UyINHclu3iOowVuXa3ZPAhGH74Iid-ZANpuJHFIGK18sHFtvNqNf7GwyD8Gm8Vh5l3t-tRkVO6Szn4EMlwG1eVW7wy-51RYAaCyv4j-OKUxYlW6IXhB30X55S7z6T_YLwbLw3FrXSv9Pvy7Flg5662y_HV5BCSj4aIqSHu5vGhIcnUEGWmZpFTQ7SeGqKmhmSTs-ipIYIFXmY0JJ0aMkrdR0PMgSFD3jkakk2uhVHNHhzC2YH1y4kxk_oHV_3wavjkBhi51fGYyR0wOtDjMZNbwBnLB8dM7gF_4B8cNLkLuGDBzcd4UDo9KDzjX-Gi67YEd-L3O6fKG33cyrS768FbFpr5NsFoKmh_twE3E1QMoZjmdFS8oG4r-aIDhb_CY4KOagnU7SBfFaDwV_hkXkp6J7lHHNsxLqXwV3aBHHV7hLpnDDTxDxEQ0u5ZAt5CUSM8BhBWjBhCqn0bQmAQMYS0e8SAd259G96K9VTwfgtWxf0aAVMeU4j5cQgplh2kLzsAzjucD7gvG_C0H4zvK2ji2_BVBVWJwxAChmUHhKAsxBAChmJFCBje9yCkqGqvZIFY6jdA2rfh9diAwbag2iHafSNBADS8jaKjq6V-4sQ4bqlKPZYC5u6KANLRzRHotsckYl7THgM-8MoBqUhPxWFpV4XG-aAGgBVTqpTblQipDKuotCuH4p3eMAPrMOYx5AzrkwjpqAJKR7VLmM9hqsPgvOAIHNdhnI7qlX1PPcIc1z0VqLrDTsazgrA_WQjvnMj-WLka2HhPCoG4r2nBB71T43J40uEJUEcUIWKmq4MNGG49-Ov5kMiVZB5jo57Iv_T8S91jWMcBsljNQYiY8ZjBKYUvF4geQ4hYX0oYMKgRUaVdpQghYsZJ3Zgew9oGYEgT4agtxbbUt6V9T8yDQWHG2zIjaFehwsy7b8M0FzaWSzYhcR0wNWqDRJR2KSVmhf1-RzhIyR3lMIfoj7mziF164K0Xc0kCQhqmDIam3CcI3GMJ69KFAeMdJrpUA7jGhAMrAbgG0Ue_FOPT1MenHZ71QTEFP-jjV9bhzi-ui7ldu0df_onkmw_vHxNKipbkzvziExPfePrm3eXJs3907c4qhu3nl28-vO-anX0Kms_fPT9797xrdsctaIapL59-eNFPj7s76PDq7ORSsF_ehpM4wXy7kxlNdXp6-fb5i7DZ3GkerwOaISKA959OWhbSn_Nf3_bL8f6TNO0XfHs3L1zlyPV8fnZ5-uZd39e5oVFfyEtakkPBCyv8w9jz18_eBEI7MMuoJ7qKiY4vz551_dyN4tDRRUPIixgGPFbn4QD1MPMCmVcBQ6_OLt8-f3k56NTV9O8MvoHCeTCZiNXleaAgF908OCwOZgPVh2p1Z21CBI-TOOnX5PP4-_RHihhLzfyo1Mz3Si2Yx0dsD88DO7Ku5tYd4E_ldukfCOKxhhPlXur6B8GBDsBakEW1ruBt2P-8eKGfMkg_mkUFETEDVjy58j45_1KYuLeywzOmnp548fRFygd6PKAXsnfuHyoXm93alVo7Yblb74Fi8uxEvXgxUBQTFF_ji-KH6JkRvedMqvRpSO-Ckqu62F2Xi5E0W4tVK2fuKGwR_OUnn5I35Z8W9W0_79ZYFIJHycFaxtOpYTp8Qk7hxdsWX4v7Tz8Fvu6-97jc9-Hd4-o_76ginCxJ3AHw00HFraij2l7Bm-qqHsbHyf2Nc4CmHGj-UtX4fs87Efqv7do2-NJ8eFTez8PibIJqaqgZiL673m9blPYdAj_CKGcGfW1H1O_z-X61sj-3dEFVNtA7WX7cN220tS38p4CfImgY1YEsHzo5P0dUD0RPq82uqG0TOT8d3cJ_TcCn_7aNbor13n6HegzkpOFGunsgf4pNwx5gM_xfC8hr79W_xaS7ausIwtm5Lq-ubQ3_FwGotrfVv7Y90010W26b-LvocsaDzdkW2-Ws3OZR9xDfPYst22Z4Fhutyqt9be_Qv_j6fw">Open and run</a></sub></td>
</tr>
</table>

<details>
<summary><b>4 more circuits</b></summary>
<br>

<table>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=LQ50Y-0ZXW_bOPKvELzHZVSSIqmPt6S9Fgdk2-0mzR1QBAvaom01sqSKtN20yA_qn-lvWgwpWVIa73UPdw8HbF6YETnfM5zh-Ate2CXOGcG13hqc4-tNZwyym13tLCprWxYGuY1B-6Zyem1Q1TQtJnipnVk33T3O8S_NwXTnta7uP5sOE1wYu-zK1pVN_T09ZE1XGou2RttdF0hXjS7Qctd1pnY54hRtv30liKNvX5GuC8QpRd--Ruj60CDX6dqW1jWdRYv7VlsbKOhubTrU1Maiw8bUI9mDvjMW7doIXW8Manau3bmjLqVFTt-ZGumVM11PybogLUG26ek0LarKlQu8OrPeVdo1HVrcI_NJL111jw4b7fxur2jRNa0X3o1crdP3Fq0q7SJ03d3nSNeN25gO2cqYdjAAQRpVTQ3qgOxnu5agpkMVGNlTW2tnUNGVe-MZHLRbbvyG57lstgYt9PIuwgS3unMW5--_4LLAOb4sa6O7K1AdE-zuW_D3frm3cLSs4eR7xgnjt8SvClZKWNyv8vaW4BbnX_BalzXORZQqRvB-CwCFf_QnnDMZSfXwQHqmr16_YCO3dV08YqYGoiPKr4xOUDozlY_38nEF6yBPh3MaUT4jwU-RiFUgIegjEnP8-BS-7EWQj0XglI4U3rJkJFBvmykF4AzGjVPCMljVxA5YgzJCErzY41wogpfrwluWR8ycZQEGkzNzxjiAFudxJGXY_NAApDxw1-I8ppTgLdDkBANWxAjuFt5ilKUEd0X4n0pOcLeGEwnBzuGceyL7AqSHK2L_AU6mBO9d449Jgjs7wa70dlHo8EESXFqcyygxZ4wRvG0KU-EcX1z-Qpl6TcXlc_xA8F53pa4dznELIY6nLkhOujAlnAUDcjlzAZ-44AWXI4GibAoz9YEAVOJXdiQBJpeqtyKLMhZkX35og7kpwWYN-imaCqoIXi0BAl0B1RvCa363ChBXsWJZMAWPOI0HkqXtwDiKCSnMWUrwB3sIPNLBXVkcxwnBW7_jmdR-TWQmBcF1ByJyniSK4HbT9r4JDslkmkDsuLrZ4pyDQ4-eokIlIpX-Ex--JZmgKQ9-ZxHjKRfmLBl8zmMqEkHwJ1dCdGWS8Wzi0vNrKXAP_wNMz00h6UKqopAxFwY2q3KBc2y3yzPvCvvMY0XukwubV82uW3pX68M8MOxy0zh3d48nyZWeTC6pQnJJEZJL8r-S66nkSk_ebyIklxSPkkskdJZd6nR2KRqyC9a_suv_LLteaWd-LotJj9DuKmse3b99AYvp0b17FtoAjvOM4K60ZlCfMoJXuqqmcGu6sgnZwaFprPR92E4JPpSF2wRIPMzkumwOfyAXhGyf-_99udRMrnSU6930NlrqdpoHfa-hZhV-eQyVhGBj--4lnTVN_FTTNCM1olxBE3kqpZO-ZUlmdyFEuFLTnH71-kV8im_ydLN2Dl3qiFOudvVygpX2rU46a7YOeg-H7ced7gC5MntTWZzjVddsKSZ41ZmPOJd07q5H3oI8b31iwr_FznlHxXOnxfNgDxynCotTCgfRv1P4YtdZd1rhrG-cM_6_VFiO-rJ58sh_p688pW92ohsX8mSlUESwUGIFm4WVT6ZJYD3_lziVIlKROAlE4mSaInEUm7NsIoikpwQRIggC66xksYzRRwGuTuk_Q55mtzwfUZpWb6fS8yxw5hmJodvgMRE0vE_iNKyCP3o3sSyJM0UJLj8O5T2G0qLLyl9UXbODMsGSiIPL981QWmKWJIITvF4ccJ4pSnlMCbaVOeBcyDhlghK8ajnOeSqU8l4gePWZ4_ws5lSx0K70deX68iajis8qC41XkmqWSs1krCQ_VhZXnrW2LZfm2dXFm5_PX7FnrtoDegT735cYb6GtbnH-nhJGBOEkvp2FpmzLehaYySnHzGw4DczsD94H3huxgPW7wJzEZZydisuYklj0nhTTuGSPovJkenDRU6BTChMpbqGiAA5c64RJokLw-P_DixsAeC6KsJMSxkganuSwkOP7HK4bwtL-9Q6cj0gB4r0-_isZ4tRjAF7Mj9DwxvZfSdzv8UBFHa3CuGfCh-gnMetzAHKCDDnp7ej3AM-vx5N-JcFL3ls9TTVCfQH1X0msJg9nkIzT_hVIyfRN6LmPL0Qy6Ve4JMPTz3cvR_38SqBzGKAMDOUl86MCIvg4OFAeUgGKk_EkH06qIyRpjye8XdL-rko93gwKd6CHBCPhWiXvPb6nokZoGEJ4WSSfvHlAB28Xv5JpO89IaMj75p5M-iUuydC0--7paAk_5iAyHYceykMqQHFCVC-1LwcABanTAU8dIdVL7dcjXg-p416g6an4r2Tav3CS9vb0KzkW2kovfE19_2WYZb55d_0TJlg7nAcBbiFt-82byxdvhk32ePP5zW9v3l0ft30iQbq2XbMwgYdnB0xmM0VM8F1Zw8WwH7B7pbFdNnBJUIKXTdV0OMd_e_lSXVDqb8GB3IVZNf1cNMwSn6DYp_lTFOMX5_LlyxnFKyAzjBdHamU_IBwHbj05NiHHX168TBj2qvsXpLeuAaTLF29-u_r70UZwM4FI7r4CAy40jILhjR0J4Q3rkX6SNwNCXyG_x5Dj8ZsJA59nT52nUUpZKkHGdafbTbkMDur1dMa_gQINchbfkvDph0fdtvxscM4JNp_ayhdw1-0MCPk0BzZy-CcMZ_Pvh8DaIYlu0GFTVnOWi8feR9tmD0Pt0m2OQ-3oKBQ7KYUYhQhjX-Dsw7PHhD75qTh8ghrnU3Izq_kR96EZZvH2ULrlxhfB_4iNjNTI6NzPxXOkqwo5YBoh_9jIEcSrZw1j3gj5jnz4WjW1GQ1Eo-wEt4ROlbpodFegXV3AkN34_v7PK5DQuQL-SeadTaMYbc9J_2uEdohRgH9MTBWl2exPjiysqYsQThQo_gBBpUg8idCbp2L9zygN9PhU62uv4yTkxx9XjhfajwgZR9lIFJwdMsEnwVMRfZqaICKdeMXpujgr63xGBmmLNFo2teuaqjIFsr6bJZOfWyyc8RMHS9BblvgIfMvSMTlX5XrXGYualQcnwzhUaKftxhg3kxeus3ILXWHhcC79SMi2xvRDQy4J3v-q6zX4REKzWBeNn1ZR4THhhygD6NY17fB9qz9dOdNOZxpb4zYw08Brozv88PDwOw"><img src="docs/readme/circuits/circuit-three-shunts.jpg" width="100%" alt="Schematic: Shunts in the voltage loop"></a><br><sub><b>Shunts in the voltage loop.</b> The output is taken after the shunts, so the loop makes up what they drop. <a href="https://app.bspicesim.com/#c=LQ50Y-0ZXW_bOPKvELzHZVSSIqmPt6S9Fgdk2-0mzR1QBAvaom01sqSKtN20yA_qn-lvWgwpWVIa73UPdw8HbF6YETnfM5zh-Ate2CXOGcG13hqc4-tNZwyym13tLCprWxYGuY1B-6Zyem1Q1TQtJnipnVk33T3O8S_NwXTnta7uP5sOE1wYu-zK1pVN_T09ZE1XGou2RttdF0hXjS7Qctd1pnY54hRtv30liKNvX5GuC8QpRd--Ruj60CDX6dqW1jWdRYv7VlsbKOhubTrU1Maiw8bUI9mDvjMW7doIXW8Manau3bmjLqVFTt-ZGumVM11PybogLUG26ek0LarKlQu8OrPeVdo1HVrcI_NJL111jw4b7fxur2jRNa0X3o1crdP3Fq0q7SJ03d3nSNeN25gO2cqYdjAAQRpVTQ3qgOxnu5agpkMVGNlTW2tnUNGVe-MZHLRbbvyG57lstgYt9PIuwgS3unMW5--_4LLAOb4sa6O7K1AdE-zuW_D3frm3cLSs4eR7xgnjt8SvClZKWNyv8vaW4BbnX_BalzXORZQqRvB-CwCFf_QnnDMZSfXwQHqmr16_YCO3dV08YqYGoiPKr4xOUDozlY_38nEF6yBPh3MaUT4jwU-RiFUgIegjEnP8-BS-7EWQj0XglI4U3rJkJFBvmykF4AzGjVPCMljVxA5YgzJCErzY41wogpfrwluWR8ycZQEGkzNzxjiAFudxJGXY_NAApDxw1-I8ppTgLdDkBANWxAjuFt5ilKUEd0X4n0pOcLeGEwnBzuGceyL7AqSHK2L_AU6mBO9d449Jgjs7wa70dlHo8EESXFqcyygxZ4wRvG0KU-EcX1z-Qpl6TcXlc_xA8F53pa4dznELIY6nLkhOujAlnAUDcjlzAZ-44AWXI4GibAoz9YEAVOJXdiQBJpeqtyKLMhZkX35og7kpwWYN-imaCqoIXi0BAl0B1RvCa363ChBXsWJZMAWPOI0HkqXtwDiKCSnMWUrwB3sIPNLBXVkcxwnBW7_jmdR-TWQmBcF1ByJyniSK4HbT9r4JDslkmkDsuLrZ4pyDQ4-eokIlIpX-Ex--JZmgKQ9-ZxHjKRfmLBl8zmMqEkHwJ1dCdGWS8Wzi0vNrKXAP_wNMz00h6UKqopAxFwY2q3KBc2y3yzPvCvvMY0XukwubV82uW3pX68M8MOxy0zh3d48nyZWeTC6pQnJJEZJL8r-S66nkSk_ebyIklxSPkkskdJZd6nR2KRqyC9a_suv_LLteaWd-LotJj9DuKmse3b99AYvp0b17FtoAjvOM4K60ZlCfMoJXuqqmcGu6sgnZwaFprPR92E4JPpSF2wRIPMzkumwOfyAXhGyf-_99udRMrnSU6930NlrqdpoHfa-hZhV-eQyVhGBj--4lnTVN_FTTNCM1olxBE3kqpZO-ZUlmdyFEuFLTnH71-kV8im_ydLN2Dl3qiFOudvVygpX2rU46a7YOeg-H7ced7gC5MntTWZzjVddsKSZ41ZmPOJd07q5H3oI8b31iwr_FznlHxXOnxfNgDxynCotTCgfRv1P4YtdZd1rhrG-cM_6_VFiO-rJ58sh_p688pW92ohsX8mSlUESwUGIFm4WVT6ZJYD3_lziVIlKROAlE4mSaInEUm7NsIoikpwQRIggC66xksYzRRwGuTuk_Q55mtzwfUZpWb6fS8yxw5hmJodvgMRE0vE_iNKyCP3o3sSyJM0UJLj8O5T2G0qLLyl9UXbODMsGSiIPL981QWmKWJIITvF4ccJ4pSnlMCbaVOeBcyDhlghK8ajnOeSqU8l4gePWZ4_ws5lSx0K70deX68iajis8qC41XkmqWSs1krCQ_VhZXnrW2LZfm2dXFm5_PX7FnrtoDegT735cYb6GtbnH-nhJGBOEkvp2FpmzLehaYySnHzGw4DczsD94H3huxgPW7wJzEZZydisuYklj0nhTTuGSPovJkenDRU6BTChMpbqGiAA5c64RJokLw-P_DixsAeC6KsJMSxkganuSwkOP7HK4bwtL-9Q6cj0gB4r0-_isZ4tRjAF7Mj9DwxvZfSdzv8UBFHa3CuGfCh-gnMetzAHKCDDnp7ej3AM-vx5N-JcFL3ls9TTVCfQH1X0msJg9nkIzT_hVIyfRN6LmPL0Qy6Ve4JMPTz3cvR_38SqBzGKAMDOUl86MCIvg4OFAeUgGKk_EkH06qIyRpjye8XdL-rko93gwKd6CHBCPhWiXvPb6nokZoGEJ4WSSfvHlAB28Xv5JpO89IaMj75p5M-iUuydC0--7paAk_5iAyHYceykMqQHFCVC-1LwcABanTAU8dIdVL7dcjXg-p416g6an4r2Tav3CS9vb0KzkW2kovfE19_2WYZb55d_0TJlg7nAcBbiFt-82byxdvhk32ePP5zW9v3l0ft30iQbq2XbMwgYdnB0xmM0VM8F1Zw8WwH7B7pbFdNnBJUIKXTdV0OMd_e_lSXVDqb8GB3IVZNf1cNMwSn6DYp_lTFOMX5_LlyxnFKyAzjBdHamU_IBwHbj05NiHHX168TBj2qvsXpLeuAaTLF29-u_r70UZwM4FI7r4CAy40jILhjR0J4Q3rkX6SNwNCXyG_x5Dj8ZsJA59nT52nUUpZKkHGdafbTbkMDur1dMa_gQINchbfkvDph0fdtvxscM4JNp_ayhdw1-0MCPk0BzZy-CcMZ_Pvh8DaIYlu0GFTVnOWi8feR9tmD0Pt0m2OQ-3oKBQ7KYUYhQhjX-Dsw7PHhD75qTh8ghrnU3Izq_kR96EZZvH2ULrlxhfB_4iNjNTI6NzPxXOkqwo5YBoh_9jIEcSrZw1j3gj5jnz4WjW1GQ1Eo-wEt4ROlbpodFegXV3AkN34_v7PK5DQuQL-SeadTaMYbc9J_2uEdohRgH9MTBWl2exPjiysqYsQThQo_gBBpUg8idCbp2L9zygN9PhU62uv4yTkxx9XjhfajwgZR9lIFJwdMsEnwVMRfZqaICKdeMXpujgr63xGBmmLNFo2teuaqjIFsr6bJZOfWyyc8RMHS9BblvgIfMvSMTlX5XrXGYualQcnwzhUaKftxhg3kxeus3ILXWHhcC79SMi2xvRDQy4J3v-q6zX4REKzWBeNn1ZR4THhhygD6NY17fB9qz9dOdNOZxpb4zYw08Brozv88PDwOw">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=_x5O0Z1W727bNhB_FeL2cReXomRZ1jcnXYoAbTYkaQcsCAJaom2isqSStJ00yAPtZfZMw5GyJbcxMMxfzife_e4vj_cCc1tAHiHUcq0gh4uNMap2Z1bVVjG5biu90Moga2rFjKyXChAK6dSyMc-Qwx_NTplZLavn78oAQqlsYXTrdFNDDncrxda6LKtON2eSCfbP38yuNrVjsi6ZrHsrbKfdikm2lLpmzYIJPmIE8V2ZhlntLJOOjTlbf0FmG-ZWihVNvVXGKcMKWTOjZMnsWlYVK0IglnDmjVsxq5e1DXhVQ2JOtZbNldspVTPunRGcrWcjdmeecybrxq2UCcIdGjLJ5nq5VIYtdBWstrLQrjHIIsG-kIPklq7bjRsBQiuNs5Dfv4AuIYfPYgoI7rmlXBdWkoSuSeBeTFGkD3gfR4GKDKOMaIJC0Pe0ozx8jwXRB4QW8heglEEuOMJ8B3nCU845wraxkPMRp98YQc_3XJYiGKmrwEcI22L9uJZPkGccYd2UqoIcrq5nIuGzCLpPVxRCMi-lKNNsPF9E8-kkBYSKgMHps9a2ulDvbs9__zS7mLzb648-Xp0HsdtmYwqK3chdiH0tW8jvIxTIcYwpxpg8vCJspdGydpDDysIrdum7ibjo82eUHeYvw7jLS9znxUAuXg_6H67fR73-si4H-glHkez1epWL6UCjkO1AI0pRxA_o6eRgka6TOpscGRWnjJJq9pZRfspoFmxmP5jsiiyOg41P2c3eNPuxkWWvoRebuhgmKMMkeUBP-cH2Tm5J2H7bSEOzQbet90YgVGqrKgs5LEyzpoAWRn2DfOxbs9y4ZxIcIxht1SGCCGEhq6rnj5qhMzOMMTlZUO_vT0HeROP0VA-lKUZ09yac6LCHBnm9iER2qjqTDKMpAfgyHbfE9Kg041Nuk-rA7QeEnSYvQ9UizMIYIIJ9MwiM0sPBBH196X-cYncviKDggfHCOGxggftB49sZQ2fifZRhlCANI6o96fMDSsdNMeYdl6FIu7PUc51xcUDxHI26gx4NtBQPYy1wIhTCD0OMo06SKCa848ReMuu5rNOjIYBx0o0Eol4v2w9S4sI4zTAaH_T8VwyjwHOdvazjqKU6LmB28XmK4WbgfepjSJOA6SketRZOuvg8xUln3VPPZQcuS_qzDI_6Cw-tUsm5v2n3L_t3_Op69ihuHn__fAcI0tGI9SWkFuxEjo9DXIPjnxF8WD-KXF0_frp6vxcJ3lLTtqaZq-CS964bL_uXFBC-6prugu5eyX6826Khe8ERiqZqDOTwi7g8v5xE_t7v0e5-WAB6xO3emy6ve8BoAHh5mZ5zfgT4F20Zfma9ARWfhspms-Q8Ax80bUOhDMp1Cbr57XIIMiYQ91xR_uaSvN76WTfmPPOp9Yq_xqP4yyGpKKK3tOJR3GsIvj4qFl39t5TG5OfSyHali1CeLlSnntxeWaB4wPDlP66EVn9XkAsE9dRWfhdxZqPIvTfhkx7-T-mKVR5WL6ZrX9SwHq7lV2VZQvsefTXK72iVXjjrpZqNazeO0etCW6FrWOaXw9HBn-ikA1nvwOywfjZbZRitmd5-jzKK3-6cN5Gno_F0-BuE-oH2WsGROR_ZpvU-87A2-iXV7432YJmPpifsjLNhCJdhGe2Wz34n9nD_M45k2uPfOlmXZ7rOw_YdFnIqht20bfXMpGUL_aRKtm0qJ5fKYlibpWWStZvKqpLZsPoNQ6P-1Gt6IUsXtiYE2ypV7l__McL2xndYPqZ3sC6bXXeWet1NJZ0iAOuatj9Zy6dbp9o95lq5VUMRLpU08Pr6-i8"><img src="docs/readme/circuits/circuit-current-amplifier.jpg" width="100%" alt="Schematic: Current-sense amplifier"></a><br><sub><b>Current-sense amplifier.</b> One range: a 2 Ω shunt, a gain of 20 and a zero at 50 mV. <a href="https://app.bspicesim.com/#c=_x5O0Z1W727bNhB_FeL2cReXomRZ1jcnXYoAbTYkaQcsCAJaom2isqSStJ00yAPtZfZMw5GyJbcxMMxfzife_e4vj_cCc1tAHiHUcq0gh4uNMap2Z1bVVjG5biu90Moga2rFjKyXChAK6dSyMc-Qwx_NTplZLavn78oAQqlsYXTrdFNDDncrxda6LKtON2eSCfbP38yuNrVjsi6ZrHsrbKfdikm2lLpmzYIJPmIE8V2ZhlntLJOOjTlbf0FmG-ZWihVNvVXGKcMKWTOjZMnsWlYVK0IglnDmjVsxq5e1DXhVQ2JOtZbNldspVTPunRGcrWcjdmeecybrxq2UCcIdGjLJ5nq5VIYtdBWstrLQrjHIIsG-kIPklq7bjRsBQiuNs5Dfv4AuIYfPYgoI7rmlXBdWkoSuSeBeTFGkD3gfR4GKDKOMaIJC0Pe0ozx8jwXRB4QW8heglEEuOMJ8B3nCU845wraxkPMRp98YQc_3XJYiGKmrwEcI22L9uJZPkGccYd2UqoIcrq5nIuGzCLpPVxRCMi-lKNNsPF9E8-kkBYSKgMHps9a2ulDvbs9__zS7mLzb648-Xp0HsdtmYwqK3chdiH0tW8jvIxTIcYwpxpg8vCJspdGydpDDysIrdum7ibjo82eUHeYvw7jLS9znxUAuXg_6H67fR73-si4H-glHkez1epWL6UCjkO1AI0pRxA_o6eRgka6TOpscGRWnjJJq9pZRfspoFmxmP5jsiiyOg41P2c3eNPuxkWWvoRebuhgmKMMkeUBP-cH2Tm5J2H7bSEOzQbet90YgVGqrKgs5LEyzpoAWRn2DfOxbs9y4ZxIcIxht1SGCCGEhq6rnj5qhMzOMMTlZUO_vT0HeROP0VA-lKUZ09yac6LCHBnm9iER2qjqTDKMpAfgyHbfE9Kg041Nuk-rA7QeEnSYvQ9UizMIYIIJ9MwiM0sPBBH196X-cYncviKDggfHCOGxggftB49sZQ2fifZRhlCANI6o96fMDSsdNMeYdl6FIu7PUc51xcUDxHI26gx4NtBQPYy1wIhTCD0OMo06SKCa848ReMuu5rNOjIYBx0o0Eol4v2w9S4sI4zTAaH_T8VwyjwHOdvazjqKU6LmB28XmK4WbgfepjSJOA6SketRZOuvg8xUln3VPPZQcuS_qzDI_6Cw-tUsm5v2n3L_t3_Op69ihuHn__fAcI0tGI9SWkFuxEjo9DXIPjnxF8WD-KXF0_frp6vxcJ3lLTtqaZq-CS964bL_uXFBC-6prugu5eyX6826Khe8ERiqZqDOTwi7g8v5xE_t7v0e5-WAB6xO3emy6ve8BoAHh5mZ5zfgT4F20Zfma9ARWfhspms-Q8Ax80bUOhDMp1Cbr57XIIMiYQ91xR_uaSvN76WTfmPPOp9Yq_xqP4yyGpKKK3tOJR3GsIvj4qFl39t5TG5OfSyHali1CeLlSnntxeWaB4wPDlP66EVn9XkAsE9dRWfhdxZqPIvTfhkx7-T-mKVR5WL6ZrX9SwHq7lV2VZQvsefTXK72iVXjjrpZqNazeO0etCW6FrWOaXw9HBn-ikA1nvwOywfjZbZRitmd5-jzKK3-6cN5Gno_F0-BuE-oH2WsGROR_ZpvU-87A2-iXV7432YJmPpifsjLNhCJdhGe2Wz34n9nD_M45k2uPfOlmXZ7rOw_YdFnIqht20bfXMpGUL_aRKtm0qJ5fKYlibpWWStZvKqpLZsPoNQ6P-1Gt6IUsXtiYE2ypV7l__McL2xndYPqZ3sC6bXXeWet1NJZ0iAOuatj9Zy6dbp9o95lq5VUMRLpU08Pr6-i8">Open and run</a></sub></td>
</tr>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=UQ6JR-1a227cOBL9FYH7uGyFpEjq8ubYyMwsHMdJPBlgDcNQS-xuOd2SIMltOwN_0P7MftOiitSlHcuZGSx2MIv0C_uIZFWRp0RWkfqVLNuMJJySMt0ZkpAf0s54eVPsTetVK6_bGK-7q7zlQ522rdfeFV22MS2hJEs7s66aB5KQ8-rONEdlun34YhpCSW7arCnqrqhKkpAjL_AD75PXFusy3Xqrptqh2LqpMtO2VeNt0tbrKifcS7012NBt0s5ri671Yu-Tly6rvcFu1W1X33a-d-S1u3S79bomLdui7arGazfFqmux1dbszZai6atquwUDWzssrEYNd0W38bLbpjElysuLKjfDELGdG3ZVequ07aiXeo3plZmu9TbVnbc2Zbd98IrOW1c4aavEE4J5__6Xt6oaFCMAtJvbsqOe9EPv87SOsaHW9y6ah8TLNmm5Nv1EDBrTMvfuUpiiZdVtPJOvTesTSuq06VqSXP5Kipwk5ANnnFDSPdTAZ4Nk1UUJLS65pjy6opeCQXlFSU2SX0lDEuYz8fhIRxFiToR0ItRTEZP-73k4di931bS_YlToK3opIypiKDXgXk4KpkhFyXJPEqkpydb5Lr0nifC5WcQWFyVJuFlwAbAlSeArZStvKkAaweeaJAFjlOxApqAEevmckmaJ42U8oqTJ7X-mBCXNGlqElHQdSQQK2edgPbwf-xtoGVGy7ypspihp2knvbbpb5ql9oCgpWpIoPzQLzinZVbnZkoS8Pj1nXJ8xeXpMHinZp02Rlh1JSA0eSqYEhLMERDRQdgKD-IAAwUYKToQaBaBnTznQ0JViqQYRMOVKu1nkfsyt7dlNbaebUWLWMD7NIsk0JasMEIwVuuJE4Mg_rywSOtA8tlMhfMGCXmTRNjA5mkslzSKi5Ka9szqinq44CIKQkh3WoJISy1DFSlJSNmCiEGGoKak3tePGEhKrKATf6cpqRxIBhA5MMalDGSl8JPpnYSxZJCzv3OciEtIswp5zETAZSkruuwK8K1ZcxBNKjy6UJA7_BFMvTK7YUuk8V4GQBiq3xZIkpN1lC6SifYW9_O6-s5Ufq9smQ6rTu0PHaLNN1XWfH0bf-DkQR_PUammphfKQWi58pcMpW7ynJtRcBUgEviNuIgPmB0E4GerRP0VwzIODwZosMDrITW5Cs4pMMAx2V2RNlaX1gotXJzjon8rMh7qvR4zm79KaJJeM8quDCfhiyumb8V6wyejLupyMPZBUwtIUcKoYlJIqMc7BiiQSnHjZkESCX2ck0X6k3UpyY0gS-zq00KytKwzuHDAJ_3GtDIf3OwKn1YAM-nhke-9u8NUI4J_p_RdaUFKu7HbbYAFrkfCjgJIGewj8i11CBo4LRvvKvn1dQ5LQZwKZ2qcgiEucK5II-DNo3YNWXOzuuyX8UyOLb9-eXASx1Ndn52cHVIZSBSvFQ5OHQvNQvkzl9et_XMzQ-Thl6_XIVl3Wh2xp5tiKHFv6ZbZCX4UTtrjPYrugfMUWk5Ee6MLnLXQXU7q4z_gfoEtO6JI9XdwX3LKlfBWNdEW-5M_SxX43Xedn5wd0sTSL8yyP0zQzYazi_wJdHzif3fcFo1Lb0EGx6bYTBIyxAxlqVoakSoKMCMqJDM4OZLwX0yXuSQAhmPUbHlItrEF6FLas8gccNPL1GTcGFgWhCvnBFs3dRi78IGSwSaVIooIoYpkjGyxwG-AQgshIjI8wCvFDNo1EuO92uN2Nc6Mag40wloGNL7Ty5SQgEGchY-Lkl-tTdkButsy5TEO2ilkQi9VyILcoV0VpqvJV_2dR1V2xq9oFhhC7ql2ZblG3dZGZhWb7RbmAcLI020Vb7G63KUTlqKddmPIV49fv6q54--7jK1deX2v26fo4zU2ZmevzjyDoNy3bVFy9FNL8cHYyCUvXZf6E0oHCqSuJ-UhWUh2AF0iqwxdc6YezEzGnFvpGz6nls8GX8znOoTzQOvY_rsquqbYT0_f17bad7tISxksvp_rJnpMEVgUBQQZ4i12kcPVYpdtt_z832_RhEm7dFXm3cZhTUpumqPqoNjiYiGBuIubmgQVz8xBLmwXE0dMs4OA95tHsaxxHNg-Itc0DYvk9D3guD4hmKdA2D4j1kzxAhuwgEdDz0SJnLlzEP99Tgb9eKvD6BXK5cOTCn__PZIDPJgORsMlAGNtkIBLfk4E_Oxngs8lAJGxQB2xFjq3vycCfnQzMbv86ssmAjr6ZDOjZUErYZCDU30wGXs9GETqyfqOVDcwAf08G_grJgJwLRg8oPEgGZnNTLWwyAOU3kgE1q1bMJQOzEZhyTqfib2cD4oVsQAmbDijxv80H9NxcqOfn4rRK89l8jEdUcAw2IirUwWxo_YSEcDYj49EkC3h8vILhgCKbpAg6Jk6CavfKw3-Xl0WUaxrZ1AQKyl2eggkb5cKlbwKRdEhiS3evgU_pNL0UtD9qwGST2rTRXaJQIYYrFSno5JRECgoHkqI_M4E61SNsac9CoKT9oYZDbmlE2VQyp0Fg3fQMhQZOCpYUjtJkfwB6gGydO2aTbLAMSzocnMKBKSDbT2I_PJbrkYyGOo1StOunI0R4o8Oc1faexyLHAz6l9s6HXuJT2t8o4Y0QaAiEu94QiOSA4L6ir0NbxosQQJJZJBki11KKwWqLlLZ1eIMFA-7vs4SGOrQMnwKydegv09cUqbAvP3rIsBRo189KQRQ5h0TrcQxyQHBM7_rhRNsR4f0M2skskmy0OkbfZ875GSLn1_3fcTUUdNgZYW2kdpWz1wNWu3RIUntlYFEMCLVjiYjb_VWCiGH7l4JCpC36YADqVI-wJc48lnTYrRGFznexpAfhAA1dv9C2jB2CWP4A2ToXMUo22IIl7XMAjP0BYT8sqY0wexTroU6jFO366QgR-DXyCGwitxbFznvwKbVnGPQSn9LhjAROOEADMo0lIjkgzL77SjRmzOwBIRFYInItpRjMtgjE2Eq79jE2HNIIjbVonX2O2K54TPbY1TscjfW9kXKCIasUPZbUHSE4HFtrmMOwCvTWWcGUc9avzdYe3utDwVa-7LGkLot1OEZs5eMfi_sdyMkTrN-RGH2yQ9Fxr9mmS7O1N-juKwgIfY4vPsARXtqRBPebK9jBDutFX49LwrTBu58v_t5XuoHCZlY31dJYTagURBU53vMTSj4XJWyQ-0GrXQpJm1WwVzJKsmpbNSQhf3vzRr9mDAOqXtApfIvwvCDne88JCk6O1Js3B4J-Kuvb7hkpbr98TspxfCRESHCIGOnhXBqI_D6dnrzrJcAuCwK6hy1M0jKFr0XgqAln7qvmbtF50r6pOkzGDvsd__jh-vzt-fWn4-O-e2D972t1XPozGt0W9ps0Tvv1vvdHTY3E7zbVrUovabyiZN2k9abIrMs5QjuDZ00oRdDgitonv-Pbn7b4YhNic19vU8h9uubWgJ3PqlCjil_g-5XES71Nsd54BXja81_crFYUcIkP8eMYL0ubpnDNtlWaD9_uDBbxWRPi0YSLTWOcyJb2-tKsqdoWh2tHvhuFQvD93Iv3rCIRjZpO4SOkBX6VZOxLbmf3j4qOfRVPf3JU9eMwnYlTVN2VvgdrwvTpbT1OFvPjWVXhhLKPXVrmi6J0Itrbut4-4MdIjVlDDgmfJrXeqrg3ubevtl26Ni313vMQG73nkf3SCmhbFevbZvSuyTG4l6dd2m6M6Q4MBAcvdpBI5B1JFCY8bW1MPkl49h_gcymScEx-yry6c5UaO4OJBiS0XVWPNbv0_mNn6l7oznQbSJPI2qQNeXx8_A8"><img src="docs/readme/circuits/circuit-gate-drives.jpg" width="100%" alt="Schematic: Gate drives"></a><br><sub><b>Gate drives.</b> A 3.3 V signal switches a bypass gate that sits above the output. <a href="https://app.bspicesim.com/#c=UQ6JR-1a227cOBL9FYH7uGyFpEjq8ubYyMwsHMdJPBlgDcNQS-xuOd2SIMltOwN_0P7MftOiitSlHcuZGSx2MIv0C_uIZFWRp0RWkfqVLNuMJJySMt0ZkpAf0s54eVPsTetVK6_bGK-7q7zlQ522rdfeFV22MS2hJEs7s66aB5KQ8-rONEdlun34YhpCSW7arCnqrqhKkpAjL_AD75PXFusy3Xqrptqh2LqpMtO2VeNt0tbrKifcS7012NBt0s5ri671Yu-Tly6rvcFu1W1X33a-d-S1u3S79bomLdui7arGazfFqmux1dbszZai6atquwUDWzssrEYNd0W38bLbpjElysuLKjfDELGdG3ZVequ07aiXeo3plZmu9TbVnbc2Zbd98IrOW1c4aavEE4J5__6Xt6oaFCMAtJvbsqOe9EPv87SOsaHW9y6ah8TLNmm5Nv1EDBrTMvfuUpiiZdVtPJOvTesTSuq06VqSXP5Kipwk5ANnnFDSPdTAZ4Nk1UUJLS65pjy6opeCQXlFSU2SX0lDEuYz8fhIRxFiToR0ItRTEZP-73k4di931bS_YlToK3opIypiKDXgXk4KpkhFyXJPEqkpydb5Lr0nifC5WcQWFyVJuFlwAbAlSeArZStvKkAaweeaJAFjlOxApqAEevmckmaJ42U8oqTJ7X-mBCXNGlqElHQdSQQK2edgPbwf-xtoGVGy7ypspihp2knvbbpb5ql9oCgpWpIoPzQLzinZVbnZkoS8Pj1nXJ8xeXpMHinZp02Rlh1JSA0eSqYEhLMERDRQdgKD-IAAwUYKToQaBaBnTznQ0JViqQYRMOVKu1nkfsyt7dlNbaebUWLWMD7NIsk0JasMEIwVuuJE4Mg_rywSOtA8tlMhfMGCXmTRNjA5mkslzSKi5Ka9szqinq44CIKQkh3WoJISy1DFSlJSNmCiEGGoKak3tePGEhKrKATf6cpqRxIBhA5MMalDGSl8JPpnYSxZJCzv3OciEtIswp5zETAZSkruuwK8K1ZcxBNKjy6UJA7_BFMvTK7YUuk8V4GQBiq3xZIkpN1lC6SifYW9_O6-s5Ufq9smQ6rTu0PHaLNN1XWfH0bf-DkQR_PUammphfKQWi58pcMpW7ynJtRcBUgEviNuIgPmB0E4GerRP0VwzIODwZosMDrITW5Cs4pMMAx2V2RNlaX1gotXJzjon8rMh7qvR4zm79KaJJeM8quDCfhiyumb8V6wyejLupyMPZBUwtIUcKoYlJIqMc7BiiQSnHjZkESCX2ck0X6k3UpyY0gS-zq00KytKwzuHDAJ_3GtDIf3OwKn1YAM-nhke-9u8NUI4J_p_RdaUFKu7HbbYAFrkfCjgJIGewj8i11CBo4LRvvKvn1dQ5LQZwKZ2qcgiEucK5II-DNo3YNWXOzuuyX8UyOLb9-eXASx1Ndn52cHVIZSBSvFQ5OHQvNQvkzl9et_XMzQ-Thl6_XIVl3Wh2xp5tiKHFv6ZbZCX4UTtrjPYrugfMUWk5Ee6MLnLXQXU7q4z_gfoEtO6JI9XdwX3LKlfBWNdEW-5M_SxX43Xedn5wd0sTSL8yyP0zQzYazi_wJdHzif3fcFo1Lb0EGx6bYTBIyxAxlqVoakSoKMCMqJDM4OZLwX0yXuSQAhmPUbHlItrEF6FLas8gccNPL1GTcGFgWhCvnBFs3dRi78IGSwSaVIooIoYpkjGyxwG-AQgshIjI8wCvFDNo1EuO92uN2Nc6Mag40wloGNL7Ty5SQgEGchY-Lkl-tTdkButsy5TEO2ilkQi9VyILcoV0VpqvJV_2dR1V2xq9oFhhC7ql2ZblG3dZGZhWb7RbmAcLI020Vb7G63KUTlqKddmPIV49fv6q54--7jK1deX2v26fo4zU2ZmevzjyDoNy3bVFy9FNL8cHYyCUvXZf6E0oHCqSuJ-UhWUh2AF0iqwxdc6YezEzGnFvpGz6nls8GX8znOoTzQOvY_rsquqbYT0_f17bad7tISxksvp_rJnpMEVgUBQQZ4i12kcPVYpdtt_z832_RhEm7dFXm3cZhTUpumqPqoNjiYiGBuIubmgQVz8xBLmwXE0dMs4OA95tHsaxxHNg-Itc0DYvk9D3guD4hmKdA2D4j1kzxAhuwgEdDz0SJnLlzEP99Tgb9eKvD6BXK5cOTCn__PZIDPJgORsMlAGNtkIBLfk4E_Oxngs8lAJGxQB2xFjq3vycCfnQzMbv86ssmAjr6ZDOjZUErYZCDU30wGXs9GETqyfqOVDcwAf08G_grJgJwLRg8oPEgGZnNTLWwyAOU3kgE1q1bMJQOzEZhyTqfib2cD4oVsQAmbDijxv80H9NxcqOfn4rRK89l8jEdUcAw2IirUwWxo_YSEcDYj49EkC3h8vILhgCKbpAg6Jk6CavfKw3-Xl0WUaxrZ1AQKyl2eggkb5cKlbwKRdEhiS3evgU_pNL0UtD9qwGST2rTRXaJQIYYrFSno5JRECgoHkqI_M4E61SNsac9CoKT9oYZDbmlE2VQyp0Fg3fQMhQZOCpYUjtJkfwB6gGydO2aTbLAMSzocnMKBKSDbT2I_PJbrkYyGOo1StOunI0R4o8Oc1faexyLHAz6l9s6HXuJT2t8o4Y0QaAiEu94QiOSA4L6ir0NbxosQQJJZJBki11KKwWqLlLZ1eIMFA-7vs4SGOrQMnwKydegv09cUqbAvP3rIsBRo189KQRQ5h0TrcQxyQHBM7_rhRNsR4f0M2skskmy0OkbfZ875GSLn1_3fcTUUdNgZYW2kdpWz1wNWu3RIUntlYFEMCLVjiYjb_VWCiGH7l4JCpC36YADqVI-wJc48lnTYrRGFznexpAfhAA1dv9C2jB2CWP4A2ToXMUo22IIl7XMAjP0BYT8sqY0wexTroU6jFO366QgR-DXyCGwitxbFznvwKbVnGPQSn9LhjAROOEADMo0lIjkgzL77SjRmzOwBIRFYInItpRjMtgjE2Eq79jE2HNIIjbVonX2O2K54TPbY1TscjfW9kXKCIasUPZbUHSE4HFtrmMOwCvTWWcGUc9avzdYe3utDwVa-7LGkLot1OEZs5eMfi_sdyMkTrN-RGH2yQ9Fxr9mmS7O1N-juKwgIfY4vPsARXtqRBPebK9jBDutFX49LwrTBu58v_t5XuoHCZlY31dJYTagURBU53vMTSj4XJWyQ-0GrXQpJm1WwVzJKsmpbNSQhf3vzRr9mDAOqXtApfIvwvCDne88JCk6O1Js3B4J-Kuvb7hkpbr98TspxfCRESHCIGOnhXBqI_D6dnrzrJcAuCwK6hy1M0jKFr0XgqAln7qvmbtF50r6pOkzGDvsd__jh-vzt-fWn4-O-e2D972t1XPozGt0W9ps0Tvv1vvdHTY3E7zbVrUovabyiZN2k9abIrMs5QjuDZ00oRdDgitonv-Pbn7b4YhNic19vU8h9uubWgJ3PqlCjil_g-5XES71Nsd54BXja81_crFYUcIkP8eMYL0ubpnDNtlWaD9_uDBbxWRPi0YSLTWOcyJb2-tKsqdoWh2tHvhuFQvD93Iv3rCIRjZpO4SOkBX6VZOxLbmf3j4qOfRVPf3JU9eMwnYlTVN2VvgdrwvTpbT1OFvPjWVXhhLKPXVrmi6J0Itrbut4-4MdIjVlDDgmfJrXeqrg3ubevtl26Ni313vMQG73nkf3SCmhbFevbZvSuyTG4l6dd2m6M6Q4MBAcvdpBI5B1JFCY8bW1MPkl49h_gcymScEx-yry6c5UaO4OJBiS0XVWPNbv0_mNn6l7oznQbSJPI2qQNeXx8_A8">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=VRz3Vu1Y3Y_bNhL_V4i5x-P6JOpbb84u0jvg0myTYvsQGAEt0TYTSVRFWl432P-9GFLWx9ZO0b7cyy0CMCNyfjOc-ZHD8TfY6gJyn0LDawE53B94txekPdZtTvbcCKKPbVudCd-qXhBzEEQdTXs0QKHgRuxVd4YcHtVJdOuGV-ffRAcUSqGLTrZGqgZy-PkgyPbccq2JPklTHIQmWhoiGwvYKi2N7C_IpJKNoEQrnJSd9UKTRoiScNKryvC9GNyRZkUQvO1UIbRW3YSvGkFMxxsttVEd4aSWVSVVQ4yshSacaFGoplyRNSl4ywtpVzUlMSdFSqlKoUkld4b4jDyR9lhpC0qMaonaWb87sT9WHPUGr1bk5-6ck_oSqT8soISTSjV70TlElA-C91J0pFK8XAGFlndGQ_7pG8gScviQZUDBnFvMTic0rpANLvjEPMrCDbVjutlQaCH_Bh3kvod_Ly_0guF73ndAAuZAgvgPIBPGDz8--BPGvilfYYwOTCr3lSq-Tjq93fJMzfdo7G2oHcPRdO9D7lHoGeTBKqDQSS0gj8RdRmHHq-ry_5MszQHX-JG4Syi0opOqhNxb2d37C9fZLdcXtucR8_3vRCxKMWIhjouITQA_-bO0NbWaAwQBjeIN_RQMQEGAcbgA1aoUFeSwfh-EnrcGCn2J-nhIe6Ps-LWFPPQodG6_PoVOu51HFLo95AGFYq8hj1apuPM9lMpaNpAzcef7TuTPGL0scgs46geMQvEFbax83303xgbc914o9LyTvDGQQ4vnHeYRDm5FeLG7BSdvEjsIaBi7wETePMJhsmC1f5PVQUojZHXIcJwhBMGMn1ky6Re8nemHg3600C8sJcVdNmE8sGQ9gdh7YwYTDxnGcWL4tofcx_TZUAcrFog730a-hXwIu9jbJKRBirQvMDkRBYmqjuAofd1ZiYUhSzIKUludyE8chtRIylWaeh6zR-SLPjkDKYV6APIp1Pa7NdCgQsSyMKPQdJCzVcYiP6bQHlpckl6YlmRJhK6ZRtWQs4SCuVDQ8zzmB1kY2m9s_BgnUcbigVGrKMuC2B7k_ovl9LORkDM68v_N-slefVb-D8Y62wYFF2mSsJ0ot6wACpXcQg66Lu7clf0vq7Uyz8ZNflTHrrD04CdYZO3Nd7IWuuTH6Tz5_8_a_zpr91l667wmMR4wasd0fl7ZCoM4uzQuJXlWl3bHpphhRYzGw9mPp4p44j0u1r8eeYdkqUQvKo2OHLVRNV7TbQt5QkHtdloYyFNMza4Tv7paSqE8mvOQMVfULql0Zc1Ji2t2sDa_Z8Nb9-zC3Vnx40Y8dLK31-PVuzIdYpfGr-pZELx-AUS3jKfx4pLfYHlGK67CRimd1XqUQncv-owGHsXng50L7Vw6zOFIx2LrUeajxIbHCmN08f4ZUexIF88a6h4oQ8mmLB4wcaSzKhyGdFF6ULI3gR3pWLedFA9zsZXmBQeBnBRaaVhpR7ooLTQKRwmLxIx6nvuHkkWx00MtcVI4SWyaS0e9ASIdJGtvcbfRxBul2KNJ7FbaryjZORy9heTmwlFKZ3PpiJKOcyO56EiTim_t6fn0bWw8_v3h8-O7x89P797_CBS4gdzRY4MEnBb98Pnxl3fjAsuj2YKn_z68v0y6jSMX205thbNmDQ_HYmhtgMJX2SDD-4vqsFvQhUKy46WvKtVBDv94-zZ-43n2SF6wPrx-5l9BHHJyDTF4WEdv3y4Q36nG9iNGuQbp0t5cAR5ofw04Xa_DN-kC-KNrj0rSuJL3Gm0g_AXNn6HdZ2vGErDxtK8_mzy86Kbc3d_P3GI-AplzhYnZcvdcdAr_9NnTzGQYvlpJAYstmxSuWLC8fG1hQ2Hf8fYgC5fuYX9G2NLiPKPphrovf63d1fI3YWudeG4rjo9p0x0F-njViu9NZn7hpjjkFm5uRBt-1iTFNPseeZoZnTrH00FW-I0b21dqsutUTSKrw8jTanTMv-1JOHnyeKxbUjt6TarYZ11j-HU4-wyY_c3g18SIxhzIDsn7irnOlrfKbiAHMQ3Cq6n5W44i3Hc8_cnPsAevtPUTjwMp1amhBBsT2_lrIg3he8z0nzufOjJefB86378T3mSG89HwpryTTU4KRLS_T0zU4Nr9ikC0fS9p6shV2mqPs5x0wv3-QQnu9yTNwW53J_fHDn_PcD9kDK0mKbnh-iCEWWwYz5is8U1QGttAphR0K0Q5PWD6D7zZ4-GIsPA3pTq5OWZV0V2B-tqodpyo-fNHI9oLYi3MAdt32As8yC8vvwM"><img src="docs/readme/circuits/circuit-charge-pump.jpg" width="100%" alt="Schematic: Charge pump"></a><br><sub><b>Charge pump.</b> A transistor, a capacitor and two diodes make the gate supply above the output. <a href="https://app.bspicesim.com/#c=VRz3Vu1Y3Y_bNhL_V4i5x-P6JOpbb84u0jvg0myTYvsQGAEt0TYTSVRFWl432P-9GFLWx9ZO0b7cyy0CMCNyfjOc-ZHD8TfY6gJyn0LDawE53B94txekPdZtTvbcCKKPbVudCd-qXhBzEEQdTXs0QKHgRuxVd4YcHtVJdOuGV-ffRAcUSqGLTrZGqgZy-PkgyPbccq2JPklTHIQmWhoiGwvYKi2N7C_IpJKNoEQrnJSd9UKTRoiScNKryvC9GNyRZkUQvO1UIbRW3YSvGkFMxxsttVEd4aSWVSVVQ4yshSacaFGoplyRNSl4ywtpVzUlMSdFSqlKoUkld4b4jDyR9lhpC0qMaonaWb87sT9WHPUGr1bk5-6ck_oSqT8soISTSjV70TlElA-C91J0pFK8XAGFlndGQ_7pG8gScviQZUDBnFvMTic0rpANLvjEPMrCDbVjutlQaCH_Bh3kvod_Ly_0guF73ndAAuZAgvgPIBPGDz8--BPGvilfYYwOTCr3lSq-Tjq93fJMzfdo7G2oHcPRdO9D7lHoGeTBKqDQSS0gj8RdRmHHq-ry_5MszQHX-JG4Syi0opOqhNxb2d37C9fZLdcXtucR8_3vRCxKMWIhjouITQA_-bO0NbWaAwQBjeIN_RQMQEGAcbgA1aoUFeSwfh-EnrcGCn2J-nhIe6Ps-LWFPPQodG6_PoVOu51HFLo95AGFYq8hj1apuPM9lMpaNpAzcef7TuTPGL0scgs46geMQvEFbax83303xgbc914o9LyTvDGQQ4vnHeYRDm5FeLG7BSdvEjsIaBi7wETePMJhsmC1f5PVQUojZHXIcJwhBMGMn1ky6Re8nemHg3600C8sJcVdNmE8sGQ9gdh7YwYTDxnGcWL4tofcx_TZUAcrFog730a-hXwIu9jbJKRBirQvMDkRBYmqjuAofd1ZiYUhSzIKUludyE8chtRIylWaeh6zR-SLPjkDKYV6APIp1Pa7NdCgQsSyMKPQdJCzVcYiP6bQHlpckl6YlmRJhK6ZRtWQs4SCuVDQ8zzmB1kY2m9s_BgnUcbigVGrKMuC2B7k_ovl9LORkDM68v_N-slefVb-D8Y62wYFF2mSsJ0ot6wACpXcQg66Lu7clf0vq7Uyz8ZNflTHrrD04CdYZO3Nd7IWuuTH6Tz5_8_a_zpr91l667wmMR4wasd0fl7ZCoM4uzQuJXlWl3bHpphhRYzGw9mPp4p44j0u1r8eeYdkqUQvKo2OHLVRNV7TbQt5QkHtdloYyFNMza4Tv7paSqE8mvOQMVfULql0Zc1Ji2t2sDa_Z8Nb9-zC3Vnx40Y8dLK31-PVuzIdYpfGr-pZELx-AUS3jKfx4pLfYHlGK67CRimd1XqUQncv-owGHsXng50L7Vw6zOFIx2LrUeajxIbHCmN08f4ZUexIF88a6h4oQ8mmLB4wcaSzKhyGdFF6ULI3gR3pWLedFA9zsZXmBQeBnBRaaVhpR7ooLTQKRwmLxIx6nvuHkkWx00MtcVI4SWyaS0e9ASIdJGtvcbfRxBul2KNJ7FbaryjZORy9heTmwlFKZ3PpiJKOcyO56EiTim_t6fn0bWw8_v3h8-O7x89P797_CBS4gdzRY4MEnBb98Pnxl3fjAsuj2YKn_z68v0y6jSMX205thbNmDQ_HYmhtgMJX2SDD-4vqsFvQhUKy46WvKtVBDv94-zZ-43n2SF6wPrx-5l9BHHJyDTF4WEdv3y4Q36nG9iNGuQbp0t5cAR5ofw04Xa_DN-kC-KNrj0rSuJL3Gm0g_AXNn6HdZ2vGErDxtK8_mzy86Kbc3d_P3GI-AplzhYnZcvdcdAr_9NnTzGQYvlpJAYstmxSuWLC8fG1hQ2Hf8fYgC5fuYX9G2NLiPKPphrovf63d1fI3YWudeG4rjo9p0x0F-njViu9NZn7hpjjkFm5uRBt-1iTFNPseeZoZnTrH00FW-I0b21dqsutUTSKrw8jTanTMv-1JOHnyeKxbUjt6TarYZ11j-HU4-wyY_c3g18SIxhzIDsn7irnOlrfKbiAHMQ3Cq6n5W44i3Hc8_cnPsAevtPUTjwMp1amhBBsT2_lrIg3he8z0nzufOjJefB86378T3mSG89HwpryTTU4KRLS_T0zU4Nr9ikC0fS9p6shV2mqPs5x0wv3-QQnu9yTNwW53J_fHDn_PcD9kDK0mKbnh-iCEWWwYz5is8U1QGttAphR0K0Q5PWD6D7zZ4-GIsPA3pTq5OWZV0V2B-tqodpyo-fNHI9oLYi3MAdt32As8yC8vvwM">Open and run</a></sub></td>
</tr>
</table>

</details>

<p align="center"><b><a href="hardware/circuits/README.md">All 33 circuits</a></b></p>

## Two products

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/case-full.jpg" width="100%" alt="Render of the full instrument: tall black case with display, keys, knob and binding posts"><br><sub><b>Full instrument.</b> Main board, front panel, display, keys and knob. Render.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/case-standalone-4x3.jpg" width="100%" alt="Render of the standalone: a small flat black case with orange accents"><br><sub><b>Standalone.</b> The main board alone in a flat case. Render.</sub></td>
</tr>
</table>

| | Full instrument | Standalone |
|---|---|---|
| Control | Its own panel, or the app | The app, over USB or Ethernet |
| Power | Mains, through the 24 V module inside, or USB-C PD, 20 or 21 V at 3 A | USB-C PD, 20 or 21 V at 3 A, on as soon as it has power |
| Display and keys | 3.5 inch display, 22 keys, knob | None |

The full instrument has a 24 V AC to DC module inside, with a mains inlet, fuse and switch at the rear. It also runs from USB-C.

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/scene-standalone.jpg" width="100%" alt="Render of the standalone with two leads to a small radio board"><br><sub><b>Standalone</b> with a board connected. Render.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/scene-sleeping-board.jpg" width="100%" alt="Render of the full instrument with two leads to a small radio board, the display shows 4.20 microamps"><br><sub><b>A sleeping board</b> on the full instrument. Render, demo values.</sub></td>
</tr>
</table>

<p align="center">
  <img src="docs/readme/scene-lab.jpg" width="100%" alt="Render of the full instrument on a laboratory bench, with a monitor, an oscilloscope and a soldering station">
</p>

<p align="center"><sub>Render: the full instrument on a laboratory bench. The monitor shows the app with a real recording.</sub></p>

<p align="center">
  <img src="docs/readme/scene-desk.jpg" width="100%" alt="Render of the standalone on a desk beside a laptop">
</p>

<p align="center"><sub>Render: the standalone on a desk, powered over USB-C.</sub></p>

<details>
<summary><b>Ports and sizes</b></summary>
<br>

<img src="docs/readme/ports-standalone.jpg" width="100%" alt="Labelled render of the ports of the standalone unit">

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/diagrams/size-full.jpg" width="100%" alt="Drawing: size of the full instrument"><br><sub><b>Full instrument</b>, size in mm.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/diagrams/size-standalone.jpg" width="100%" alt="Drawing: size of the standalone"><br><sub><b>Standalone</b>, size in mm.</sub></td>
</tr>
</table>

</details>

## Get PowerAnalyzer

I don't sell kits or finished units, so you build one from the files here. Updates come from this page afterwards.

| What | Where | Holds |
|---|---|---|
| **App and firmware** | [Latest release](https://github.com/arwidcool/PowerAnalyzer/releases/latest) | The app for the microSD card and the update file for the boards |
| **Build guide** | [`hardware/BUILD-GUIDE.md`](hardware/BUILD-GUIDE.md) | From ordering the boards to the first start |
| **Main board** | [`hardware/main-board`](hardware/main-board/README.md) | Gerbers, parts list, part positions, schematic, 3D model |
| **Front panel board** | [`hardware/front-panel`](hardware/front-panel/README.md) | The same for the front panel |
| **EasyEDA project** | [`hardware/easyeda`](hardware/easyeda/README.md) | Both boards, to open and edit |
| **Full case** | [`hardware/case-full`](hardware/case-full/README.md) | Printed parts, with [knob](hardware/knob/README.md), [feet](hardware/feet/README.md) and [key mat moulds](hardware/keypad-moulds/README.md) with a [casting guide](hardware/keypad-moulds/CASTING-GUIDE.md) |
| **Standalone case** | [`hardware/case-standalone`](hardware/case-standalone/README.md) | Base, lid and front plate in one print file, and STL |
| **Manuals** | [`docs/manuals`](docs/manuals/README.md) | User, programming and two hardware manuals, PDF |

### Get started

You need the unit, a mains cable or a USB-C PD charger with 20 or 21 V at 3 A, and a USB-A to USB-B cable or a network cable.

<img src="docs/readme/diagrams/what-you-need.jpg" width="100%" alt="Diagram: the unit with mains cable, USB-C charger, data cable, leads and thin wire">

<p align="center"><sub>The unit and what goes with it.</sub></p>

1. Plug in the mains cable, or the charger into **USB-C**.
2. Connect **USB-B** or **Ethernet** to your computer.
3. Open `http://10.77.0.1` over USB. Over Ethernet, open the address shown on the display. For the standalone, use `poweranalyzer-xxxx.local` or look in your router's list.
4. Set the voltage and the current limit.
5. Connect your board to the posts and switch the output on.

<details>
<summary><b>Connections, step by step</b></summary>
<br>

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/diagrams/connect-usbc.jpg" width="100%" alt="Diagram: a USB-C charger connected to the left side"><br><sub><b>Power</b> from a USB-C charger.</sub></td>
<td width="50%" valign="top"><img src="docs/readme/diagrams/connect-computer.jpg" width="100%" alt="Diagram: USB-B to a computer, Ethernet to a router"><br><sub><b>Computer:</b> USB-B or Ethernet.</sub></td>
</tr>
</table>

<p align="center">
  <img src="docs/readme/diagrams/connect-board.jpg" width="60%" alt="Diagram: two leads from the output to a board">
</p>

<p align="center"><sub><b>Your board</b> on two leads.</sub></p>

<img src="docs/readme/ports-full.jpg" width="100%" alt="Render of the full instrument with each connector labelled">

<img src="docs/readme/diagrams/front-contacts.jpg" width="100%" alt="Diagram: each contact of the front connectors">

<p align="center"><sub>The front connectors, contact by contact.</sub></p>

</details>

### Updates

**Help > Check for updates** installs the app, main board and front panel. A firmware file goes in through **Instrument > Update firmware...**, over USB or Ethernet, in about 20 to 30 s with the output off. If power fails while it writes, the next start finishes or goes back. A firmware that does not start is replaced by the old one by itself, on the main board and on the front panel.

<p align="center">
  <img src="docs/readme/update.png" width="75%" alt="The update window with the versions on the unit, the new ones, and the buttons Choose file and GitHub">
</p>

<p align="center"><sub>The firmware update in the app. Example versions.</sub></p>

## Documentation

| Read | For |
|---|---|
| [User manual (PDF)](docs/manuals/PowerAnalyzer-User-Manual.pdf) | The app: every page, tool and command |
| [Programming manual (PDF)](docs/manuals/PowerAnalyzer-Programming-Manual.pdf) | Every SCPI command with its answer, Python, examples, the sample stream and the command line |
| [Hardware manual, full instrument (PDF)](docs/manuals/PowerAnalyzer-Hardware-Manual.pdf) | Connections, front panel, limits, specifications and care |
| [Hardware manual, standalone (PDF)](docs/manuals/PowerAnalyzer-Standalone-Hardware-Manual.pdf) | The same for the unit without a front panel |
| [Hardware](hardware/README.md) | Boards, parts and cases |
| [Firmware](firmware/README.md) | Building both boards and the update file |
| [App](app/README.md) | Building and running the app |
| [Python package](python/README.md) | Automation from Python |

## Limits

- Sources only. It cannot sink current and is no electronic load. Do not connect a battery or another supply to the output.
- Not isolated. The black post is connected to the ground of USB, trigger and logic port.
- No password on the network. Anyone on the same network can control the unit.
- One output, 15 V and 3 A. Below about 4.5 V the output stage gets warmer, and its heat is held at 5 W. The 5 W is heat inside the unit, and the output still gives up to 45 W. The current drops at very low voltages: about 1.8 A at 2 V and 1.3 A at 1 V.
- Figures at 3 A are for a 24 V DC supply.
- For the lowest noise use a 24 V DC supply. USB-C chargers add some hum.
- A range change can move the output. About 17 mV for under half a millisecond with 10 mA pulses.
- At a range change a few samples, under 0.1 ms, are not measured. The app draws a straight line there.
- A load switched on hard can pass the current limit for up to about a millisecond.
- After a voltage change the unit's own 44 µF settles. For the lowest currents wait a few seconds.
- A USB-C charger without 20 or 21 V at 3 A does not run the output.
- Logic lines work at 3.3 to 5.5 V, from your board. An output has no resistor in series.
- No Wi-Fi, Bluetooth or battery.
- No calibration certificate and no EMC or safety certification.

## What's new

<!-- news -->
**0.2.3.** **Calibration**: A power cut while it is saved leaves the old one or the new one, never a mix. **Guided calibration**: Closing the window always leaves the output off. A slip at the first voltages is asked about. **Front panel update**: One that did not begin leaves the panel as it was. **Display**: A screenshot no longer freezes it. **Long measurements**: Statistics say which time they cover. Lost samples are counted as the samples beside them.

**0.2.2.** **Guided calibration**: Calibrate with any multimeter, step by step, with a picture of every wire. **Output start**: A lower voltage set while the output starts is taken at once. **Remote sense**: Each start measures the wires anew. Other wires no longer get too much voltage. **Current limit**: A small limit holds its value after a change, also at low voltage. **Updates**: The firmware before stays kept until the new one is confirmed. **Recordings**: Timed ones hold their whole time. Long ones no longer fill the memory.

**0.2.1.** **Device limits**: A trigger pulse or a waiting sequence no longer passes them. **Protections**: The short guard and the power limit see currents over 4.3 A. **Over-current trip**: The unit's own capacitor no longer trips it. **Remote sense**: Right sooner after it is switched on. Far less overshoot. **Front panel update**: Firmware that crashes is not kept. **Recordings**: Lost samples are counted right. Many marks no longer stop the saving.

**0.2.0.** **First stable release**: For the web app, the main board and the front panel.

<details>
<summary>Earlier versions</summary>

**0.1.83.** **Front panel update**: New firmware is checked. If it does not start, the old one comes back. **No front panel**: The main board updates without one.

**0.1.82.** **Small currents**: LOW shows 5 nA steps, on the unit too. **Logic port**: The Logic tab shows the port as it looks on the unit.

**0.1.81.** **Range changes**: Much smaller current peaks, and every reading is drawn.

**0.1.80.** **Voltage steps**: Smaller current peaks in 10 mV steps up, most at 14.8 V.

**0.1.79.** **Voltage steps**: Smaller current peaks in 10 mV steps up and in falls.

**0.1.78.** **Voltage steps**: The unit's own capacitor hardly shows as current any more. **Pulses**: Overlay draws every sample on the live page too. **Pulse shares**: Stay right when current flows back between pulses.

**0.1.77.** **Small windows**: No panel covers the plot any more. **Lost samples**: Time without the unit, as in a restart, no longer counts. **Settings**: A trip that is not set reads 0 here too.

**0.1.76.** **Resets**: Each figure resets by itself. Click it or its arrow. **Reset all**: In Statistics, in Totals and under Analysis. **Logic**: One button reads a bus. The text stands under its signal. **Logic lines**: Point at a line: level, width, period, frequency. **Trigger**: Shows what it waits for and what fired last. **Trigger port**: Now called In/Out, with a picture of the pulse. **Texts and panels**: Cut and overlapping parts repaired in 20 places.

**0.1.75.** **Logic Send**: Both: hex on one line. Click it for all bytes. **Settings**: Record for up to 20 days with means. **Recordings**: The table fits a narrow panel.

**0.1.74.** **Plot**: 100 kSPS keeps its peaks while you zoom.

**0.1.73.** **Plot**: 100 kSPS shows at once. The scale stays still. **Logic Send**: Text and Hex columns with a divider. Line breaks are shown. **Link**: Shows USB or Ethernet.

**0.1.72.** **Plot**: A lower sample rate shows only its own samples at every zoom. **Load only**: Current without the capacitors on the output. Under Tracks.

**0.1.71.** **Range changes**: No false peaks from LOW to MID with a device that has large capacitors.

**0.1.70.** **Range changes**: Fewer peaks from LOW to MID with a load.

**0.1.69.** **Range changes**: No false peaks between LOW and MID at small currents.

**0.1.68.** **Range changes**: Peaks between LOW and MID taken off with nothing connected too.

**0.1.67.** **Range changes**: At a steady voltage LOW and MID show the current as measured.

**0.1.66.** **Range changes**: Peaks between LOW and MID taken off every single sample.

**0.1.65.** **Range changes**: Smaller peaks between LOW and MID, single samples too.

**0.1.64.** **OVP and OCP**: Beside Voltage and Current, with three decimals.

**0.1.63.** **Range changes**: Peaks between LOW and MID are taken off the current. **Export**: Corrected current, on or off. **OVP and OCP**: The set trips beside Set and Limit.

**0.1.62.** **Logic in the plot**: Each bus has its own rows. On or off: Logic, In plot. **Saved commands**: Repeat all sends them in turn: Logic, Send.

**0.1.61.** **Logic in the plot**: UART, I2C and SPI bytes under the traces, at their time. On or off: Tracks.

**0.1.60.** **Logic port**: 264 bytes a transfer. UART to 12.5 Mbaud, SPI to 50 MHz, I2C to 1 MHz. **Stuck I2C bus**: Freed by itself, or by hand: Logic, Send, Free the bus.

**0.1.59.** **Logic port**: Sends and receives UART, I2C and SPI: Logic, Send. **Logic lines**: D0 to D7 as outputs, with pulses: Logic, Lines.

**0.1.58.** **Export**: CSV with every sample works for long recordings too. **New project**: Asks first when the recordings are too large for Undo. **Output relay**: The Instrument menu sets it back to Auto.

**0.1.57.** **Firmware update**: Update is there again when a second file is chosen.

**0.1.56.** **Relays**: The marks in the plot keep their place while it scrolls.

**0.1.55.** **Plot**: Fine lines instead of blocks when zoomed in. **Display**: The frame of the knob goes away after 5 s. Turn or push to see it.

**0.1.54.** **Not measured**: The line goes on over it. Marks: View, Tracks.

**0.1.53.** **Range strip**: Shows the range of every sample when zoomed in.

**0.1.52.** **Plot**: No more short holes while the voltage falls.

**0.1.51.** **Relay marks**: Their names show only where there is room. Zoom in to read them.

**0.1.50.** **Firmware update**: Only boards with a different version are ticked.

**0.1.49.** **Firmware update**: The front panel shows its full version.

**0.1.48.** **Firmware update**: The bar shows the real percent of each step.

**0.1.46.** **Battery**: The unit has the same batteries and curve as the app. **Plot**: Drawn by the graphics card.

**0.1.45.** **USB address**: Settings, Network shows the USB and the Ethernet cable, each with its address. **Name**: The name shown is this unit's own.

**0.1.44.** **Plot**: No flicker while it moves.

**0.1.43.** **Plot**: No value on dips under zero. **Brightness**: Even at every zoom and rate.

**0.1.42.** **Pulses**: Pulses at uneven times are counted one by one. **Smooth plot**: No stalls with thousands of pulses in view.

**0.1.41.** **Pulses**: Pulses that follow each other are one type, at any level. **Smooth plot**: Also with thousands of pulses in view.

**0.1.40.** **Trigger port**: Now in the left panel, tab Port. **Trigger port in**: Can also set a voltage or zero the totals, several at once. **Tabs**: Every tab is a box.

**0.1.39.** **Pulses**: Noise at rest is no pulse. The smallest one found is about 9 µA.

**0.1.38.** **Trigger port in**: A pulse starts a capture, a recording, the output or a sequence. **Trigger port out**: Choose what sends the pulse. **Pulses**: The unit at rest, switching or changing voltage is no pulse. **Layout**: Yours is now called Default.

**0.1.37.** **Voltage goes up**: No more spikes of 2 to 4 mA from the unit itself. **Pulses**: Noise is no pulse. **Plot**: No shimmer at any browser zoom.

**0.1.36.** **Guide**: Point at anything and press F1. **Keyboard shortcuts**: Now on ?.

**0.1.35.** **Side panels**: Tabs now, two sets on each side. Drag the line between them. **Protection**: Left, tab Limits. Output relays are in Output. **Pulses on the right**: A card for each pulse type. The table stays below. **Active and Sleep**: Right, a tab of its own. **Bottom tabs**: In groups: Analyse, Capture, Logic, Log.

**0.1.34.** **Auto scale**: Fits everything on screen. Peaks, over the graph, has the other ways.

**0.1.32.** **Start and end voltage**: On the selection card, with the average.

**0.1.31.** **Phone layout**: Open the page on a phone.

**0.1.30.** **Battery life**: One panel in the right pane, with where the charge goes. **Record**: Only at the top right, or F5. **Input voltage**: Status bar. **Range changes in the Log**: Off at the start. Turn on Range in the Log tab. **Peaks**: Values on peaks above the scale. Labels, Windows or In scale, over the graph. **Arrange**: Layout in the menu bar. Drag sections and tabs. **Repeat start-up**: Capture menu. Starts the device many times and marks the odd run. **Layouts**: Menu bar, beside Layout. Bench, Battery and more. **Two bottom panels**: The button at the right of the bottom tabs. **Panels in own windows**: The button in each panel head. **Marks tab**: Bottom panel, beside Pulses. Figures between marks. **Record from power-on**: The arrow beside Record. **Previous view**: Backspace, or the View menu. **Sleep current**: Beside the big current figure. **Pulse figures**: Point at a pulse. The Pulses tab has the mean too. **Compare**: Right-click a recording tab. **Change against references**: Right pane: peak, charge, energy, length. **Copy for issue**: On the selection card. **Copy as Python**: Console tab. **Progress and Cancel**: Opening, crop, downsample and CSV export. **Why the link failed**: Bar over the graph.

**0.1.0.** **Record starts at once**: Saved to Downloads when you stop. **Keep last 30 s**: Opens what you just saw in a tab. **Graph and controls in own windows**: Press Detach. **Average under every figure**: For the shown part. **Smoother live plot**: The trace moves evenly.

</details>
<!-- /news -->

## Licence

Hardware, firmware, app and documents are under the [MIT License](LICENSE). A few parts of others keep their own, see [Third-party parts](THIRD-PARTY.md). The same project is on [OSHWLab](https://oshwlab.com/arwidvasilev/project_ouufawou).

## How the code is organised

The unit serves the app from its microSD card. The interface in `app/ui` is TypeScript, and the engine in `app/crates` is Rust, compiled to WebAssembly, so the math runs in your browser.

On the main board one core measures, regulates and talks to the computer, and the other draws the display. The front panel has a processor of its own for keys, knob, lights and clock.

## Build from source

The main board firmware builds with PlatformIO and the [CH32V platform](https://github.com/Community-PIO-CH32V/platform-ch32v). Set `PLATFORMIO_BUILD_DIR` to a folder for the build output first:

```
cd firmware/main-h417
pio run
```

The front panel firmware is in [`firmware/front-panel-v203`](firmware/front-panel-v203/README.md). Building the app is in [`app`](app/README.md).

<details>
<summary>Repository map</summary>

| Folder | What is in it |
|---|---|
| [`firmware/main-h417`](firmware/main-h417) | Main board firmware, two cores |
| [`firmware/front-panel-v203`](firmware/front-panel-v203) | Keys, knob, lights, buzzer, clock and POWER |
| [`app`](app) | Browser app, desktop app, engine and manual text |
| [`python`](python) | Python package |
| [`hardware`](hardware/README.md) | Boards, parts and circuits |
| [`docs`](docs) | Manuals |
| [`tools`](tools) | Scripts |

</details>

## OSHWLab

PowerAnalyzer is my project on [OSHWLab](https://oshwlab.com/arwidvasilev/project_ouufawou) for EasyEDA Spark 2026, designed in [EasyEDA Pro](https://easyeda.com).

Arwid
