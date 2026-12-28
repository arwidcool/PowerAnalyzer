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
  <img src="docs/readme/photo-unit.svg" width="100%" alt="Photo: the full instrument">
</p>

<p align="center">
  <img src="docs/readme/video.svg" width="100%" alt="Video: PowerAnalyzer at work">
</p>

<p align="center">
  <img src="docs/readme/hero.jpg" width="100%" alt="The PowerAnalyzer app in a browser: a current trace with microamp sleep and radio bursts, the voltage below it and the controls at the side">
</p>

<p align="center"><sub>The app with its built-in demo signal: a board that sleeps and wakes to send.</sub></p>

## What it is

A bench supply and a current meter in one box. You set a voltage and a current limit, switch the output on, and see what your board draws from the first moment. It changes its three measuring ranges by itself, so you never pick a shunt. It also works without a computer, from its own display, keys and knob.

<img src="docs/readme/hero-both.jpg" width="100%" alt="Render of the two PowerAnalyzer cases: the tall full instrument with display and the small flat standalone">

<p align="center"><sub>Render: the full instrument, and the standalone, coming soon.</sub></p>

<table>
<tr>
<td width="50%" valign="top"><img src="docs/readme/photo-standalone.svg" width="100%" alt="Photo: the standalone"></td>
<td width="50%" valign="top"><img src="docs/readme/photo-sleeping-board.svg" width="100%" alt="Photo: measuring a sleeping board"></td>
</tr>
</table>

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

