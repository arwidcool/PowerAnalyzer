@@ py-start | The Python package | Package | howto
> A small package that talks to the unit itself. The app does not have to run, and nothing else needs installing.

### Install
You need Python 3.9 or newer. In the folder `python` of the source:
```
pip install .
```

### Connect
```
import poweranalyzer

pa = poweranalyzer.connect("10.77.0.1")
print(pa.identify())
pa.close()
```
A `with` block closes the connection by itself:
```
with poweranalyzer.connect("10.77.0.1") as pa:
    print(pa.voltage)
```

| Argument | At first | For |
|---|---|---|
| `host` | | Address of the unit |
| `port` | 5025 | SCPI |
| `stream_port` | 5026 | Samples |
| `timeout` | 10.0 | Seconds to wait for an answer |

### Errors in Python
| Error | Means |
|---|---|
| `LinkError` | No connection, or no answer |
| `UnitError` | The unit refused a line. `str(error)` holds its words |
| `RecordingError` | Samples are lost, over range or missing, so the figure would be wrong |
| `PowerAnalyzerError` | All of them, and an output that could not be switched off |

```
try:
    pa.voltage = 20
except poweranalyzer.UnitError as e:
    print(e)                             # Data out of range (-222)
```

@@ py-unit | Control the unit | Unit | reference
> `pa` is what `connect` gives you. Every setting is read from the unit, never remembered.

### Settings
| Name | Reads | Sets |
|---|---|---|
| `pa.voltage` | Set voltage, V | Yes |
| `pa.current_limit` | Current limit, A | Yes |
| `pa.max_voltage` | Voltage ceiling, V | |
| `pa.range` | `"auto"`, `"low"`, `"mid"`, `"high"` | Yes |
| `pa.output` | `True` when it is on | |

### Output on and off
| Call | Does |
|---|---|
| `pa.on()` | Switches on, and returns when the output is on |
| `pa.off()` | Switches off and checks it. Tries again on a new connection |
| `pa.powered(volts, current_limit)` | On inside a `with` block, off after it, also on an error. Both values can be left out |

```
with pa.powered(3.3, current_limit=0.1):
    print(pa.measure())
```

### Readings
| Call | Gives |
|---|---|
| `pa.measure()` | Volts, amps, watts |
| `pa.measure_voltage()` | V |
| `pa.measure_current()` | A |
| `pa.measure_power()` | W |

No value comes back as `nan`, over range as `inf`.

### Faults and other commands
| Call | Does |
|---|---|
| `pa.faults()` | A list of code and name. Empty: none |
| `pa.clear_faults()` | Clears them |
| `pa.identify()` | Maker, model, serial, firmware |
| `pa.send(line)` | Any SCPI line. Gives the answer, or `""` for a command. Checks for an error each time |
| `pa.close()` | Ends the connection. The output stays as it is |

```
pa.send("CURR:LIM:MODE TRIP")
print(pa.send("CURR:LIM:STAT?"))
```

@@ py-rec | Recordings | Recordings | reference
> Every sample the unit takes, 400,000 current values a second, in memory or in a file.

### Record
```
with pa.powered(3.3, current_limit=0.1):
    rec = pa.record(5)                   # 5 s, in memory
    pa.record(60, "run.pacap")           # 60 s, into a new file
```
The output must be on. A recording is refused while a fault is live. One second takes about 2.4 MB, so take a file for more than a minute. The app opens the file too.

| Call | Does |
|---|---|
| `pa.record(seconds, path)` | Records. A file that exists is never replaced |
| `poweranalyzer.load(path)` | Opens a `.pacap` file |
| `rec.save(path)` | Writes a recording from memory into a new file |
| `rec.header` | How it was made: unit, firmware, start, voltage, limit |

### Figures
| Name | Unit |
|---|---|
| `rec.mean_current`, `rec.min_current`, `rec.max_current` | A |
| `rec.mean_voltage`, `rec.min_voltage`, `rec.max_voltage` | V |
| `rec.mean_power` | W |
| `rec.charge` | C. Divide by 3.6 for mAh |
| `rec.energy` | J |

They raise `RecordingError` when samples are missing. `rec.problems` says what is wrong. `rec.figures()` gives every figure all the same, as a dictionary:

| Key | Holds |
|---|---|
| `seconds`, `samples` | Length and count |
| `mean_current` to `energy` | As above, or `None` |
| `lost_seconds` | Lost on the way |
| `gap_seconds` | Not measured |
| `over_range`, `below_range` | Samples outside the range |
| `broken_frames` | Parts of the stream that came damaged |
| `uncorrected` | `True` when the calibration was missing |
| `ranges` | Samples in each range |

### Samples
`rec.samples()` gives three arrays: seconds, amps, volts. numpy reads them without a copy.

```
import numpy as np

t, amps, volts = (np.asarray(x) for x in rec.samples())
print("over 10 mA for", np.mean(amps > 0.01) * rec.figures()["seconds"], "s")
```

For long files take `rec.blocks()`, which gives 256 samples at a time and needs little memory:

```
for b in rec.blocks():
    if b.points and max(b.points) > 0.05:
        print("%.6f s: %.1f mA" % (b.t, max(b.points) * 1000))
```

| In a block | Holds |
|---|---|
| `b.t`, `b.seconds` | Start and length |
| `b.amps` | A list of range and values. Range 0 is Low, 1 Mid, 2 High |
| `b.points` | Means of two samples, as the app shows them |
| `b.volts` | Mean voltage |
| `b.lost_seconds`, `b.gap_seconds` | Lost before it, not measured in it |

@@ py-test | Tests with pytest | pytest | howto
> The package brings a fixture called `pa`. Each test gets the unit with the output off, and leaves it off.

### Write a test
```
def test_sleep_current(pa):
    pa.voltage = 3.3
    pa.current_limit = 0.1
    pa.on()
    assert pa.record(5).mean_current < 5e-6
```

### Run it
```
pytest --pa-unit 10.77.0.1
```
Or set `PA_UNIT` to the address. Without either, the tests are skipped.

The output goes off after each test, also after an error. A test fails at once when the output is already on, because someone else may be using it.

@@ py-meter | Connect a multimeter | Meter | howto
> A helper for the calibration window of the app. It serves the unit's page on your PC and reads your meter for it.

### Start it
```
python -m poweranalyzer.meter 10.77.0.1
```
It opens `http://localhost:8890`, the page of the unit. Choose **Connected meter** there. Ctrl+C ends it.

The calibration window saves the same helper as one file. It needs Python alone:
```
python pa_meter.py 10.77.0.1
```

| Argument | At first | For |
|---|---|---|
| `unit` | | Address of the unit |
| `--port` | 8890 | Port on your PC |
| `--no-browser` | | Does not open the page |

| Connection | Needs |
|---|---|
| Serial port | `python -m pip install pyserial` |
| Network | Nothing. Raw SCPI, mostly port 5025 |
| VISA | `python -m pip install pyvisa` and a VISA library |

It listens on your PC only, takes requests from its own page only, and passes them to this one unit. A network meter has to be in your own network.