The analog sections, drawn like the schematic pages with the same part names. They run in your browser in [BetterSPICE](https://github.com/arwidcool/BetterSPICE) with real part models, and each circuit names its stand-ins.

<table>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=aOwVYZ1Y3W7duBF-FYK9pbUkJVKU7pxkvWiRdLN20BRIjUBH4rFl60gCRf8l8APtA_QF-gD7TMUM9Zv6pIv4wjwjcb4ZznwcjviV7oaS5oLRtjhYmtOLbu_J4Avnc9J2pLxzzraeuLvhmtSt74i_tmRfN946sivaW8poWXh71bknmtP33YN1p23RPH2xjjJa2aF0de_rrqU5_XBtSQ8zyPBQ-_KalE032IF0gGtSTv7z7zPS7Yk99P6JlEVflLXv3BCRUyIjSd798TtxdqgH3znS3zXNgN5cFd6SqntoydB0D80TI0Nw892vF2c_fyBdb9thfEeKtsJ308IGXzwN5K6trCMJOY3Ix2vb4ozRR9RmpCDeFe1oGxys7cr67CvZdw4ft_ZxjGNEPrinnAzWk_OU-I4ITm7_-B09eSjAxNofCHREGR3qA82_0srTnEeccy4YHXprK5QNo_fnRXtlaS4VTr5rCm9B42D9dVfRnF7ZAlIw-K4HHcXooXi88LafEZ-fGe0L5weaf_pKa1D6R91SRv1TD1y4r0rKaF-3MOGTZjK7ZJ80i-PLS0Z7MHZPc5k8P7NR-0KslEP8VgBCMwEIQo6jYiKFMYZxhgSqSHD3vtvvR88dPOQRl_ATngo-_S3W3zs7DCsH-rtmsCv7sWRCXTIcs8WeoDln9F7SXDH6UFf-GkzFjPbW1V01elDZpniafagHG6KoGN0XTTMKiy9v5OJIVXfV2g-JIWQwysWPepjywhPFE8Noi_vS4XNpeKoZ3d3TPBZRxmgNP2G-YPTQVbaB8L97_TepT2FL3nQQxDRVwp4YRuvb_Ygea2FiRuvBTeakZvQAgtGMtg6N3t_Ag0Qy2tQ7mtNDXbquLPoTIX_6tf18YQ91BG_w_UV350pYqCse6OjNXyEIWtuytLudMXy_y7iYXr6tWyCuFFlqnhm9L1xdtJ7m9IttraNzEM_jJYjODutUaiaBOrFmsZhD6EZeLGl4vUpDWfQrhCQJCEmyRighatKepBu36soWzeLWG3E8twrhGIwy3eRW2BMh10nNQjrh4ZRMuUrmu3fio5Bv6fcC9NvKk_7QrSOkJZNAds2ZNOCQAXkmve9ofiIiI2NGb3uaxzGj9xVAgHtNcdhVBboEzoaaI-KJjEh7d0VzATujvBogarGK7UkGYnWoYZVRKu2J4OFJ8Uhzie8RVig2ByUZ6SoihRMC98xISsWo9zjRLLH557nk73nyBgjlHaYgH2O7CRceNis-Jcf4pBMWY7QMjN_yaUWo8_QoBGeJDAFP9BpCym8wflu50bdrUqaGxUDKVLEYKmRqWLKQcwd1TwsoTVMgXr02KoUNv3M011FqIJYl_IwzHQhX3liIbSyVPREC5AELnsX8wZN9iQHPjJgLBebnNpQIKEW1283VaUpdJNKQvRo7iEhxsIi1BS2mWo7vfSg-Wcro4QaNxcC3ww0W0TjLMhCG-UVbBo8ZbRFJa-hPECTLUhmqFPzWKaM9ojMKHgocD1jJHRoCTYdmtMkYhbkGjARmekfzFJl1X-xprrJIS-QPzYWKEuAiokhh4Hnw1yiBb9DfFM4pQNWRBN3HMmhoaQyjj36Hvj3CDBklAn7WNI-nuloe-p8GX7RV4apod-O_KaiNH_q6tJuiqjJZJio1pYqlUbt4W1QF55sdUNl9cdf4VfHSx4tXKoBuDEe1KV4m4sok9kTosMsiLhM9lwMVKlmG7OOwUh24NtP09CIRms4bPeNcBnYuxxgcNutjSoItPKZklJlMBW5hTYiVyOJQF0ZOCg6FDCqHiGQqXzy3-uvPuOA_cXAZm3Bry6Qye7vTqdnGWBm5ibGzpa_39abSCH6sTkBwsxBkFf9vqdmcXmOD_eIBZnQ4aWBU6wMMQ2JSRu14xsffO8zedkV1zNVsNJHpb6piYhYnf_n7-jy8aqtNy7j0ihsNeUxj05ttVOKjKuaYSnJMRa4XtFFRx1SSlCn-ooo-pgKZSV9USY-pZFuVS2hIISeTz2zqHaEBUmxqg6CZUWxqabD3YPBfBZ7FGdtsbTZxELnDgp9jmlk2StCcMj02EQAveBBwBCk08TCyuaWHFp_J8R2OIAU9aPcZ_J8kxaaWHD8BGPyPRylmkFdcqpmkEVNiGBBThjCMFnDEoKg5RMkYhhCiKSgqSGZByWZM7AhBL3QEMDLNRwlGQIlHlFjNM7H1m99h37XWS-QiQZfBUhOkdJbmo59h0qYiAZJKRymF1aKE47J22KuwdsWDpDgLnGWBu2AdJWxQZglbDLCuRZC0gNyihCNI8ZjpOJtZgP0lUAclLEZrSSKRUMIqMkqX0FvubBO-OMcrh_cfzz9fUEYLT_Ng5RKY37tuZ8PE27qFnXNPR3X41lndIFST8kgnWnZN52hO__I6O5USdttQdrDdOOzCF9DOi7ohxR4uNYb5AmRCHSvtgnp2pl9x_v9Rf4FP8hFkbA8XkPjNqTo7exmkXoG8Hi8G5suX8VCAD_fVGTHjyrNXZ6lYcAXE8soV_XVdbqLp7eO8RMnAN3zyQ1dAQ_0ltOD2sW8KaP-9u7OrFW2NqcXYh-WmJdwGMYR3kBD4zB7mS53v3drMLogjNoVkWbQy-351DbUoQ2v9bZaPACYJ1qM5Zk33gFdBPwomxQI23XXBDZGUnLRnMyqPsiMYRkLTNmOc28H6H3IGgNIF6Oejd13_ah9euiv7M75ug3e2cAnX3ISe5IfiqJNVUqCzPqnbnEwfjGTvugOp_UCqwhfDtbWe7OurO2eHaOP35fN_AQ"><img src="docs/readme/circuits/circuit-soft-start.jpg" width="100%" alt="Schematic: Soft start"></a><br><sub><b>Soft start.</b> A slow gate lets the power switch fill the input capacitors without a current rush. <a href="https://app.bspicesim.com/#c=aOwVYZ1Y3W7duBF-FYK9pbUkJVKU7pxkvWiRdLN20BRIjUBH4rFl60gCRf8l8APtA_QF-gD7TMUM9Zv6pIv4wjwjcb4ZznwcjviV7oaS5oLRtjhYmtOLbu_J4Avnc9J2pLxzzraeuLvhmtSt74i_tmRfN946sivaW8poWXh71bknmtP33YN1p23RPH2xjjJa2aF0de_rrqU5_XBtSQ8zyPBQ-_KalE032IF0gGtSTv7z7zPS7Yk99P6JlEVflLXv3BCRUyIjSd798TtxdqgH3znS3zXNgN5cFd6SqntoydB0D80TI0Nw892vF2c_fyBdb9thfEeKtsJ308IGXzwN5K6trCMJOY3Ix2vb4ozRR9RmpCDeFe1oGxys7cr67CvZdw4ft_ZxjGNEPrinnAzWk_OU-I4ITm7_-B09eSjAxNofCHREGR3qA82_0srTnEeccy4YHXprK5QNo_fnRXtlaS4VTr5rCm9B42D9dVfRnF7ZAlIw-K4HHcXooXi88LafEZ-fGe0L5weaf_pKa1D6R91SRv1TD1y4r0rKaF-3MOGTZjK7ZJ80i-PLS0Z7MHZPc5k8P7NR-0KslEP8VgBCMwEIQo6jYiKFMYZxhgSqSHD3vtvvR88dPOQRl_ATngo-_S3W3zs7DCsH-rtmsCv7sWRCXTIcs8WeoDln9F7SXDH6UFf-GkzFjPbW1V01elDZpniafagHG6KoGN0XTTMKiy9v5OJIVXfV2g-JIWQwysWPepjywhPFE8Noi_vS4XNpeKoZ3d3TPBZRxmgNP2G-YPTQVbaB8L97_TepT2FL3nQQxDRVwp4YRuvb_Ygea2FiRuvBTeakZvQAgtGMtg6N3t_Ag0Qy2tQ7mtNDXbquLPoTIX_6tf18YQ91BG_w_UV350pYqCse6OjNXyEIWtuytLudMXy_y7iYXr6tWyCuFFlqnhm9L1xdtJ7m9IttraNzEM_jJYjODutUaiaBOrFmsZhD6EZeLGl4vUpDWfQrhCQJCEmyRighatKepBu36soWzeLWG3E8twrhGIwy3eRW2BMh10nNQjrh4ZRMuUrmu3fio5Bv6fcC9NvKk_7QrSOkJZNAds2ZNOCQAXkmve9ofiIiI2NGb3uaxzGj9xVAgHtNcdhVBboEzoaaI-KJjEh7d0VzATujvBogarGK7UkGYnWoYZVRKu2J4OFJ8Uhzie8RVig2ByUZ6SoihRMC98xISsWo9zjRLLH557nk73nyBgjlHaYgH2O7CRceNis-Jcf4pBMWY7QMjN_yaUWo8_QoBGeJDAFP9BpCym8wflu50bdrUqaGxUDKVLEYKmRqWLKQcwd1TwsoTVMgXr02KoUNv3M011FqIJYl_IwzHQhX3liIbSyVPREC5AELnsX8wZN9iQHPjJgLBebnNpQIKEW1283VaUpdJNKQvRo7iEhxsIi1BS2mWo7vfSg-Wcro4QaNxcC3ww0W0TjLMhCG-UVbBo8ZbRFJa-hPECTLUhmqFPzWKaM9ojMKHgocD1jJHRoCTYdmtMkYhbkGjARmekfzFJl1X-xprrJIS-QPzYWKEuAiokhh4Hnw1yiBb9DfFM4pQNWRBN3HMmhoaQyjj36Hvj3CDBklAn7WNI-nuloe-p8GX7RV4apod-O_KaiNH_q6tJuiqjJZJio1pYqlUbt4W1QF55sdUNl9cdf4VfHSx4tXKoBuDEe1KV4m4sok9kTosMsiLhM9lwMVKlmG7OOwUh24NtP09CIRms4bPeNcBnYuxxgcNutjSoItPKZklJlMBW5hTYiVyOJQF0ZOCg6FDCqHiGQqXzy3-uvPuOA_cXAZm3Bry6Qye7vTqdnGWBm5ibGzpa_39abSCH6sTkBwsxBkFf9vqdmcXmOD_eIBZnQ4aWBU6wMMQ2JSRu14xsffO8zedkV1zNVsNJHpb6piYhYnf_n7-jy8aqtNy7j0ihsNeUxj05ttVOKjKuaYSnJMRa4XtFFRx1SSlCn-ooo-pgKZSV9USY-pZFuVS2hIISeTz2zqHaEBUmxqg6CZUWxqabD3YPBfBZ7FGdtsbTZxELnDgp9jmlk2StCcMj02EQAveBBwBCk08TCyuaWHFp_J8R2OIAU9aPcZ_J8kxaaWHD8BGPyPRylmkFdcqpmkEVNiGBBThjCMFnDEoKg5RMkYhhCiKSgqSGZByWZM7AhBL3QEMDLNRwlGQIlHlFjNM7H1m99h37XWS-QiQZfBUhOkdJbmo59h0qYiAZJKRymF1aKE47J22KuwdsWDpDgLnGWBu2AdJWxQZglbDLCuRZC0gNyihCNI8ZjpOJtZgP0lUAclLEZrSSKRUMIqMkqX0FvubBO-OMcrh_cfzz9fUEYLT_Ng5RKY37tuZ8PE27qFnXNPR3X41lndIFST8kgnWnZN52hO__I6O5USdttQdrDdOOzCF9DOi7ohxR4uNYb5AmRCHSvtgnp2pl9x_v9Rf4FP8hFkbA8XkPjNqTo7exmkXoG8Hi8G5suX8VCAD_fVGTHjyrNXZ6lYcAXE8soV_XVdbqLp7eO8RMnAN3zyQ1dAQ_0ltOD2sW8KaP-9u7OrFW2NqcXYh-WmJdwGMYR3kBD4zB7mS53v3drMLogjNoVkWbQy-351DbUoQ2v9bZaPACYJ1qM5Zk33gFdBPwomxQI23XXBDZGUnLRnMyqPsiMYRkLTNmOc28H6H3IGgNIF6Oejd13_ah9euiv7M75ug3e2cAnX3ISe5IfiqJNVUqCzPqnbnEwfjGTvugOp_UCqwhfDtbWe7OurO2eHaOP35fN_AQ">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=0GJ1_uVYzW7bOBB-FWL2uGNVpEj93ZwGzRbYzQZJmj0ERiFLjK1GlgSKtpsWeaB9mX2mBUnJlpK4KPa6uTBjznwcfvNjjr_DssshpQh1tpGQwq0qVyupSFm3W52SVjVa5loWRDeE-uQOEPJMy1WjniCFq2Yv1bzOqqdvUgFCIbtcla0um9pgrSXRPZ6WalPWWUV09ig70m6rTnbkQTUb0mx1VxbSI3PSbdVKkrzKNi3pSt2RTBNtUHprJIz55J-_SVVuzLbZy7dKyVqTrC6I3jek22RVRYqyKWRH1k1VWK3l9uFhuBZZSr2XsiYr1WzrwloGXkDuPHK7VlIO3mVKlTuZuj2017e6m7Ledlb0yK16SgkV5O5gVBdkn-l8bY-dXEhnShse94169AChzZTuIL3_DmUBKVx3zVblEhD0U2tioWRntMraKN0zH5m_wHvGzbpAaCH9DgpS4T8_Y49xZZ04QuzafTXCCHxkbIF2DQ8YbVPW1pF7H80JvuebPzoRfD-Z_GHgBcdtxqe78YttMbWOxtB8IvgU6UgW4oU48WqCE_kUZ2PlWLyUx8bm_wUaAkf8XVye0yN7q7p4Qd6BtKPJOfPnRxObdyOjGLnhIcYgOfC93EFKAy-KWYhQGsl4RBHKDlLmURYGVM4oQ6ghpR6LfYGgOqvGRcSiCGHTFLKCFG7--ECZOd9-8NE4lPhJGFAqw4eCR3EYA0JVLiGFNqu_lPpd--WdH3rkypV22dTkXO7KXHbvwlngkdu7m3cO1dNftTO-cZmZgsr27nKbrIX03ke6QMi_-JAyOaP-M8IuU2VWa0jhm6ylgjFPZz_BE4_-5zxdXJ6zUyk4pueYgdcJO9U0KDeJh_d0koAKUsb8cQrTF5Fh48bDkIeu8XBu1tDIA5aLBfODxMSC2lj4nohEIvgQjUTEEQ_RBlSECFqbeFEWMy5nUU8M9QaEx7I2XnX5utH68QmOUTyb3wp-AxP6OqlK2U34C07xZ64Sv0UgP0VgwJFT0zE5cjEmkNqWMukc_GTn4G_G7RMbOVrtqm5dPuiRmaAYRAu8F8yY4z1PnC9CIGe9bIpGBEZv8E23BaRCzhKEh2xTVk8WPJ-SRjUXE8rEKd_d4a98fx-PfM-zdmTBKQYmT7gw6-CWeWXIWTRG4KcQROIQwuCHCBeX5-Ept7mPgXjt9sXleXTKJBRvmlwnwankiPqKMGv8o-S4Uk0uu65Rp5DC0IXSrNFrpGmexSdvEE5itUDYl-Yc2zmYj7FrBvZ_GrrnhPkMKevbBLPS0DSMCg7vDttCjGT37Iqs17QtAl119S8UDI7vFafpmoeVgsEutHahs7MWeHijDJpD_QUJ8t5PW43oygptrDm6iB-kIQlZb2dR7IpDHTkIMWiaEBh3BDtKfYXZTzFkbs9a4KE6ncQcilnZROIogl4KBik6Sn2q25rG0HeVbVc04bSSBYy4O90WBYaiLxExSKJPH2cX9GnpGzuLYlecpKzF9J0k_P6EBUKVLWXlXqbDWHD98eLzx8vPf366BYRMQ-qyY2Hycqxz_vF6UHB0vVT44_2ng4K9rUnTVjVL6Q60Z0MK8-nLHw5fC7vB3GUzdHljSsFHyJuqUZDCL_F8zs9i298GuLPR-_8NrD4h3wL78CE88_0J2G1jfWtHVf0SsI_kAEhHgO-TOWMR2Hub-cnxLE1b_jXwgrsBoi8L6PRTZehbZuYg1WhIGcIO0sALLLuvTW0WvjL9oYlNlhcmxsWVytp1mbvg9LfU0j54nJcYLNB98lPTY1d-k_YC8mtbZWUNqVZbaZx6E1wcwf8yU1X6eprrdPbUHWa6me_xfqKLzNQ2CRTppOxIXsmsdlMdkcVKdt7BL3rSkeToyNXr4fUI4AVv586boNT3xGQw4sdTRlMnktmEPd9LTkDyGGn8Oh6Or__kpEFMTnv5W7lak6YmQ_GnLige-b3Zp4YdI_yE4wzFKNQ3OquLWVmnkwHavrbfz0nW2UHfPb7JMssfTX6ZFSc_LGRE2B8LDnP10QmT6OXGfMcW2j4rEoSulbJwM4YZDwXC7jqrV4Yvar5J66LZD9vU2m-rTEsD0ummHW1tsq83WrbDM2wj9boxF15JU1TPz_8C"><img src="docs/readme/circuits/circuit-trigger-input.jpg" width="100%" alt="Schematic: Trigger input"></a><br><sub><b>Trigger input.</b> A clamp, a resistor and two diodes protect the buffer behind the trigger terminal. <a href="https://app.bspicesim.com/#c=0GJ1_uVYzW7bOBB-FWL2uGNVpEj93ZwGzRbYzQZJmj0ERiFLjK1GlgSKtpsWeaB9mX2mBUnJlpK4KPa6uTBjznwcfvNjjr_DssshpQh1tpGQwq0qVyupSFm3W52SVjVa5loWRDeE-uQOEPJMy1WjniCFq2Yv1bzOqqdvUgFCIbtcla0um9pgrSXRPZ6WalPWWUV09ig70m6rTnbkQTUb0mx1VxbSI3PSbdVKkrzKNi3pSt2RTBNtUHprJIz55J-_SVVuzLbZy7dKyVqTrC6I3jek22RVRYqyKWRH1k1VWK3l9uFhuBZZSr2XsiYr1WzrwloGXkDuPHK7VlIO3mVKlTuZuj2017e6m7Ledlb0yK16SgkV5O5gVBdkn-l8bY-dXEhnShse94169AChzZTuIL3_DmUBKVx3zVblEhD0U2tioWRntMraKN0zH5m_wHvGzbpAaCH9DgpS4T8_Y49xZZ04QuzafTXCCHxkbIF2DQ8YbVPW1pF7H80JvuebPzoRfD-Z_GHgBcdtxqe78YttMbWOxtB8IvgU6UgW4oU48WqCE_kUZ2PlWLyUx8bm_wUaAkf8XVye0yN7q7p4Qd6BtKPJOfPnRxObdyOjGLnhIcYgOfC93EFKAy-KWYhQGsl4RBHKDlLmURYGVM4oQ6ghpR6LfYGgOqvGRcSiCGHTFLKCFG7--ECZOd9-8NE4lPhJGFAqw4eCR3EYA0JVLiGFNqu_lPpd--WdH3rkypV22dTkXO7KXHbvwlngkdu7m3cO1dNftTO-cZmZgsr27nKbrIX03ke6QMi_-JAyOaP-M8IuU2VWa0jhm6ylgjFPZz_BE4_-5zxdXJ6zUyk4pueYgdcJO9U0KDeJh_d0koAKUsb8cQrTF5Fh48bDkIeu8XBu1tDIA5aLBfODxMSC2lj4nohEIvgQjUTEEQ_RBlSECFqbeFEWMy5nUU8M9QaEx7I2XnX5utH68QmOUTyb3wp-AxP6OqlK2U34C07xZ64Sv0UgP0VgwJFT0zE5cjEmkNqWMukc_GTn4G_G7RMbOVrtqm5dPuiRmaAYRAu8F8yY4z1PnC9CIGe9bIpGBEZv8E23BaRCzhKEh2xTVk8WPJ-SRjUXE8rEKd_d4a98fx-PfM-zdmTBKQYmT7gw6-CWeWXIWTRG4KcQROIQwuCHCBeX5-Ept7mPgXjt9sXleXTKJBRvmlwnwankiPqKMGv8o-S4Uk0uu65Rp5DC0IXSrNFrpGmexSdvEE5itUDYl-Yc2zmYj7FrBvZ_GrrnhPkMKevbBLPS0DSMCg7vDttCjGT37Iqs17QtAl119S8UDI7vFafpmoeVgsEutHahs7MWeHijDJpD_QUJ8t5PW43oygptrDm6iB-kIQlZb2dR7IpDHTkIMWiaEBh3BDtKfYXZTzFkbs9a4KE6ncQcilnZROIogl4KBik6Sn2q25rG0HeVbVc04bSSBYy4O90WBYaiLxExSKJPH2cX9GnpGzuLYlecpKzF9J0k_P6EBUKVLWXlXqbDWHD98eLzx8vPf366BYRMQ-qyY2Hycqxz_vF6UHB0vVT44_2ng4K9rUnTVjVL6Q60Z0MK8-nLHw5fC7vB3GUzdHljSsFHyJuqUZDCL_F8zs9i298GuLPR-_8NrD4h3wL78CE88_0J2G1jfWtHVf0SsI_kAEhHgO-TOWMR2Hub-cnxLE1b_jXwgrsBoi8L6PRTZehbZuYg1WhIGcIO0sALLLuvTW0WvjL9oYlNlhcmxsWVytp1mbvg9LfU0j54nJcYLNB98lPTY1d-k_YC8mtbZWUNqVZbaZx6E1wcwf8yU1X6eprrdPbUHWa6me_xfqKLzNQ2CRTppOxIXsmsdlMdkcVKdt7BL3rSkeToyNXr4fUI4AVv586boNT3xGQw4sdTRlMnktmEPd9LTkDyGGn8Oh6Or__kpEFMTnv5W7lak6YmQ_GnLige-b3Zp4YdI_yE4wzFKNQ3OquLWVmnkwHavrbfz0nW2UHfPb7JMssfTX6ZFSc_LGRE2B8LDnP10QmT6OXGfMcW2j4rEoSulbJwM4YZDwXC7jqrV4Yvar5J66LZD9vU2m-rTEsD0ummHW1tsq83WrbDM2wj9boxF15JU1TPz_8C">Open and run</a></sub></td>
</tr>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=iXg9AZ1ZW1PcyA7-K64-L5BonL769kYgSWUrC1uBsFu1h0N5PD2ME4_t2J4BNsV_P6VuXwkmyfJAj2zpa0ktq6Xub2RZJyRiQPJ4q0lELousiW-0kxVFGTmb4tZpNtopdk25a5xNka1qRzmXBEgSN_qmqO5JRP4obnV1lMfZ_T-6IkBWuk6qtGzSIicRudhoJ96WWbpOdeUkxbaMK12PYW_TZmPoWjfOPs522onzlVM3WleWMUtzHVdOpW92WdwUlescOVkRr5xi7QjnyKlv0ybZ6NopciNarNeuczHMsErL2lkXlRM722Kr88ZwJcVW184yTr64zkV1HznJJs5vtJ0R0ZNdVSFzmjsfingFTlE52_iLdo5F6NTbOMt05RIgdbol0Teyakik9MIHUpdar0hEXUqpArL_iLgkYtTwog0aBba62RQrEpEbHaPj6qYorZQEso3vzhtdWsiHByBlXDU1if7-RlKUuSwrTYA09yWu236VECBlmiPH34ICC64AR86vroCUON2eRMr1Hh6gRfjExABQ75bJl2aEISkweQVm9HAUwEIcvfa5h8877DLNi11DIvL-NMqcN_jv3elJtHTOPl1ElXN08luEFjZpk-Fsx2fnPPQVJ0D01126R4hWke0ua1ICJC9WuiaRBLLL09bwlqXSNWnnrdCr3d9Drz0DfoV2tgJJXHYCCYm4XjA-8Mop77Kuko7ZmoTa6LuyIhExKxqG3AuYUuzFwf6AAztcMJfLQ9S5JtFICwUc5Bh7qrignDPm-pxNROYVF26oF2ye-0eqsxe7Kt6WB_sDarQ-XIwe4m-1sK-etuX5qfbDVNYrrw7YS31XHmzT_EBS2MZ3BwtJYXGwPxDWad7hK-rS4PDwqQk94KCAzbuPTVbcA3_MukqLle6Y05pETC-YBJKb70sNcj4Ez08xmiMAb35xgunSBL-0NOrFQeiqF-g4cfgSXdUtEnWZ8ZKQQA9fou5B8CLLW98u4mX9HSvlh4eHi_pr1RyMUBezqIufRz38H3-JnqSHhy-VXnjfLxsFAb9iO9MLD82ijD0TMPwnAoYCx3C5AhKXZVXckWgdZ7UGsiluSUT-rNKm0bmzroqtSfGruInrjdZN5OD3S51Lp9JrXek80eBQVyjn0llVRVnsGiduzEaTZHFdOyX-W-l9iow6j5eZRgbmes6l65wWCF9t48zJ0m3auORhnHPlkHPbAGoTrgqA-VeAI2d9Yk3abYRKH4iuqz5-93GVxrnx5krHGemneL9N82GOdLIxeB5iA47M7-dIDSjjg5ofGWUDRvtRtBi-tBuAH-B4NXwt1KV8bGkwZ2nQWhr82FIePGfqRxXMack4eKgl83AcaRnSkI4MVeEcAm8R-GMEFvhjBI_PIlDwcBvmFHw-RvADfwTw17yrQaGfGMNxJM_pSIHjsfzU0Uy2AMEYICGRdH2sKp5x7SemjgbYooy3Y2AZgjRFQAiyLQ6kskWB9NtR9BPexGlOIhb6IvQokJvlLYlCj1IuKJBtsdIZ1okfLkNqfJl-7UonEQCp4jQjEQVSmdzBmO9yyoDsi7plE8z3JQdSZ_qWRFKJgEkKZF1yEvFAep5J40DW_3ASLQSnHhNIl2m-jUuTORhI4CCugGTpkkSkSRdlXaaJfnX--uz3o3fsVZPtUT0X3xuu82JXJWbJ4lvSmvEePUfFWtGYBSpmSnimxjEvP6S5JpEQE6-rMs1H8Sxno1G1nvYEjlePy58hHC5r3czVhb60IL4ERcd1IXUD6vvBKKhEOBdUkoMK7BqrYBxUTC_C579WNWedDC2mEmPMJ6w7_ovP6uWBEohBcXwc7GZvnlftr9mP2KMW1pNjWFO-TRUTc4p5gUXw-VOKPZ_g5KzLAgoCXRZQkPx7l01yHH0GxAREQMcBgSAhe2Te7L7lc6uIz8eKmHJV_CgipDenWdiaFz42T_rf2ceUnIXxbCcUeuNOqC_thnQn6Xy2CxkI3DVDBhxboECBoO3-FdhR8MfZTnpU0i7bMaq4yUFdtjv744iHIR1nO8YFpX6f8FzKBQ-7tMeF6_Nx0uOhLy3v9Sa1-RF_Z4V5Lz0VdAlRsTD0eJ8QpfS532fDUIow_LVkeOq_KsoYtf-ZZBgz7YVLsaKJiiX3fiEZnrDRN9nX812H69nNWfDx5oyFPnc5FSEWqawt95WvQoXOMr4LVeBLD8gS22EPSPKZkoi5pqod1uf10YWSx3jO8bnA1x1g8rm0vQQFom8Qz6OBpB6QtalfFJB0ue8qGaS-rC3FPeGxEEiKlY1yPSaV1IsAyOf61kIGQLbIy0MhhA9ka94YzBwj1uXc9z0g5cacEgRAmrzYkoj7QJqq7ssnz5eBMo9498wPJQ04kKYxtvKAS3NQsf9sJhRUYjTdNalpMhXDwLOLX2-ThXF-_cr6xG3umh8s-oqtgrUIJZfK94NETBd9mojrZFM0zZf7Yd3xqGVUv653-XgLY7QtYfHHqIZdV_oriRSGclqWGAYh2qD3OqsxZe3qptji4dSuuW-dWqW17hyES7WOs2xMl5vYMOCJVhbfm1-38d6clnzdxeb4pVivcb-NmKseVeUtS2_Wu9OTUZ12k6-m5zVDdnoYi_A5EXsc85SImBPBxuLpWeSciOfNiag5kWB2Fm9OBOtj-aSIPycyqWAmIsFzIuJJkXDWFgrqaVsYfcZ-MSMzu_4mqEdCV0BuU9zI2lVjYNcO7IJA18aZBgqC9h22GxL6tgWbDrCubasXmFQiYB3SVhCA_2VLSZgUBmD90G7xCGs4cYv2YLJRI2XeWYug_1rNiSSI9kzRjNCdMJqGEm0ylBnB4y2FI1pvKDNCdwJpGub-nWlpexTTnEKgLGVG9JOlzLuw5TSjUZTJPq0MtOlVe1FzGIpW2yNRHNGThjIjUqY2MCO631BmNFTbD4oAKdOcmRHM4rWLGPSU6V4HCpcW2p3Ps78NBA4wbhZh0vn1U4kApMK5ZdhSIVJ2J8URun3VNHSGE9s603yAUjYmzAhy3JBA11mYZhlt9dp1RopPKGpLfTPCpJmASRuA81lKdRRGq5Ewch1lFBhK_57Tm1BW6x4FG1iMMtlGmZR9XJvx0ffQxbWpJ8exwzlStjzEESbFIlJctZRCTEOZESlbRmI5OVAmOPB_O7swugjeUnzCabQWrdYiaCks3eKl2fn-_tZd7Zx9unhJgMQNnk6aDwOTU_vy-Oz8-ujkt-69jdTx-8vrs08X3WsbQaPXl-dvTs_fdK-tW0evcerr15_e9tMbezDNlXh3ZLXEbZRc_vGxh2mzBambe3NpsIwrs51azjen18dn5z2v_SQnvFg7NyQSgB2ucMUge_nh5Gyk7DOzTDjNRzTD-O70pOOzhx8Do831Rhc-CLxUl2MB_2nluVFejRR6f3r98c2768GXtgl5JLzHSn80GXfV9eXHN72Uyd1PSrnKrEtVLLUNny9pvmrP901Q4Xraa7W9vSwcaYLHeiQpsgKPdv_z9q33muJGWScF7noUFWrh0hHch9FlG7EXXcMZZI_G375-67MBjY3Qxsod9ZeN9vav97I9oxoAxcmRevt2AORo-E0Vl5s0mZje6LsehQO_AvvkF25L6_QfbRZT35WZ6Q-baqdHBkynUMMUP3HR-WfcJJvxzKu07C847f1mrwKbmVMIU0N0s354dOE6yLvi-wV-BlMOmL8XlTkmb1MN_DfPdF3jk0H1fh7qhjOongfBAHq-2bW3uY8AfkXR0JRsPWYb3cvdeq3_neUcFBst4erzrm6cXDe3RfXlXwGqwOaeR3HX36v_a9BwAD3uruZtMn_iWv4nVkcF4I9MP2_ifLVI88jpbnzt_Uva1MP9i7NOb3aVrt0J_tXD_wE"><img src="docs/readme/circuits/circuit-voltage-loop.jpg" width="100%" alt="Schematic: Voltage loop"></a><br><sub><b>Voltage loop.</b> An amplifier steers the linear regulator and holds 5 V while a 3 A load switches. <a href="https://app.bspicesim.com/#c=iXg9AZ1ZW1PcyA7-K64-L5BonL769kYgSWUrC1uBsFu1h0N5PD2ME4_t2J4BNsV_P6VuXwkmyfJAj2zpa0ktq6Xub2RZJyRiQPJ4q0lELousiW-0kxVFGTmb4tZpNtopdk25a5xNka1qRzmXBEgSN_qmqO5JRP4obnV1lMfZ_T-6IkBWuk6qtGzSIicRudhoJ96WWbpOdeUkxbaMK12PYW_TZmPoWjfOPs522onzlVM3WleWMUtzHVdOpW92WdwUlescOVkRr5xi7QjnyKlv0ybZ6NopciNarNeuczHMsErL2lkXlRM722Kr88ZwJcVW184yTr64zkV1HznJJs5vtJ0R0ZNdVSFzmjsfingFTlE52_iLdo5F6NTbOMt05RIgdbol0Teyakik9MIHUpdar0hEXUqpArL_iLgkYtTwog0aBba62RQrEpEbHaPj6qYorZQEso3vzhtdWsiHByBlXDU1if7-RlKUuSwrTYA09yWu236VECBlmiPH34ICC64AR86vroCUON2eRMr1Hh6gRfjExABQ75bJl2aEISkweQVm9HAUwEIcvfa5h8877DLNi11DIvL-NMqcN_jv3elJtHTOPl1ElXN08luEFjZpk-Fsx2fnPPQVJ0D01126R4hWke0ua1ICJC9WuiaRBLLL09bwlqXSNWnnrdCr3d9Drz0DfoV2tgJJXHYCCYm4XjA-8Mop77Kuko7ZmoTa6LuyIhExKxqG3AuYUuzFwf6AAztcMJfLQ9S5JtFICwUc5Bh7qrignDPm-pxNROYVF26oF2ye-0eqsxe7Kt6WB_sDarQ-XIwe4m-1sK-etuX5qfbDVNYrrw7YS31XHmzT_EBS2MZ3BwtJYXGwPxDWad7hK-rS4PDwqQk94KCAzbuPTVbcA3_MukqLle6Y05pETC-YBJKb70sNcj4Ez08xmiMAb35xgunSBL-0NOrFQeiqF-g4cfgSXdUtEnWZ8ZKQQA9fou5B8CLLW98u4mX9HSvlh4eHi_pr1RyMUBezqIufRz38H3-JnqSHhy-VXnjfLxsFAb9iO9MLD82ijD0TMPwnAoYCx3C5AhKXZVXckWgdZ7UGsiluSUT-rNKm0bmzroqtSfGruInrjdZN5OD3S51Lp9JrXek80eBQVyjn0llVRVnsGiduzEaTZHFdOyX-W-l9iow6j5eZRgbmes6l65wWCF9t48zJ0m3auORhnHPlkHPbAGoTrgqA-VeAI2d9Yk3abYRKH4iuqz5-93GVxrnx5krHGemneL9N82GOdLIxeB5iA47M7-dIDSjjg5ofGWUDRvtRtBi-tBuAH-B4NXwt1KV8bGkwZ2nQWhr82FIePGfqRxXMack4eKgl83AcaRnSkI4MVeEcAm8R-GMEFvhjBI_PIlDwcBvmFHw-RvADfwTw17yrQaGfGMNxJM_pSIHjsfzU0Uy2AMEYICGRdH2sKp5x7SemjgbYooy3Y2AZgjRFQAiyLQ6kskWB9NtR9BPexGlOIhb6IvQokJvlLYlCj1IuKJBtsdIZ1okfLkNqfJl-7UonEQCp4jQjEQVSmdzBmO9yyoDsi7plE8z3JQdSZ_qWRFKJgEkKZF1yEvFAep5J40DW_3ASLQSnHhNIl2m-jUuTORhI4CCugGTpkkSkSRdlXaaJfnX--uz3o3fsVZPtUT0X3xuu82JXJWbJ4lvSmvEePUfFWtGYBSpmSnimxjEvP6S5JpEQE6-rMs1H8Sxno1G1nvYEjlePy58hHC5r3czVhb60IL4ERcd1IXUD6vvBKKhEOBdUkoMK7BqrYBxUTC_C579WNWedDC2mEmPMJ6w7_ovP6uWBEohBcXwc7GZvnlftr9mP2KMW1pNjWFO-TRUTc4p5gUXw-VOKPZ_g5KzLAgoCXRZQkPx7l01yHH0GxAREQMcBgSAhe2Te7L7lc6uIz8eKmHJV_CgipDenWdiaFz42T_rf2ceUnIXxbCcUeuNOqC_thnQn6Xy2CxkI3DVDBhxboECBoO3-FdhR8MfZTnpU0i7bMaq4yUFdtjv744iHIR1nO8YFpX6f8FzKBQ-7tMeF6_Nx0uOhLy3v9Sa1-RF_Z4V5Lz0VdAlRsTD0eJ8QpfS532fDUIow_LVkeOq_KsoYtf-ZZBgz7YVLsaKJiiX3fiEZnrDRN9nX812H69nNWfDx5oyFPnc5FSEWqawt95WvQoXOMr4LVeBLD8gS22EPSPKZkoi5pqod1uf10YWSx3jO8bnA1x1g8rm0vQQFom8Qz6OBpB6QtalfFJB0ue8qGaS-rC3FPeGxEEiKlY1yPSaV1IsAyOf61kIGQLbIy0MhhA9ka94YzBwj1uXc9z0g5cacEgRAmrzYkoj7QJqq7ssnz5eBMo9498wPJQ04kKYxtvKAS3NQsf9sJhRUYjTdNalpMhXDwLOLX2-ThXF-_cr6xG3umh8s-oqtgrUIJZfK94NETBd9mojrZFM0zZf7Yd3xqGVUv653-XgLY7QtYfHHqIZdV_oriRSGclqWGAYh2qD3OqsxZe3qptji4dSuuW-dWqW17hyES7WOs2xMl5vYMOCJVhbfm1-38d6clnzdxeb4pVivcb-NmKseVeUtS2_Wu9OTUZ12k6-m5zVDdnoYi_A5EXsc85SImBPBxuLpWeSciOfNiag5kWB2Fm9OBOtj-aSIPycyqWAmIsFzIuJJkXDWFgrqaVsYfcZ-MSMzu_4mqEdCV0BuU9zI2lVjYNcO7IJA18aZBgqC9h22GxL6tgWbDrCubasXmFQiYB3SVhCA_2VLSZgUBmD90G7xCGs4cYv2YLJRI2XeWYug_1rNiSSI9kzRjNCdMJqGEm0ylBnB4y2FI1pvKDNCdwJpGub-nWlpexTTnEKgLGVG9JOlzLuw5TSjUZTJPq0MtOlVe1FzGIpW2yNRHNGThjIjUqY2MCO631BmNFTbD4oAKdOcmRHM4rWLGPSU6V4HCpcW2p3Ps78NBA4wbhZh0vn1U4kApMK5ZdhSIVJ2J8URun3VNHSGE9s603yAUjYmzAhy3JBA11mYZhlt9dp1RopPKGpLfTPCpJmASRuA81lKdRRGq5Ewch1lFBhK_57Tm1BW6x4FG1iMMtlGmZR9XJvx0ffQxbWpJ8exwzlStjzEESbFIlJctZRCTEOZESlbRmI5OVAmOPB_O7swugjeUnzCabQWrdYiaCks3eKl2fn-_tZd7Zx9unhJgMQNnk6aDwOTU_vy-Oz8-ujkt-69jdTx-8vrs08X3WsbQaPXl-dvTs_fdK-tW0evcerr15_e9tMbezDNlXh3ZLXEbZRc_vGxh2mzBambe3NpsIwrs51azjen18dn5z2v_SQnvFg7NyQSgB2ucMUge_nh5Gyk7DOzTDjNRzTD-O70pOOzhx8Do831Rhc-CLxUl2MB_2nluVFejRR6f3r98c2768GXtgl5JLzHSn80GXfV9eXHN72Uyd1PSrnKrEtVLLUNny9pvmrP901Q4Xraa7W9vSwcaYLHeiQpsgKPdv_z9q33muJGWScF7noUFWrh0hHch9FlG7EXXcMZZI_G375-67MBjY3Qxsod9ZeN9vav97I9oxoAxcmRevt2AORo-E0Vl5s0mZje6LsehQO_AvvkF25L6_QfbRZT35WZ6Q-baqdHBkynUMMUP3HR-WfcJJvxzKu07C847f1mrwKbmVMIU0N0s354dOE6yLvi-wV-BlMOmL8XlTkmb1MN_DfPdF3jk0H1fh7qhjOongfBAHq-2bW3uY8AfkXR0JRsPWYb3cvdeq3_neUcFBst4erzrm6cXDe3RfXlXwGqwOaeR3HX36v_a9BwAD3uruZtMn_iWv4nVkcF4I9MP2_ifLVI88jpbnzt_Uva1MP9i7NOb3aVrt0J_tXD_wE">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=GWvqze0723LbOLK_wsJ5sROIAUAABPnmOJfKVsaZysU7VbNeFyVBNhNJ1JCUncxUPmh_5nzTqW6AJGibyqVqX05NHtxsAWg0uoG-AfmLzJsFyTkl22JjSU5e1NUmuqnWbXFlo7aKFvu6tts2WpebsqVRsV1GRdRcV3UbLcp6sS9bQsmiaO1VVX8hOfm1urX1ybZYf_nT1oSSpW0Wdblry2pLcvK0aq-jdVXtmqhoo9uq_hRH_yzb64iz6H__E7XXNqr27W7fRtfVetlEKjr3HUTXvq6KZXRb7dfLqC0-2UjEKjqhUVNha89uVe2wvYmqG1vDbDw6QfahW7fAVbFeN7BMARO9v7bbkIeycSu1y3xEvGmLL40nGUcnq9bW2O7EEhBYrMvNvInmxeITTKKi86jcRsW82rcRV9GmiaP39Zc8amwbvYI_bRXxWMk0Oo9WVR0VTuxRtYpEdBITSppyQ_K_yLIlOYsZ_BOUNDtrl-6HhJKbt8X2ypJcU9K0Rd2SnNS2ad3g_bpoLVDY2Pa6WpKcXNkC9LQvFyRv672FUdUOqSlKNsXnd63dDbN9_UrJrqjbhuS__0VKoHC-qy2hpP2ygw10s1wQSnblFnr8njDKzQUFKMTFBSU7mPyG5CrWX79ST-EDTwYCzX6--NQGNCSjXF5QhBpgQnkGUPvfNfze0d6V22oPi351lq-j5_Dn5dmzfB69-fA-r6OTZ__IYb1t2a5httM370SWKkEosX_syxsg4RnZ7NdtSSjZVkvbkFxSst-WfuG-S20b4uetSc5Z9-9rzz2n4gLW6Qcsil03YEFyYWdcDH3luO-8qRddZ7ck4MZ-3tUkJ6iPLBPacKX4o6ObI0H58YzHQh4Dzw3JAy4UFVSGtMeMJ0wIzuNU8NGQacaTOLMzPt37W6zzR_u62OyObo4Ycn08C36EbzVzTQ-v5fBUN8NUTipPjvhj-3l3tCm3R5LRTfH5aCYZnR3dHCVOaPr4CYuZOT5-aEJNBVWUT4uPjzSuaRp2XZbV0nady4bk3M64pGTrjtgwLqXm8BTBHIbqaeWYsWrMD6lGPTrKYvUIBJccPwZRdUpiMUcpJZKy48fAuzGP1lsv21kxb-51ZeL4-HjW_FG3RwHV2STV2fdTPf63eAySZMfHj5Wd6ftqYzShP7J2bmcalsU4P7BhxHdsGEYFbJcLSordrq4-k3xVrBtLyXV1S3Lyz7psW7uNVuBqwVssi7Zorq1t8wjOL4vOo9qubG23C0sjFifgOJZ1tQO_UbRREp1Ei3XRNNEO_iztTQkd7baYry36pViDPztDn1hvirXzIzH5GtpcOdhcv4G8wVWG8vSCAhS8N6yLzgnIlBLb1P3-vSnqstiiNJe2WJN-ilebcjvMUY4cg9ZAmwLkaT9HiUS5GNh8yxkfaPhD4WkY6RyAMQAvhtPCYibClZqplWZ-pdm3VyrMoaW-VWaKSy5oKi7o71wDDLjMWMaChapsioLwFMRdCtykIQUtJikwapACo0aHFFKTBgR-mxR1SrWCNXCAwXjBAgZOw_FjQXPpCZiQwILkMk7tLD0k2mdcnAxke3PaBRiapgwCDAHwIrCzIhYsycBGcG9tVaoyJSmp4bjGmTKp1JTMIRrRlCw-MpLzGI0KJZtqadcQsZ68V_IUYtyPFTR3BBcfd86UM0rsFdDTzEimKVnh9lGUlEDZbSTAPq0cJnSieUZJCRtLxZpLJe3MUPKxuXUkDSUb6CuyJElSSjbYgjS3oPVYiDTVlOyuMTAzlLTbakNykVLSusXh7tWpNAp_Et1vaSaZEZS0La5VGCHtLKXk5iNOmDCZSko-tyX6eMVFRsm6nENYtlnMUPjNEyeTuP0MUdq6nL-r9vUC90xxS7zoXoHqlnxpVkkmhVRpahZJ1_i63FqS85HWm8V11bafvowU__Sw4qVXvPxb8f-fFP-Bq-DEV7tiE5oSmVEFtgygdOmASlwaoJSHgy2_KsotyXmWJplmlFzNb0meacZEEuj6_evzjKH1LP_wAlOJoaQuyjXJGSU1Rgucp7FgnJKbqpN1wtNUQgq2trcklyoxXDJKVjtBcmGk1hi4UbL6U5B8lgimeQL4rtxuih3GCpxKKmhy0cm7LWe7Zlcu7JN3T9_8cvKSP2nXN8BeDO2H5c6SlWIFN6rgKtGY1QRyT5KR4NWu3AYeTE76H-UlrROAF3cTnsEBnDe2ncoEU-mIADRhJshiw9LUBG4kyabciBRUa6djrUM3wu0sO-yf1dTqZOZoqiSk-cDqTn8Tk3xpqiGaUQzgXffG-UHWfpt025o5slqGZDFhGzOWTDGmjaOQiocYOxzSyEmRZYxKEFnGqGL3RTaKatgBIrghAJoRkYzfWd5kpJoax0hqQkYwQU2-tSOknozYmF8ffIwXKNN7K-RKThPSrvwBH0Lck1QQo0o2bfE44zTJkAynCcariibGxa2JdlCyuzZPaiZZZ_M4UwItUWfz3vx6IrKMhTaPi4SxtDd7MRMJuAFn_EQSpyI0fSIDjwF9L69LZyXhe11hu9TKdGZR8SzTojeLUqYi7W1iJpMs-zGTeJY-qXYFcP89JrHgVmfzZMkWqpBC_4BJ_MDV04N-yHg_ZLwfMt4PGe-HzN9-6If90KmcPO1S0gwlbgAGp13EUEljh7OIZDqWBIJwrGCCdBRLGihISDvjGkNJHjMBoaOPtZQLIjPjg0gRaxckDkHkO8l1EEQyhjW_IEbkoLY-RmSJFjAXxogizkym7IwnPi5MFM8SF8P5eixnInFBHI9FKkSnvE25qKtFsZtx8WR3fYkL_g69GSuZtQu5NCs716kZ600ZMRJxbRdtuSptHWqPTVYVJE3BiAG8nwIettU6OeAi8RRqCXDawL7V6hAJ40mYQwHAW51O5sfMbU2A-jCNSbeTKsdHmt3hw4gRiVcHoixjHA0zOiIuyuLZQONZmKrfS60kTVNXtE_T_1Zq9XdmdS-z-o7EStilYnOll0uVCGnljyVWb3-bPEcidToXSahzt4GDMEWEpbSmCHeeoAIIAMxcnC98aCaEg4mP_4VxMLkbskCMAI5RMo3eavBvTt_zDjM6iFLQEy42l5viM8lNsM9enZ0IyU74SIJyvizEUhs1X_F5lmoy4e9O0yfd-Pj1q6cP6qX3npwKyqiimiZ4zxJo4boZ5H9e29VkfsRpgnLiENKNTi5TgwZeV8UyINHclu3iOowVuXa3ZPAhGH74Iid-ZANpuJHFIGK18sHFtvNqNf7GwyD8Gm8Vh5l3t-tRkVO6Szn4EMlwG1eVW7wy-51RYAaCyv4j-OKUxYlW6IXhB30X55S7z6T_YLwbLw3FrXSv9Pvy7Flg5662y_HV5BCSj4aIqSHu5vGhIcnUEGWmZpFTQ7SeGqKmhmSTs-ipIYIFXmY0JJ0aMkrdR0PMgSFD3jkakk2uhVHNHhzC2YH1y4kxk_oHV_3wavjkBhi51fGYyR0wOtDjMZNbwBnLB8dM7gF_4B8cNLkLuGDBzcd4UDo9KDzjX-Gi67YEd-L3O6fKG33cyrS768FbFpr5NsFoKmh_twE3E1QMoZjmdFS8oG4r-aIDhb_CY4KOagnU7SBfFaDwV_hkXkp6J7lHHNsxLqXwV3aBHHV7hLpnDDTxDxEQ0u5ZAt5CUSM8BhBWjBhCqn0bQmAQMYS0e8SAd259G96K9VTwfgtWxf0aAVMeU4j5cQgplh2kLzsAzjucD7gvG_C0H4zvK2ji2_BVBVWJwxAChmUHhKAsxBAChmJFCBje9yCkqGqvZIFY6jdA2rfh9diAwbag2iHafSNBADS8jaKjq6V-4sQ4bqlKPZYC5u6KANLRzRHotsckYl7THgM-8MoBqUhPxWFpV4XG-aAGgBVTqpTblQipDKuotCuH4p3eMAPrMOYx5AzrkwjpqAJKR7VLmM9hqsPgvOAIHNdhnI7qlX1PPcIc1z0VqLrDTsazgrA_WQjvnMj-WLka2HhPCoG4r2nBB71T43J40uEJUEcUIWKmq4MNGG49-Ov5kMiVZB5jo57Iv_T8S91jWMcBsljNQYiY8ZjBKYUvF4geQ4hYX0oYMKgRUaVdpQghYsZJ3Zgew9oGYEgT4agtxbbUt6V9T8yDQWHG2zIjaFehwsy7b8M0FzaWSzYhcR0wNWqDRJR2KSVmhf1-RzhIyR3lMIfoj7mziF164K0Xc0kCQhqmDIam3CcI3GMJ69KFAeMdJrpUA7jGhAMrAbgG0Ue_FOPT1MenHZ71QTEFP-jjV9bhzi-ui7ldu0df_onkmw_vHxNKipbkzvziExPfePrm3eXJs3907c4qhu3nl28-vO-anX0Kms_fPT9797xrdsctaIapL59-eNFPj7s76PDq7ORSsF_ehpM4wXy7kxlNdXp6-fb5i7DZ3GkerwOaISKA959OWhbSn_Nf3_bL8f6TNO0XfHs3L1zlyPV8fnZ5-uZd39e5oVFfyEtakkPBCyv8w9jz18_eBEI7MMuoJ7qKiY4vz551_dyN4tDRRUPIixgGPFbn4QD1MPMCmVcBQ6_OLt8-f3k56NTV9O8MvoHCeTCZiNXleaAgF908OCwOZgPVh2p1Z21CBI-TOOnX5PP4-_RHihhLzfyo1Mz3Si2Yx0dsD88DO7Ku5tYd4E_ldukfCOKxhhPlXur6B8GBDsBakEW1ruBt2P-8eKGfMkg_mkUFETEDVjy58j45_1KYuLeywzOmnp548fRFygd6PKAXsnfuHyoXm93alVo7Yblb74Fi8uxEvXgxUBQTFF_ji-KH6JkRvedMqvRpSO-Ckqu62F2Xi5E0W4tVK2fuKGwR_OUnn5I35Z8W9W0_79ZYFIJHycFaxtOpYTp8Qk7hxdsWX4v7Tz8Fvu6-97jc9-Hd4-o_76ginCxJ3AHw00HFraij2l7Bm-qqHsbHyf2Nc4CmHGj-UtX4fs87Efqv7do2-NJ8eFTez8PibIJqaqgZiL673m9blPYdAj_CKGcGfW1H1O_z-X61sj-3dEFVNtA7WX7cN220tS38p4CfImgY1YEsHzo5P0dUD0RPq82uqG0TOT8d3cJ_TcCn_7aNbor13n6HegzkpOFGunsgf4pNwx5gM_xfC8hr79W_xaS7ausIwtm5Lq-ubQ3_FwGotrfVv7Y90010W26b-LvocsaDzdkW2-Ws3OZR9xDfPYst22Z4Fhutyqt9be_Qv_j6fw"><img src="docs/readme/circuits/circuit-current-limit.jpg" width="100%" alt="Schematic: Voltage to current limit"></a><br><sub><b>Voltage to current limit.</b> The current loop takes over at the limit, through a short circuit and back. <a href="https://app.bspicesim.com/#c=GWvqze0723LbOLK_wsJ5sROIAUAABPnmOJfKVsaZysU7VbNeFyVBNhNJ1JCUncxUPmh_5nzTqW6AJGibyqVqX05NHtxsAWg0uoG-AfmLzJsFyTkl22JjSU5e1NUmuqnWbXFlo7aKFvu6tts2WpebsqVRsV1GRdRcV3UbLcp6sS9bQsmiaO1VVX8hOfm1urX1ybZYf_nT1oSSpW0Wdblry2pLcvK0aq-jdVXtmqhoo9uq_hRH_yzb64iz6H__E7XXNqr27W7fRtfVetlEKjr3HUTXvq6KZXRb7dfLqC0-2UjEKjqhUVNha89uVe2wvYmqG1vDbDw6QfahW7fAVbFeN7BMARO9v7bbkIeycSu1y3xEvGmLL40nGUcnq9bW2O7EEhBYrMvNvInmxeITTKKi86jcRsW82rcRV9GmiaP39Zc8amwbvYI_bRXxWMk0Oo9WVR0VTuxRtYpEdBITSppyQ_K_yLIlOYsZ_BOUNDtrl-6HhJKbt8X2ypJcU9K0Rd2SnNS2ad3g_bpoLVDY2Pa6WpKcXNkC9LQvFyRv672FUdUOqSlKNsXnd63dDbN9_UrJrqjbhuS__0VKoHC-qy2hpP2ygw10s1wQSnblFnr8njDKzQUFKMTFBSU7mPyG5CrWX79ST-EDTwYCzX6--NQGNCSjXF5QhBpgQnkGUPvfNfze0d6V22oPi351lq-j5_Dn5dmzfB69-fA-r6OTZ__IYb1t2a5httM370SWKkEosX_syxsg4RnZ7NdtSSjZVkvbkFxSst-WfuG-S20b4uetSc5Z9-9rzz2n4gLW6Qcsil03YEFyYWdcDH3luO-8qRddZ7ck4MZ-3tUkJ6iPLBPacKX4o6ObI0H58YzHQh4Dzw3JAy4UFVSGtMeMJ0wIzuNU8NGQacaTOLMzPt37W6zzR_u62OyObo4Ycn08C36EbzVzTQ-v5fBUN8NUTipPjvhj-3l3tCm3R5LRTfH5aCYZnR3dHCVOaPr4CYuZOT5-aEJNBVWUT4uPjzSuaRp2XZbV0nady4bk3M64pGTrjtgwLqXm8BTBHIbqaeWYsWrMD6lGPTrKYvUIBJccPwZRdUpiMUcpJZKy48fAuzGP1lsv21kxb-51ZeL4-HjW_FG3RwHV2STV2fdTPf63eAySZMfHj5Wd6ftqYzShP7J2bmcalsU4P7BhxHdsGEYFbJcLSordrq4-k3xVrBtLyXV1S3Lyz7psW7uNVuBqwVssi7Zorq1t8wjOL4vOo9qubG23C0sjFifgOJZ1tQO_UbRREp1Ei3XRNNEO_iztTQkd7baYry36pViDPztDn1hvirXzIzH5GtpcOdhcv4G8wVWG8vSCAhS8N6yLzgnIlBLb1P3-vSnqstiiNJe2WJN-ilebcjvMUY4cg9ZAmwLkaT9HiUS5GNh8yxkfaPhD4WkY6RyAMQAvhtPCYibClZqplWZ-pdm3VyrMoaW-VWaKSy5oKi7o71wDDLjMWMaChapsioLwFMRdCtykIQUtJikwapACo0aHFFKTBgR-mxR1SrWCNXCAwXjBAgZOw_FjQXPpCZiQwILkMk7tLD0k2mdcnAxke3PaBRiapgwCDAHwIrCzIhYsycBGcG9tVaoyJSmp4bjGmTKp1JTMIRrRlCw-MpLzGI0KJZtqadcQsZ68V_IUYtyPFTR3BBcfd86UM0rsFdDTzEimKVnh9lGUlEDZbSTAPq0cJnSieUZJCRtLxZpLJe3MUPKxuXUkDSUb6CuyJElSSjbYgjS3oPVYiDTVlOyuMTAzlLTbakNykVLSusXh7tWpNAp_Et1vaSaZEZS0La5VGCHtLKXk5iNOmDCZSko-tyX6eMVFRsm6nENYtlnMUPjNEyeTuP0MUdq6nL-r9vUC90xxS7zoXoHqlnxpVkkmhVRpahZJ1_i63FqS85HWm8V11bafvowU__Sw4qVXvPxb8f-fFP-Bq-DEV7tiE5oSmVEFtgygdOmASlwaoJSHgy2_KsotyXmWJplmlFzNb0meacZEEuj6_evzjKH1LP_wAlOJoaQuyjXJGSU1Rgucp7FgnJKbqpN1wtNUQgq2trcklyoxXDJKVjtBcmGk1hi4UbL6U5B8lgimeQL4rtxuih3GCpxKKmhy0cm7LWe7Zlcu7JN3T9_8cvKSP2nXN8BeDO2H5c6SlWIFN6rgKtGY1QRyT5KR4NWu3AYeTE76H-UlrROAF3cTnsEBnDe2ncoEU-mIADRhJshiw9LUBG4kyabciBRUa6djrUM3wu0sO-yf1dTqZOZoqiSk-cDqTn8Tk3xpqiGaUQzgXffG-UHWfpt025o5slqGZDFhGzOWTDGmjaOQiocYOxzSyEmRZYxKEFnGqGL3RTaKatgBIrghAJoRkYzfWd5kpJoax0hqQkYwQU2-tSOknozYmF8ffIwXKNN7K-RKThPSrvwBH0Lck1QQo0o2bfE44zTJkAynCcariibGxa2JdlCyuzZPaiZZZ_M4UwItUWfz3vx6IrKMhTaPi4SxtDd7MRMJuAFn_EQSpyI0fSIDjwF9L69LZyXhe11hu9TKdGZR8SzTojeLUqYi7W1iJpMs-zGTeJY-qXYFcP89JrHgVmfzZMkWqpBC_4BJ_MDV04N-yHg_ZLwfMt4PGe-HzN9-6If90KmcPO1S0gwlbgAGp13EUEljh7OIZDqWBIJwrGCCdBRLGihISDvjGkNJHjMBoaOPtZQLIjPjg0gRaxckDkHkO8l1EEQyhjW_IEbkoLY-RmSJFjAXxogizkym7IwnPi5MFM8SF8P5eixnInFBHI9FKkSnvE25qKtFsZtx8WR3fYkL_g69GSuZtQu5NCs716kZ600ZMRJxbRdtuSptHWqPTVYVJE3BiAG8nwIettU6OeAi8RRqCXDawL7V6hAJ40mYQwHAW51O5sfMbU2A-jCNSbeTKsdHmt3hw4gRiVcHoixjHA0zOiIuyuLZQONZmKrfS60kTVNXtE_T_1Zq9XdmdS-z-o7EStilYnOll0uVCGnljyVWb3-bPEcidToXSahzt4GDMEWEpbSmCHeeoAIIAMxcnC98aCaEg4mP_4VxMLkbskCMAI5RMo3eavBvTt_zDjM6iFLQEy42l5viM8lNsM9enZ0IyU74SIJyvizEUhs1X_F5lmoy4e9O0yfd-Pj1q6cP6qX3npwKyqiimiZ4zxJo4boZ5H9e29VkfsRpgnLiENKNTi5TgwZeV8UyINHclu3iOowVuXa3ZPAhGH74Iid-ZANpuJHFIGK18sHFtvNqNf7GwyD8Gm8Vh5l3t-tRkVO6Szn4EMlwG1eVW7wy-51RYAaCyv4j-OKUxYlW6IXhB30X55S7z6T_YLwbLw3FrXSv9Pvy7Flg5662y_HV5BCSj4aIqSHu5vGhIcnUEGWmZpFTQ7SeGqKmhmSTs-ipIYIFXmY0JJ0aMkrdR0PMgSFD3jkakk2uhVHNHhzC2YH1y4kxk_oHV_3wavjkBhi51fGYyR0wOtDjMZNbwBnLB8dM7gF_4B8cNLkLuGDBzcd4UDo9KDzjX-Gi67YEd-L3O6fKG33cyrS768FbFpr5NsFoKmh_twE3E1QMoZjmdFS8oG4r-aIDhb_CY4KOagnU7SBfFaDwV_hkXkp6J7lHHNsxLqXwV3aBHHV7hLpnDDTxDxEQ0u5ZAt5CUSM8BhBWjBhCqn0bQmAQMYS0e8SAd259G96K9VTwfgtWxf0aAVMeU4j5cQgplh2kLzsAzjucD7gvG_C0H4zvK2ji2_BVBVWJwxAChmUHhKAsxBAChmJFCBje9yCkqGqvZIFY6jdA2rfh9diAwbag2iHafSNBADS8jaKjq6V-4sQ4bqlKPZYC5u6KANLRzRHotsckYl7THgM-8MoBqUhPxWFpV4XG-aAGgBVTqpTblQipDKuotCuH4p3eMAPrMOYx5AzrkwjpqAJKR7VLmM9hqsPgvOAIHNdhnI7qlX1PPcIc1z0VqLrDTsazgrA_WQjvnMj-WLka2HhPCoG4r2nBB71T43J40uEJUEcUIWKmq4MNGG49-Ov5kMiVZB5jo57Iv_T8S91jWMcBsljNQYiY8ZjBKYUvF4geQ4hYX0oYMKgRUaVdpQghYsZJ3Zgew9oGYEgT4agtxbbUt6V9T8yDQWHG2zIjaFehwsy7b8M0FzaWSzYhcR0wNWqDRJR2KSVmhf1-RzhIyR3lMIfoj7mziF164K0Xc0kCQhqmDIam3CcI3GMJ69KFAeMdJrpUA7jGhAMrAbgG0Ue_FOPT1MenHZ71QTEFP-jjV9bhzi-ui7ldu0df_onkmw_vHxNKipbkzvziExPfePrm3eXJs3907c4qhu3nl28-vO-anX0Kms_fPT9797xrdsctaIapL59-eNFPj7s76PDq7ORSsF_ehpM4wXy7kxlNdXp6-fb5i7DZ3GkerwOaISKA959OWhbSn_Nf3_bL8f6TNO0XfHs3L1zlyPV8fnZ5-uZd39e5oVFfyEtakkPBCyv8w9jz18_eBEI7MMuoJ7qKiY4vz551_dyN4tDRRUPIixgGPFbn4QD1MPMCmVcBQ6_OLt8-f3k56NTV9O8MvoHCeTCZiNXleaAgF908OCwOZgPVh2p1Z21CBI-TOOnX5PP4-_RHihhLzfyo1Mz3Si2Yx0dsD88DO7Ku5tYd4E_ldukfCOKxhhPlXur6B8GBDsBakEW1ruBt2P-8eKGfMkg_mkUFETEDVjy58j45_1KYuLeywzOmnp548fRFygd6PKAXsnfuHyoXm93alVo7Yblb74Fi8uxEvXgxUBQTFF_ji-KH6JkRvedMqvRpSO-Ckqu62F2Xi5E0W4tVK2fuKGwR_OUnn5I35Z8W9W0_79ZYFIJHycFaxtOpYTp8Qk7hxdsWX4v7Tz8Fvu6-97jc9-Hd4-o_76ginCxJ3AHw00HFraij2l7Bm-qqHsbHyf2Nc4CmHGj-UtX4fs87Efqv7do2-NJ8eFTez8PibIJqaqgZiL673m9blPYdAj_CKGcGfW1H1O_z-X61sj-3dEFVNtA7WX7cN220tS38p4CfImgY1YEsHzo5P0dUD0RPq82uqG0TOT8d3cJ_TcCn_7aNbor13n6HegzkpOFGunsgf4pNwx5gM_xfC8hr79W_xaS7ausIwtm5Lq-ubQ3_FwGotrfVv7Y90010W26b-LvocsaDzdkW2-Ws3OZR9xDfPYst22Z4Fhutyqt9be_Qv_j6fw">Open and run</a></sub></td>
</tr>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=LQ50Y-0ZXW_bOPKvELzHZVSSIqmPt6S9Fgdk2-0mzR1QBAvaom01sqSKtN20yA_qn-lvWgwpWVIa73UPdw8HbF6YETnfM5zh-Ate2CXOGcG13hqc4-tNZwyym13tLCprWxYGuY1B-6Zyem1Q1TQtJnipnVk33T3O8S_NwXTnta7uP5sOE1wYu-zK1pVN_T09ZE1XGou2RttdF0hXjS7Qctd1pnY54hRtv30liKNvX5GuC8QpRd--Ruj60CDX6dqW1jWdRYv7VlsbKOhubTrU1Maiw8bUI9mDvjMW7doIXW8Manau3bmjLqVFTt-ZGumVM11PybogLUG26ek0LarKlQu8OrPeVdo1HVrcI_NJL111jw4b7fxur2jRNa0X3o1crdP3Fq0q7SJ03d3nSNeN25gO2cqYdjAAQRpVTQ3qgOxnu5agpkMVGNlTW2tnUNGVe-MZHLRbbvyG57lstgYt9PIuwgS3unMW5--_4LLAOb4sa6O7K1AdE-zuW_D3frm3cLSs4eR7xgnjt8SvClZKWNyv8vaW4BbnX_BalzXORZQqRvB-CwCFf_QnnDMZSfXwQHqmr16_YCO3dV08YqYGoiPKr4xOUDozlY_38nEF6yBPh3MaUT4jwU-RiFUgIegjEnP8-BS-7EWQj0XglI4U3rJkJFBvmykF4AzGjVPCMljVxA5YgzJCErzY41wogpfrwluWR8ycZQEGkzNzxjiAFudxJGXY_NAApDxw1-I8ppTgLdDkBANWxAjuFt5ilKUEd0X4n0pOcLeGEwnBzuGceyL7AqSHK2L_AU6mBO9d449Jgjs7wa70dlHo8EESXFqcyygxZ4wRvG0KU-EcX1z-Qpl6TcXlc_xA8F53pa4dznELIY6nLkhOujAlnAUDcjlzAZ-44AWXI4GibAoz9YEAVOJXdiQBJpeqtyKLMhZkX35og7kpwWYN-imaCqoIXi0BAl0B1RvCa363ChBXsWJZMAWPOI0HkqXtwDiKCSnMWUrwB3sIPNLBXVkcxwnBW7_jmdR-TWQmBcF1ByJyniSK4HbT9r4JDslkmkDsuLrZ4pyDQ4-eokIlIpX-Ex--JZmgKQ9-ZxHjKRfmLBl8zmMqEkHwJ1dCdGWS8Wzi0vNrKXAP_wNMz00h6UKqopAxFwY2q3KBc2y3yzPvCvvMY0XukwubV82uW3pX68M8MOxy0zh3d48nyZWeTC6pQnJJEZJL8r-S66nkSk_ebyIklxSPkkskdJZd6nR2KRqyC9a_suv_LLteaWd-LotJj9DuKmse3b99AYvp0b17FtoAjvOM4K60ZlCfMoJXuqqmcGu6sgnZwaFprPR92E4JPpSF2wRIPMzkumwOfyAXhGyf-_99udRMrnSU6930NlrqdpoHfa-hZhV-eQyVhGBj--4lnTVN_FTTNCM1olxBE3kqpZO-ZUlmdyFEuFLTnH71-kV8im_ydLN2Dl3qiFOudvVygpX2rU46a7YOeg-H7ced7gC5MntTWZzjVddsKSZ41ZmPOJd07q5H3oI8b31iwr_FznlHxXOnxfNgDxynCotTCgfRv1P4YtdZd1rhrG-cM_6_VFiO-rJ58sh_p688pW92ohsX8mSlUESwUGIFm4WVT6ZJYD3_lziVIlKROAlE4mSaInEUm7NsIoikpwQRIggC66xksYzRRwGuTuk_Q55mtzwfUZpWb6fS8yxw5hmJodvgMRE0vE_iNKyCP3o3sSyJM0UJLj8O5T2G0qLLyl9UXbODMsGSiIPL981QWmKWJIITvF4ccJ4pSnlMCbaVOeBcyDhlghK8ajnOeSqU8l4gePWZ4_ws5lSx0K70deX68iajis8qC41XkmqWSs1krCQ_VhZXnrW2LZfm2dXFm5_PX7FnrtoDegT735cYb6GtbnH-nhJGBOEkvp2FpmzLehaYySnHzGw4DczsD94H3huxgPW7wJzEZZydisuYklj0nhTTuGSPovJkenDRU6BTChMpbqGiAA5c64RJokLw-P_DixsAeC6KsJMSxkganuSwkOP7HK4bwtL-9Q6cj0gB4r0-_isZ4tRjAF7Mj9DwxvZfSdzv8UBFHa3CuGfCh-gnMetzAHKCDDnp7ej3AM-vx5N-JcFL3ls9TTVCfQH1X0msJg9nkIzT_hVIyfRN6LmPL0Qy6Ve4JMPTz3cvR_38SqBzGKAMDOUl86MCIvg4OFAeUgGKk_EkH06qIyRpjye8XdL-rko93gwKd6CHBCPhWiXvPb6nokZoGEJ4WSSfvHlAB28Xv5JpO89IaMj75p5M-iUuydC0--7paAk_5iAyHYceykMqQHFCVC-1LwcABanTAU8dIdVL7dcjXg-p416g6an4r2Tav3CS9vb0KzkW2kovfE19_2WYZb55d_0TJlg7nAcBbiFt-82byxdvhk32ePP5zW9v3l0ft30iQbq2XbMwgYdnB0xmM0VM8F1Zw8WwH7B7pbFdNnBJUIKXTdV0OMd_e_lSXVDqb8GB3IVZNf1cNMwSn6DYp_lTFOMX5_LlyxnFKyAzjBdHamU_IBwHbj05NiHHX168TBj2qvsXpLeuAaTLF29-u_r70UZwM4FI7r4CAy40jILhjR0J4Q3rkX6SNwNCXyG_x5Dj8ZsJA59nT52nUUpZKkHGdafbTbkMDur1dMa_gQINchbfkvDph0fdtvxscM4JNp_ayhdw1-0MCPk0BzZy-CcMZ_Pvh8DaIYlu0GFTVnOWi8feR9tmD0Pt0m2OQ-3oKBQ7KYUYhQhjX-Dsw7PHhD75qTh8ghrnU3Izq_kR96EZZvH2ULrlxhfB_4iNjNTI6NzPxXOkqwo5YBoh_9jIEcSrZw1j3gj5jnz4WjW1GQ1Eo-wEt4ROlbpodFegXV3AkN34_v7PK5DQuQL-SeadTaMYbc9J_2uEdohRgH9MTBWl2exPjiysqYsQThQo_gBBpUg8idCbp2L9zygN9PhU62uv4yTkxx9XjhfajwgZR9lIFJwdMsEnwVMRfZqaICKdeMXpujgr63xGBmmLNFo2teuaqjIFsr6bJZOfWyyc8RMHS9BblvgIfMvSMTlX5XrXGYualQcnwzhUaKftxhg3kxeus3ILXWHhcC79SMi2xvRDQy4J3v-q6zX4REKzWBeNn1ZR4THhhygD6NY17fB9qz9dOdNOZxpb4zYw08Brozv88PDwOw"><img src="docs/readme/circuits/circuit-three-shunts.jpg" width="100%" alt="Schematic: Shunts in the voltage loop"></a><br><sub><b>Shunts in the voltage loop.</b> The output is taken after the shunts, so the loop makes up what they drop. <a href="https://app.bspicesim.com/#c=LQ50Y-0ZXW_bOPKvELzHZVSSIqmPt6S9Fgdk2-0mzR1QBAvaom01sqSKtN20yA_qn-lvWgwpWVIa73UPdw8HbF6YETnfM5zh-Ate2CXOGcG13hqc4-tNZwyym13tLCprWxYGuY1B-6Zyem1Q1TQtJnipnVk33T3O8S_NwXTnta7uP5sOE1wYu-zK1pVN_T09ZE1XGou2RttdF0hXjS7Qctd1pnY54hRtv30liKNvX5GuC8QpRd--Ruj60CDX6dqW1jWdRYv7VlsbKOhubTrU1Maiw8bUI9mDvjMW7doIXW8Manau3bmjLqVFTt-ZGumVM11PybogLUG26ek0LarKlQu8OrPeVdo1HVrcI_NJL111jw4b7fxur2jRNa0X3o1crdP3Fq0q7SJ03d3nSNeN25gO2cqYdjAAQRpVTQ3qgOxnu5agpkMVGNlTW2tnUNGVe-MZHLRbbvyG57lstgYt9PIuwgS3unMW5--_4LLAOb4sa6O7K1AdE-zuW_D3frm3cLSs4eR7xgnjt8SvClZKWNyv8vaW4BbnX_BalzXORZQqRvB-CwCFf_QnnDMZSfXwQHqmr16_YCO3dV08YqYGoiPKr4xOUDozlY_38nEF6yBPh3MaUT4jwU-RiFUgIegjEnP8-BS-7EWQj0XglI4U3rJkJFBvmykF4AzGjVPCMljVxA5YgzJCErzY41wogpfrwluWR8ycZQEGkzNzxjiAFudxJGXY_NAApDxw1-I8ppTgLdDkBANWxAjuFt5ilKUEd0X4n0pOcLeGEwnBzuGceyL7AqSHK2L_AU6mBO9d449Jgjs7wa70dlHo8EESXFqcyygxZ4wRvG0KU-EcX1z-Qpl6TcXlc_xA8F53pa4dznELIY6nLkhOujAlnAUDcjlzAZ-44AWXI4GibAoz9YEAVOJXdiQBJpeqtyKLMhZkX35og7kpwWYN-imaCqoIXi0BAl0B1RvCa363ChBXsWJZMAWPOI0HkqXtwDiKCSnMWUrwB3sIPNLBXVkcxwnBW7_jmdR-TWQmBcF1ByJyniSK4HbT9r4JDslkmkDsuLrZ4pyDQ4-eokIlIpX-Ex--JZmgKQ9-ZxHjKRfmLBl8zmMqEkHwJ1dCdGWS8Wzi0vNrKXAP_wNMz00h6UKqopAxFwY2q3KBc2y3yzPvCvvMY0XukwubV82uW3pX68M8MOxy0zh3d48nyZWeTC6pQnJJEZJL8r-S66nkSk_ebyIklxSPkkskdJZd6nR2KRqyC9a_suv_LLteaWd-LotJj9DuKmse3b99AYvp0b17FtoAjvOM4K60ZlCfMoJXuqqmcGu6sgnZwaFprPR92E4JPpSF2wRIPMzkumwOfyAXhGyf-_99udRMrnSU6930NlrqdpoHfa-hZhV-eQyVhGBj--4lnTVN_FTTNCM1olxBE3kqpZO-ZUlmdyFEuFLTnH71-kV8im_ydLN2Dl3qiFOudvVygpX2rU46a7YOeg-H7ced7gC5MntTWZzjVddsKSZ41ZmPOJd07q5H3oI8b31iwr_FznlHxXOnxfNgDxynCotTCgfRv1P4YtdZd1rhrG-cM_6_VFiO-rJ58sh_p688pW92ohsX8mSlUESwUGIFm4WVT6ZJYD3_lziVIlKROAlE4mSaInEUm7NsIoikpwQRIggC66xksYzRRwGuTuk_Q55mtzwfUZpWb6fS8yxw5hmJodvgMRE0vE_iNKyCP3o3sSyJM0UJLj8O5T2G0qLLyl9UXbODMsGSiIPL981QWmKWJIITvF4ccJ4pSnlMCbaVOeBcyDhlghK8ajnOeSqU8l4gePWZ4_ws5lSx0K70deX68iajis8qC41XkmqWSs1krCQ_VhZXnrW2LZfm2dXFm5_PX7FnrtoDegT735cYb6GtbnH-nhJGBOEkvp2FpmzLehaYySnHzGw4DczsD94H3huxgPW7wJzEZZydisuYklj0nhTTuGSPovJkenDRU6BTChMpbqGiAA5c64RJokLw-P_DixsAeC6KsJMSxkganuSwkOP7HK4bwtL-9Q6cj0gB4r0-_isZ4tRjAF7Mj9DwxvZfSdzv8UBFHa3CuGfCh-gnMetzAHKCDDnp7ej3AM-vx5N-JcFL3ls9TTVCfQH1X0msJg9nkIzT_hVIyfRN6LmPL0Qy6Ve4JMPTz3cvR_38SqBzGKAMDOUl86MCIvg4OFAeUgGKk_EkH06qIyRpjye8XdL-rko93gwKd6CHBCPhWiXvPb6nokZoGEJ4WSSfvHlAB28Xv5JpO89IaMj75p5M-iUuydC0--7paAk_5iAyHYceykMqQHFCVC-1LwcABanTAU8dIdVL7dcjXg-p416g6an4r2Tav3CS9vb0KzkW2kovfE19_2WYZb55d_0TJlg7nAcBbiFt-82byxdvhk32ePP5zW9v3l0ft30iQbq2XbMwgYdnB0xmM0VM8F1Zw8WwH7B7pbFdNnBJUIKXTdV0OMd_e_lSXVDqb8GB3IVZNf1cNMwSn6DYp_lTFOMX5_LlyxnFKyAzjBdHamU_IBwHbj05NiHHX168TBj2qvsXpLeuAaTLF29-u_r70UZwM4FI7r4CAy40jILhjR0J4Q3rkX6SNwNCXyG_x5Dj8ZsJA59nT52nUUpZKkHGdafbTbkMDur1dMa_gQINchbfkvDph0fdtvxscM4JNp_ayhdw1-0MCPk0BzZy-CcMZ_Pvh8DaIYlu0GFTVnOWi8feR9tmD0Pt0m2OQ-3oKBQ7KYUYhQhjX-Dsw7PHhD75qTh8ghrnU3Izq_kR96EZZvH2ULrlxhfB_4iNjNTI6NzPxXOkqwo5YBoh_9jIEcSrZw1j3gj5jnz4WjW1GQ1Eo-wEt4ROlbpodFegXV3AkN34_v7PK5DQuQL-SeadTaMYbc9J_2uEdohRgH9MTBWl2exPjiysqYsQThQo_gBBpUg8idCbp2L9zygN9PhU62uv4yTkxx9XjhfajwgZR9lIFJwdMsEnwVMRfZqaICKdeMXpujgr63xGBmmLNFo2teuaqjIFsr6bJZOfWyyc8RMHS9BblvgIfMvSMTlX5XrXGYualQcnwzhUaKftxhg3kxeus3ILXWHhcC79SMi2xvRDQy4J3v-q6zX4REKzWBeNn1ZR4THhhygD6NY17fB9qz9dOdNOZxpb4zYw08Brozv88PDwOw">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=_x5O0Z1W727bNhB_FeL2cReXomRZ1jcnXYoAbTYkaQcsCAJaom2isqSStJ00yAPtZfZMw5GyJbcxMMxfzife_e4vj_cCc1tAHiHUcq0gh4uNMap2Z1bVVjG5biu90Moga2rFjKyXChAK6dSyMc-Qwx_NTplZLavn78oAQqlsYXTrdFNDDncrxda6LKtON2eSCfbP38yuNrVjsi6ZrHsrbKfdikm2lLpmzYIJPmIE8V2ZhlntLJOOjTlbf0FmG-ZWihVNvVXGKcMKWTOjZMnsWlYVK0IglnDmjVsxq5e1DXhVQ2JOtZbNldspVTPunRGcrWcjdmeecybrxq2UCcIdGjLJ5nq5VIYtdBWstrLQrjHIIsG-kIPklq7bjRsBQiuNs5Dfv4AuIYfPYgoI7rmlXBdWkoSuSeBeTFGkD3gfR4GKDKOMaIJC0Pe0ozx8jwXRB4QW8heglEEuOMJ8B3nCU845wraxkPMRp98YQc_3XJYiGKmrwEcI22L9uJZPkGccYd2UqoIcrq5nIuGzCLpPVxRCMi-lKNNsPF9E8-kkBYSKgMHps9a2ulDvbs9__zS7mLzb648-Xp0HsdtmYwqK3chdiH0tW8jvIxTIcYwpxpg8vCJspdGydpDDysIrdum7ibjo82eUHeYvw7jLS9znxUAuXg_6H67fR73-si4H-glHkez1epWL6UCjkO1AI0pRxA_o6eRgka6TOpscGRWnjJJq9pZRfspoFmxmP5jsiiyOg41P2c3eNPuxkWWvoRebuhgmKMMkeUBP-cH2Tm5J2H7bSEOzQbet90YgVGqrKgs5LEyzpoAWRn2DfOxbs9y4ZxIcIxht1SGCCGEhq6rnj5qhMzOMMTlZUO_vT0HeROP0VA-lKUZ09yac6LCHBnm9iER2qjqTDKMpAfgyHbfE9Kg041Nuk-rA7QeEnSYvQ9UizMIYIIJ9MwiM0sPBBH196X-cYncviKDggfHCOGxggftB49sZQ2fifZRhlCANI6o96fMDSsdNMeYdl6FIu7PUc51xcUDxHI26gx4NtBQPYy1wIhTCD0OMo06SKCa848ReMuu5rNOjIYBx0o0Eol4v2w9S4sI4zTAaH_T8VwyjwHOdvazjqKU6LmB28XmK4WbgfepjSJOA6SketRZOuvg8xUln3VPPZQcuS_qzDI_6Cw-tUsm5v2n3L_t3_Op69ihuHn__fAcI0tGI9SWkFuxEjo9DXIPjnxF8WD-KXF0_frp6vxcJ3lLTtqaZq-CS964bL_uXFBC-6prugu5eyX6826Khe8ERiqZqDOTwi7g8v5xE_t7v0e5-WAB6xO3emy6ve8BoAHh5mZ5zfgT4F20Zfma9ARWfhspms-Q8Ax80bUOhDMp1Cbr57XIIMiYQ91xR_uaSvN76WTfmPPOp9Yq_xqP4yyGpKKK3tOJR3GsIvj4qFl39t5TG5OfSyHali1CeLlSnntxeWaB4wPDlP66EVn9XkAsE9dRWfhdxZqPIvTfhkx7-T-mKVR5WL6ZrX9SwHq7lV2VZQvsefTXK72iVXjjrpZqNazeO0etCW6FrWOaXw9HBn-ikA1nvwOywfjZbZRitmd5-jzKK3-6cN5Gno_F0-BuE-oH2WsGROR_ZpvU-87A2-iXV7432YJmPpifsjLNhCJdhGe2Wz34n9nD_M45k2uPfOlmXZ7rOw_YdFnIqht20bfXMpGUL_aRKtm0qJ5fKYlibpWWStZvKqpLZsPoNQ6P-1Gt6IUsXtiYE2ypV7l__McL2xndYPqZ3sC6bXXeWet1NJZ0iAOuatj9Zy6dbp9o95lq5VUMRLpU08Pr6-i8"><img src="docs/readme/circuits/circuit-current-amplifier.jpg" width="100%" alt="Schematic: Current-sense amplifier"></a><br><sub><b>Current-sense amplifier.</b> One range: a 2 Ω shunt, a gain of 20 and a zero at 50 mV. <a href="https://app.bspicesim.com/#c=_x5O0Z1W727bNhB_FeL2cReXomRZ1jcnXYoAbTYkaQcsCAJaom2isqSStJ00yAPtZfZMw5GyJbcxMMxfzife_e4vj_cCc1tAHiHUcq0gh4uNMap2Z1bVVjG5biu90Moga2rFjKyXChAK6dSyMc-Qwx_NTplZLavn78oAQqlsYXTrdFNDDncrxda6LKtON2eSCfbP38yuNrVjsi6ZrHsrbKfdikm2lLpmzYIJPmIE8V2ZhlntLJOOjTlbf0FmG-ZWihVNvVXGKcMKWTOjZMnsWlYVK0IglnDmjVsxq5e1DXhVQ2JOtZbNldspVTPunRGcrWcjdmeecybrxq2UCcIdGjLJ5nq5VIYtdBWstrLQrjHIIsG-kIPklq7bjRsBQiuNs5Dfv4AuIYfPYgoI7rmlXBdWkoSuSeBeTFGkD3gfR4GKDKOMaIJC0Pe0ozx8jwXRB4QW8heglEEuOMJ8B3nCU845wraxkPMRp98YQc_3XJYiGKmrwEcI22L9uJZPkGccYd2UqoIcrq5nIuGzCLpPVxRCMi-lKNNsPF9E8-kkBYSKgMHps9a2ulDvbs9__zS7mLzb648-Xp0HsdtmYwqK3chdiH0tW8jvIxTIcYwpxpg8vCJspdGydpDDysIrdum7ibjo82eUHeYvw7jLS9znxUAuXg_6H67fR73-si4H-glHkez1epWL6UCjkO1AI0pRxA_o6eRgka6TOpscGRWnjJJq9pZRfspoFmxmP5jsiiyOg41P2c3eNPuxkWWvoRebuhgmKMMkeUBP-cH2Tm5J2H7bSEOzQbet90YgVGqrKgs5LEyzpoAWRn2DfOxbs9y4ZxIcIxht1SGCCGEhq6rnj5qhMzOMMTlZUO_vT0HeROP0VA-lKUZ09yac6LCHBnm9iER2qjqTDKMpAfgyHbfE9Kg041Nuk-rA7QeEnSYvQ9UizMIYIIJ9MwiM0sPBBH196X-cYncviKDggfHCOGxggftB49sZQ2fifZRhlCANI6o96fMDSsdNMeYdl6FIu7PUc51xcUDxHI26gx4NtBQPYy1wIhTCD0OMo06SKCa848ReMuu5rNOjIYBx0o0Eol4v2w9S4sI4zTAaH_T8VwyjwHOdvazjqKU6LmB28XmK4WbgfepjSJOA6SketRZOuvg8xUln3VPPZQcuS_qzDI_6Cw-tUsm5v2n3L_t3_Op69ihuHn__fAcI0tGI9SWkFuxEjo9DXIPjnxF8WD-KXF0_frp6vxcJ3lLTtqaZq-CS964bL_uXFBC-6prugu5eyX6826Khe8ERiqZqDOTwi7g8v5xE_t7v0e5-WAB6xO3emy6ve8BoAHh5mZ5zfgT4F20Zfma9ARWfhspms-Q8Ax80bUOhDMp1Cbr57XIIMiYQ91xR_uaSvN76WTfmPPOp9Yq_xqP4yyGpKKK3tOJR3GsIvj4qFl39t5TG5OfSyHali1CeLlSnntxeWaB4wPDlP66EVn9XkAsE9dRWfhdxZqPIvTfhkx7-T-mKVR5WL6ZrX9SwHq7lV2VZQvsefTXK72iVXjjrpZqNazeO0etCW6FrWOaXw9HBn-ikA1nvwOywfjZbZRitmd5-jzKK3-6cN5Gno_F0-BuE-oH2WsGROR_ZpvU-87A2-iXV7432YJmPpifsjLNhCJdhGe2Wz34n9nD_M45k2uPfOlmXZ7rOw_YdFnIqht20bfXMpGUL_aRKtm0qJ5fKYlibpWWStZvKqpLZsPoNQ6P-1Gt6IUsXtiYE2ypV7l__McL2xndYPqZ3sC6bXXeWet1NJZ0iAOuatj9Zy6dbp9o95lq5VUMRLpU08Pr6-i8">Open and run</a></sub></td>
</tr>
<tr>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=UQ6JR-1a227cOBL9FYH7uGyFpEjq8ubYyMwsHMdJPBlgDcNQS-xuOd2SIMltOwN_0P7MftOiitSlHcuZGSx2MIv0C_uIZFWRp0RWkfqVLNuMJJySMt0ZkpAf0s54eVPsTetVK6_bGK-7q7zlQ522rdfeFV22MS2hJEs7s66aB5KQ8-rONEdlun34YhpCSW7arCnqrqhKkpAjL_AD75PXFusy3Xqrptqh2LqpMtO2VeNt0tbrKifcS7012NBt0s5ri671Yu-Tly6rvcFu1W1X33a-d-S1u3S79bomLdui7arGazfFqmux1dbszZai6atquwUDWzssrEYNd0W38bLbpjElysuLKjfDELGdG3ZVequ07aiXeo3plZmu9TbVnbc2Zbd98IrOW1c4aavEE4J5__6Xt6oaFCMAtJvbsqOe9EPv87SOsaHW9y6ah8TLNmm5Nv1EDBrTMvfuUpiiZdVtPJOvTesTSuq06VqSXP5Kipwk5ANnnFDSPdTAZ4Nk1UUJLS65pjy6opeCQXlFSU2SX0lDEuYz8fhIRxFiToR0ItRTEZP-73k4di931bS_YlToK3opIypiKDXgXk4KpkhFyXJPEqkpydb5Lr0nifC5WcQWFyVJuFlwAbAlSeArZStvKkAaweeaJAFjlOxApqAEevmckmaJ42U8oqTJ7X-mBCXNGlqElHQdSQQK2edgPbwf-xtoGVGy7ypspihp2knvbbpb5ql9oCgpWpIoPzQLzinZVbnZkoS8Pj1nXJ8xeXpMHinZp02Rlh1JSA0eSqYEhLMERDRQdgKD-IAAwUYKToQaBaBnTznQ0JViqQYRMOVKu1nkfsyt7dlNbaebUWLWMD7NIsk0JasMEIwVuuJE4Mg_rywSOtA8tlMhfMGCXmTRNjA5mkslzSKi5Ka9szqinq44CIKQkh3WoJISy1DFSlJSNmCiEGGoKak3tePGEhKrKATf6cpqRxIBhA5MMalDGSl8JPpnYSxZJCzv3OciEtIswp5zETAZSkruuwK8K1ZcxBNKjy6UJA7_BFMvTK7YUuk8V4GQBiq3xZIkpN1lC6SifYW9_O6-s5Ufq9smQ6rTu0PHaLNN1XWfH0bf-DkQR_PUammphfKQWi58pcMpW7ynJtRcBUgEviNuIgPmB0E4GerRP0VwzIODwZosMDrITW5Cs4pMMAx2V2RNlaX1gotXJzjon8rMh7qvR4zm79KaJJeM8quDCfhiyumb8V6wyejLupyMPZBUwtIUcKoYlJIqMc7BiiQSnHjZkESCX2ck0X6k3UpyY0gS-zq00KytKwzuHDAJ_3GtDIf3OwKn1YAM-nhke-9u8NUI4J_p_RdaUFKu7HbbYAFrkfCjgJIGewj8i11CBo4LRvvKvn1dQ5LQZwKZ2qcgiEucK5II-DNo3YNWXOzuuyX8UyOLb9-eXASx1Ndn52cHVIZSBSvFQ5OHQvNQvkzl9et_XMzQ-Thl6_XIVl3Wh2xp5tiKHFv6ZbZCX4UTtrjPYrugfMUWk5Ee6MLnLXQXU7q4z_gfoEtO6JI9XdwX3LKlfBWNdEW-5M_SxX43Xedn5wd0sTSL8yyP0zQzYazi_wJdHzif3fcFo1Lb0EGx6bYTBIyxAxlqVoakSoKMCMqJDM4OZLwX0yXuSQAhmPUbHlItrEF6FLas8gccNPL1GTcGFgWhCvnBFs3dRi78IGSwSaVIooIoYpkjGyxwG-AQgshIjI8wCvFDNo1EuO92uN2Nc6Mag40wloGNL7Ty5SQgEGchY-Lkl-tTdkButsy5TEO2ilkQi9VyILcoV0VpqvJV_2dR1V2xq9oFhhC7ql2ZblG3dZGZhWb7RbmAcLI020Vb7G63KUTlqKddmPIV49fv6q54--7jK1deX2v26fo4zU2ZmevzjyDoNy3bVFy9FNL8cHYyCUvXZf6E0oHCqSuJ-UhWUh2AF0iqwxdc6YezEzGnFvpGz6nls8GX8znOoTzQOvY_rsquqbYT0_f17bad7tISxksvp_rJnpMEVgUBQQZ4i12kcPVYpdtt_z832_RhEm7dFXm3cZhTUpumqPqoNjiYiGBuIubmgQVz8xBLmwXE0dMs4OA95tHsaxxHNg-Itc0DYvk9D3guD4hmKdA2D4j1kzxAhuwgEdDz0SJnLlzEP99Tgb9eKvD6BXK5cOTCn__PZIDPJgORsMlAGNtkIBLfk4E_Oxngs8lAJGxQB2xFjq3vycCfnQzMbv86ssmAjr6ZDOjZUErYZCDU30wGXs9GETqyfqOVDcwAf08G_grJgJwLRg8oPEgGZnNTLWwyAOU3kgE1q1bMJQOzEZhyTqfib2cD4oVsQAmbDijxv80H9NxcqOfn4rRK89l8jEdUcAw2IirUwWxo_YSEcDYj49EkC3h8vILhgCKbpAg6Jk6CavfKw3-Xl0WUaxrZ1AQKyl2eggkb5cKlbwKRdEhiS3evgU_pNL0UtD9qwGST2rTRXaJQIYYrFSno5JRECgoHkqI_M4E61SNsac9CoKT9oYZDbmlE2VQyp0Fg3fQMhQZOCpYUjtJkfwB6gGydO2aTbLAMSzocnMKBKSDbT2I_PJbrkYyGOo1StOunI0R4o8Oc1faexyLHAz6l9s6HXuJT2t8o4Y0QaAiEu94QiOSA4L6ir0NbxosQQJJZJBki11KKwWqLlLZ1eIMFA-7vs4SGOrQMnwKydegv09cUqbAvP3rIsBRo189KQRQ5h0TrcQxyQHBM7_rhRNsR4f0M2skskmy0OkbfZ875GSLn1_3fcTUUdNgZYW2kdpWz1wNWu3RIUntlYFEMCLVjiYjb_VWCiGH7l4JCpC36YADqVI-wJc48lnTYrRGFznexpAfhAA1dv9C2jB2CWP4A2ToXMUo22IIl7XMAjP0BYT8sqY0wexTroU6jFO366QgR-DXyCGwitxbFznvwKbVnGPQSn9LhjAROOEADMo0lIjkgzL77SjRmzOwBIRFYInItpRjMtgjE2Eq79jE2HNIIjbVonX2O2K54TPbY1TscjfW9kXKCIasUPZbUHSE4HFtrmMOwCvTWWcGUc9avzdYe3utDwVa-7LGkLot1OEZs5eMfi_sdyMkTrN-RGH2yQ9Fxr9mmS7O1N-juKwgIfY4vPsARXtqRBPebK9jBDutFX49LwrTBu58v_t5XuoHCZlY31dJYTagURBU53vMTSj4XJWyQ-0GrXQpJm1WwVzJKsmpbNSQhf3vzRr9mDAOqXtApfIvwvCDne88JCk6O1Js3B4J-Kuvb7hkpbr98TspxfCRESHCIGOnhXBqI_D6dnrzrJcAuCwK6hy1M0jKFr0XgqAln7qvmbtF50r6pOkzGDvsd__jh-vzt-fWn4-O-e2D972t1XPozGt0W9ps0Tvv1vvdHTY3E7zbVrUovabyiZN2k9abIrMs5QjuDZ00oRdDgitonv-Pbn7b4YhNic19vU8h9uubWgJ3PqlCjil_g-5XES71Nsd54BXja81_crFYUcIkP8eMYL0ubpnDNtlWaD9_uDBbxWRPi0YSLTWOcyJb2-tKsqdoWh2tHvhuFQvD93Iv3rCIRjZpO4SOkBX6VZOxLbmf3j4qOfRVPf3JU9eMwnYlTVN2VvgdrwvTpbT1OFvPjWVXhhLKPXVrmi6J0Itrbut4-4MdIjVlDDgmfJrXeqrg3ubevtl26Ni313vMQG73nkf3SCmhbFevbZvSuyTG4l6dd2m6M6Q4MBAcvdpBI5B1JFCY8bW1MPkl49h_gcymScEx-yry6c5UaO4OJBiS0XVWPNbv0_mNn6l7oznQbSJPI2qQNeXx8_A8"><img src="docs/readme/circuits/circuit-gate-drives.jpg" width="100%" alt="Schematic: Gate drives"></a><br><sub><b>Gate drives.</b> A 3.3 V signal switches a bypass gate that sits above the output. <a href="https://app.bspicesim.com/#c=UQ6JR-1a227cOBL9FYH7uGyFpEjq8ubYyMwsHMdJPBlgDcNQS-xuOd2SIMltOwN_0P7MftOiitSlHcuZGSx2MIv0C_uIZFWRp0RWkfqVLNuMJJySMt0ZkpAf0s54eVPsTetVK6_bGK-7q7zlQ522rdfeFV22MS2hJEs7s66aB5KQ8-rONEdlun34YhpCSW7arCnqrqhKkpAjL_AD75PXFusy3Xqrptqh2LqpMtO2VeNt0tbrKifcS7012NBt0s5ri671Yu-Tly6rvcFu1W1X33a-d-S1u3S79bomLdui7arGazfFqmux1dbszZai6atquwUDWzssrEYNd0W38bLbpjElysuLKjfDELGdG3ZVequ07aiXeo3plZmu9TbVnbc2Zbd98IrOW1c4aavEE4J5__6Xt6oaFCMAtJvbsqOe9EPv87SOsaHW9y6ah8TLNmm5Nv1EDBrTMvfuUpiiZdVtPJOvTesTSuq06VqSXP5Kipwk5ANnnFDSPdTAZ4Nk1UUJLS65pjy6opeCQXlFSU2SX0lDEuYz8fhIRxFiToR0ItRTEZP-73k4di931bS_YlToK3opIypiKDXgXk4KpkhFyXJPEqkpydb5Lr0nifC5WcQWFyVJuFlwAbAlSeArZStvKkAaweeaJAFjlOxApqAEevmckmaJ42U8oqTJ7X-mBCXNGlqElHQdSQQK2edgPbwf-xtoGVGy7ypspihp2knvbbpb5ql9oCgpWpIoPzQLzinZVbnZkoS8Pj1nXJ8xeXpMHinZp02Rlh1JSA0eSqYEhLMERDRQdgKD-IAAwUYKToQaBaBnTznQ0JViqQYRMOVKu1nkfsyt7dlNbaebUWLWMD7NIsk0JasMEIwVuuJE4Mg_rywSOtA8tlMhfMGCXmTRNjA5mkslzSKi5Ka9szqinq44CIKQkh3WoJISy1DFSlJSNmCiEGGoKak3tePGEhKrKATf6cpqRxIBhA5MMalDGSl8JPpnYSxZJCzv3OciEtIswp5zETAZSkruuwK8K1ZcxBNKjy6UJA7_BFMvTK7YUuk8V4GQBiq3xZIkpN1lC6SifYW9_O6-s5Ufq9smQ6rTu0PHaLNN1XWfH0bf-DkQR_PUammphfKQWi58pcMpW7ynJtRcBUgEviNuIgPmB0E4GerRP0VwzIODwZosMDrITW5Cs4pMMAx2V2RNlaX1gotXJzjon8rMh7qvR4zm79KaJJeM8quDCfhiyumb8V6wyejLupyMPZBUwtIUcKoYlJIqMc7BiiQSnHjZkESCX2ck0X6k3UpyY0gS-zq00KytKwzuHDAJ_3GtDIf3OwKn1YAM-nhke-9u8NUI4J_p_RdaUFKu7HbbYAFrkfCjgJIGewj8i11CBo4LRvvKvn1dQ5LQZwKZ2qcgiEucK5II-DNo3YNWXOzuuyX8UyOLb9-eXASx1Ndn52cHVIZSBSvFQ5OHQvNQvkzl9et_XMzQ-Thl6_XIVl3Wh2xp5tiKHFv6ZbZCX4UTtrjPYrugfMUWk5Ee6MLnLXQXU7q4z_gfoEtO6JI9XdwX3LKlfBWNdEW-5M_SxX43Xedn5wd0sTSL8yyP0zQzYazi_wJdHzif3fcFo1Lb0EGx6bYTBIyxAxlqVoakSoKMCMqJDM4OZLwX0yXuSQAhmPUbHlItrEF6FLas8gccNPL1GTcGFgWhCvnBFs3dRi78IGSwSaVIooIoYpkjGyxwG-AQgshIjI8wCvFDNo1EuO92uN2Nc6Mag40wloGNL7Ty5SQgEGchY-Lkl-tTdkButsy5TEO2ilkQi9VyILcoV0VpqvJV_2dR1V2xq9oFhhC7ql2ZblG3dZGZhWb7RbmAcLI020Vb7G63KUTlqKddmPIV49fv6q54--7jK1deX2v26fo4zU2ZmevzjyDoNy3bVFy9FNL8cHYyCUvXZf6E0oHCqSuJ-UhWUh2AF0iqwxdc6YezEzGnFvpGz6nls8GX8znOoTzQOvY_rsquqbYT0_f17bad7tISxksvp_rJnpMEVgUBQQZ4i12kcPVYpdtt_z832_RhEm7dFXm3cZhTUpumqPqoNjiYiGBuIubmgQVz8xBLmwXE0dMs4OA95tHsaxxHNg-Itc0DYvk9D3guD4hmKdA2D4j1kzxAhuwgEdDz0SJnLlzEP99Tgb9eKvD6BXK5cOTCn__PZIDPJgORsMlAGNtkIBLfk4E_Oxngs8lAJGxQB2xFjq3vycCfnQzMbv86ssmAjr6ZDOjZUErYZCDU30wGXs9GETqyfqOVDcwAf08G_grJgJwLRg8oPEgGZnNTLWwyAOU3kgE1q1bMJQOzEZhyTqfib2cD4oVsQAmbDijxv80H9NxcqOfn4rRK89l8jEdUcAw2IirUwWxo_YSEcDYj49EkC3h8vILhgCKbpAg6Jk6CavfKw3-Xl0WUaxrZ1AQKyl2eggkb5cKlbwKRdEhiS3evgU_pNL0UtD9qwGST2rTRXaJQIYYrFSno5JRECgoHkqI_M4E61SNsac9CoKT9oYZDbmlE2VQyp0Fg3fQMhQZOCpYUjtJkfwB6gGydO2aTbLAMSzocnMKBKSDbT2I_PJbrkYyGOo1StOunI0R4o8Oc1faexyLHAz6l9s6HXuJT2t8o4Y0QaAiEu94QiOSA4L6ir0NbxosQQJJZJBki11KKwWqLlLZ1eIMFA-7vs4SGOrQMnwKydegv09cUqbAvP3rIsBRo189KQRQ5h0TrcQxyQHBM7_rhRNsR4f0M2skskmy0OkbfZ875GSLn1_3fcTUUdNgZYW2kdpWz1wNWu3RIUntlYFEMCLVjiYjb_VWCiGH7l4JCpC36YADqVI-wJc48lnTYrRGFznexpAfhAA1dv9C2jB2CWP4A2ToXMUo22IIl7XMAjP0BYT8sqY0wexTroU6jFO366QgR-DXyCGwitxbFznvwKbVnGPQSn9LhjAROOEADMo0lIjkgzL77SjRmzOwBIRFYInItpRjMtgjE2Eq79jE2HNIIjbVonX2O2K54TPbY1TscjfW9kXKCIasUPZbUHSE4HFtrmMOwCvTWWcGUc9avzdYe3utDwVa-7LGkLot1OEZs5eMfi_sdyMkTrN-RGH2yQ9Fxr9mmS7O1N-juKwgIfY4vPsARXtqRBPebK9jBDutFX49LwrTBu58v_t5XuoHCZlY31dJYTagURBU53vMTSj4XJWyQ-0GrXQpJm1WwVzJKsmpbNSQhf3vzRr9mDAOqXtApfIvwvCDne88JCk6O1Js3B4J-Kuvb7hkpbr98TspxfCRESHCIGOnhXBqI_D6dnrzrJcAuCwK6hy1M0jKFr0XgqAln7qvmbtF50r6pOkzGDvsd__jh-vzt-fWn4-O-e2D972t1XPozGt0W9ps0Tvv1vvdHTY3E7zbVrUovabyiZN2k9abIrMs5QjuDZ00oRdDgitonv-Pbn7b4YhNic19vU8h9uubWgJ3PqlCjil_g-5XES71Nsd54BXja81_crFYUcIkP8eMYL0ubpnDNtlWaD9_uDBbxWRPi0YSLTWOcyJb2-tKsqdoWh2tHvhuFQvD93Iv3rCIRjZpO4SOkBX6VZOxLbmf3j4qOfRVPf3JU9eMwnYlTVN2VvgdrwvTpbT1OFvPjWVXhhLKPXVrmi6J0Itrbut4-4MdIjVlDDgmfJrXeqrg3ubevtl26Ni313vMQG73nkf3SCmhbFevbZvSuyTG4l6dd2m6M6Q4MBAcvdpBI5B1JFCY8bW1MPkl49h_gcymScEx-yry6c5UaO4OJBiS0XVWPNbv0_mNn6l7oznQbSJPI2qQNeXx8_A8">Open and run</a></sub></td>
<td width="50%" valign="top"><a href="https://app.bspicesim.com/#c=VRz3Vu1Y3Y_bNhL_V4i5x-P6JOpbb84u0jvg0myTYvsQGAEt0TYTSVRFWl432P-9GFLWx9ZO0b7cyy0CMCNyfjOc-ZHD8TfY6gJyn0LDawE53B94txekPdZtTvbcCKKPbVudCd-qXhBzEEQdTXs0QKHgRuxVd4YcHtVJdOuGV-ffRAcUSqGLTrZGqgZy-PkgyPbccq2JPklTHIQmWhoiGwvYKi2N7C_IpJKNoEQrnJSd9UKTRoiScNKryvC9GNyRZkUQvO1UIbRW3YSvGkFMxxsttVEd4aSWVSVVQ4yshSacaFGoplyRNSl4ywtpVzUlMSdFSqlKoUkld4b4jDyR9lhpC0qMaonaWb87sT9WHPUGr1bk5-6ck_oSqT8soISTSjV70TlElA-C91J0pFK8XAGFlndGQ_7pG8gScviQZUDBnFvMTic0rpANLvjEPMrCDbVjutlQaCH_Bh3kvod_Ly_0guF73ndAAuZAgvgPIBPGDz8--BPGvilfYYwOTCr3lSq-Tjq93fJMzfdo7G2oHcPRdO9D7lHoGeTBKqDQSS0gj8RdRmHHq-ry_5MszQHX-JG4Syi0opOqhNxb2d37C9fZLdcXtucR8_3vRCxKMWIhjouITQA_-bO0NbWaAwQBjeIN_RQMQEGAcbgA1aoUFeSwfh-EnrcGCn2J-nhIe6Ps-LWFPPQodG6_PoVOu51HFLo95AGFYq8hj1apuPM9lMpaNpAzcef7TuTPGL0scgs46geMQvEFbax83303xgbc914o9LyTvDGQQ4vnHeYRDm5FeLG7BSdvEjsIaBi7wETePMJhsmC1f5PVQUojZHXIcJwhBMGMn1ky6Re8nemHg3600C8sJcVdNmE8sGQ9gdh7YwYTDxnGcWL4tofcx_TZUAcrFog730a-hXwIu9jbJKRBirQvMDkRBYmqjuAofd1ZiYUhSzIKUludyE8chtRIylWaeh6zR-SLPjkDKYV6APIp1Pa7NdCgQsSyMKPQdJCzVcYiP6bQHlpckl6YlmRJhK6ZRtWQs4SCuVDQ8zzmB1kY2m9s_BgnUcbigVGrKMuC2B7k_ovl9LORkDM68v_N-slefVb-D8Y62wYFF2mSsJ0ot6wACpXcQg66Lu7clf0vq7Uyz8ZNflTHrrD04CdYZO3Nd7IWuuTH6Tz5_8_a_zpr91l667wmMR4wasd0fl7ZCoM4uzQuJXlWl3bHpphhRYzGw9mPp4p44j0u1r8eeYdkqUQvKo2OHLVRNV7TbQt5QkHtdloYyFNMza4Tv7paSqE8mvOQMVfULql0Zc1Ji2t2sDa_Z8Nb9-zC3Vnx40Y8dLK31-PVuzIdYpfGr-pZELx-AUS3jKfx4pLfYHlGK67CRimd1XqUQncv-owGHsXng50L7Vw6zOFIx2LrUeajxIbHCmN08f4ZUexIF88a6h4oQ8mmLB4wcaSzKhyGdFF6ULI3gR3pWLedFA9zsZXmBQeBnBRaaVhpR7ooLTQKRwmLxIx6nvuHkkWx00MtcVI4SWyaS0e9ASIdJGtvcbfRxBul2KNJ7FbaryjZORy9heTmwlFKZ3PpiJKOcyO56EiTim_t6fn0bWw8_v3h8-O7x89P797_CBS4gdzRY4MEnBb98Pnxl3fjAsuj2YKn_z68v0y6jSMX205thbNmDQ_HYmhtgMJX2SDD-4vqsFvQhUKy46WvKtVBDv94-zZ-43n2SF6wPrx-5l9BHHJyDTF4WEdv3y4Q36nG9iNGuQbp0t5cAR5ofw04Xa_DN-kC-KNrj0rSuJL3Gm0g_AXNn6HdZ2vGErDxtK8_mzy86Kbc3d_P3GI-AplzhYnZcvdcdAr_9NnTzGQYvlpJAYstmxSuWLC8fG1hQ2Hf8fYgC5fuYX9G2NLiPKPphrovf63d1fI3YWudeG4rjo9p0x0F-njViu9NZn7hpjjkFm5uRBt-1iTFNPseeZoZnTrH00FW-I0b21dqsutUTSKrw8jTanTMv-1JOHnyeKxbUjt6TarYZ11j-HU4-wyY_c3g18SIxhzIDsn7irnOlrfKbiAHMQ3Cq6n5W44i3Hc8_cnPsAevtPUTjwMp1amhBBsT2_lrIg3he8z0nzufOjJefB86378T3mSG89HwpryTTU4KRLS_T0zU4Nr9ikC0fS9p6shV2mqPs5x0wv3-QQnu9yTNwW53J_fHDn_PcD9kDK0mKbnh-iCEWWwYz5is8U1QGttAphR0K0Q5PWD6D7zZ4-GIsPA3pTq5OWZV0V2B-tqodpyo-fNHI9oLYi3MAdt32As8yC8vvwM"><img src="docs/readme/circuits/circuit-charge-pump.jpg" width="100%" alt="Schematic: Charge pump"></a><br><sub><b>Charge pump.</b> A transistor, a capacitor and two diodes make the gate supply above the output. <a href="https://app.bspicesim.com/#c=VRz3Vu1Y3Y_bNhL_V4i5x-P6JOpbb84u0jvg0myTYvsQGAEt0TYTSVRFWl432P-9GFLWx9ZO0b7cyy0CMCNyfjOc-ZHD8TfY6gJyn0LDawE53B94txekPdZtTvbcCKKPbVudCd-qXhBzEEQdTXs0QKHgRuxVd4YcHtVJdOuGV-ffRAcUSqGLTrZGqgZy-PkgyPbccq2JPklTHIQmWhoiGwvYKi2N7C_IpJKNoEQrnJSd9UKTRoiScNKryvC9GNyRZkUQvO1UIbRW3YSvGkFMxxsttVEd4aSWVSVVQ4yshSacaFGoplyRNSl4ywtpVzUlMSdFSqlKoUkld4b4jDyR9lhpC0qMaonaWb87sT9WHPUGr1bk5-6ck_oSqT8soISTSjV70TlElA-C91J0pFK8XAGFlndGQ_7pG8gScviQZUDBnFvMTic0rpANLvjEPMrCDbVjutlQaCH_Bh3kvod_Ly_0guF73ndAAuZAgvgPIBPGDz8--BPGvilfYYwOTCr3lSq-Tjq93fJMzfdo7G2oHcPRdO9D7lHoGeTBKqDQSS0gj8RdRmHHq-ry_5MszQHX-JG4Syi0opOqhNxb2d37C9fZLdcXtucR8_3vRCxKMWIhjouITQA_-bO0NbWaAwQBjeIN_RQMQEGAcbgA1aoUFeSwfh-EnrcGCn2J-nhIe6Ps-LWFPPQodG6_PoVOu51HFLo95AGFYq8hj1apuPM9lMpaNpAzcef7TuTPGL0scgs46geMQvEFbax83303xgbc914o9LyTvDGQQ4vnHeYRDm5FeLG7BSdvEjsIaBi7wETePMJhsmC1f5PVQUojZHXIcJwhBMGMn1ky6Re8nemHg3600C8sJcVdNmE8sGQ9gdh7YwYTDxnGcWL4tofcx_TZUAcrFog730a-hXwIu9jbJKRBirQvMDkRBYmqjuAofd1ZiYUhSzIKUludyE8chtRIylWaeh6zR-SLPjkDKYV6APIp1Pa7NdCgQsSyMKPQdJCzVcYiP6bQHlpckl6YlmRJhK6ZRtWQs4SCuVDQ8zzmB1kY2m9s_BgnUcbigVGrKMuC2B7k_ovl9LORkDM68v_N-slefVb-D8Y62wYFF2mSsJ0ot6wACpXcQg66Lu7clf0vq7Uyz8ZNflTHrrD04CdYZO3Nd7IWuuTH6Tz5_8_a_zpr91l667wmMR4wasd0fl7ZCoM4uzQuJXlWl3bHpphhRYzGw9mPp4p44j0u1r8eeYdkqUQvKo2OHLVRNV7TbQt5QkHtdloYyFNMza4Tv7paSqE8mvOQMVfULql0Zc1Ji2t2sDa_Z8Nb9-zC3Vnx40Y8dLK31-PVuzIdYpfGr-pZELx-AUS3jKfx4pLfYHlGK67CRimd1XqUQncv-owGHsXng50L7Vw6zOFIx2LrUeajxIbHCmN08f4ZUexIF88a6h4oQ8mmLB4wcaSzKhyGdFF6ULI3gR3pWLedFA9zsZXmBQeBnBRaaVhpR7ooLTQKRwmLxIx6nvuHkkWx00MtcVI4SWyaS0e9ASIdJGtvcbfRxBul2KNJ7FbaryjZORy9heTmwlFKZ3PpiJKOcyO56EiTim_t6fn0bWw8_v3h8-O7x89P797_CBS4gdzRY4MEnBb98Pnxl3fjAsuj2YKn_z68v0y6jSMX205thbNmDQ_HYmhtgMJX2SDD-4vqsFvQhUKy46WvKtVBDv94-zZ-43n2SF6wPrx-5l9BHHJyDTF4WEdv3y4Q36nG9iNGuQbp0t5cAR5ofw04Xa_DN-kC-KNrj0rSuJL3Gm0g_AXNn6HdZ2vGErDxtK8_mzy86Kbc3d_P3GI-AplzhYnZcvdcdAr_9NnTzGQYvlpJAYstmxSuWLC8fG1hQ2Hf8fYgC5fuYX9G2NLiPKPphrovf63d1fI3YWudeG4rjo9p0x0F-njViu9NZn7hpjjkFm5uRBt-1iTFNPseeZoZnTrH00FW-I0b21dqsutUTSKrw8jTanTMv-1JOHnyeKxbUjt6TarYZ11j-HU4-wyY_c3g18SIxhzIDsn7irnOlrfKbiAHMQ3Cq6n5W44i3Hc8_cnPsAevtPUTjwMp1amhBBsT2_lrIg3he8z0nzufOjJefB86378T3mSG89HwpryTTU4KRLS_T0zU4Nr9ikC0fS9p6shV2mqPs5x0wv3-QQnu9yTNwW53J_fHDn_PcD9kDK0mKbnh-iCEWWwYz5is8U1QGttAphR0K0Q5PWD6D7zZ4-GIsPA3pTq5OWZV0V2B-tqodpyo-fNHI9oLYi3MAdt32As8yC8vvwM">Open and run</a></sub></td>
</tr>
</table>

<p align="center"><b><a href="hardware/circuits/README.md">All 33 circuits</a></b></p>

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
