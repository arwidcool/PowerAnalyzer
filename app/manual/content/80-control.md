@@ files | Files | Files | reference
> What the app writes and reads. All of it can be dropped on the window to open it.

### Kinds of file
| File | Holds |
|---|---|
| `.pacap` | A recording, every sample or means |
| `.paproj` | A project: recordings, notes, selections, checks and layout |
| `.csv` | A table, for other programs |
| `.html` | A report |
| `.json` | Settings of the unit |
| `.pafw` | Firmware |
| `.png` | A picture of the plot |

### Recordings of every sample
A `.pacap` file starts with the line `PACAP1`. The next line is JSON and says how it was recorded: unit, firmware, start, set voltage, limit, range and calibration. After that come the bytes of the unit as they arrived. Nothing is rounded.

One second takes about 2.4 MB. A long recording in a browser is saved in parts. Choose all parts together and they open as one.

### Recordings of means
Also `.pacap`, with one row for each block: mean, lowest and highest of current, voltage and power. A row takes 88 bytes. At 1 k means a day takes about 7.6 GB, at 100 means 0.8 GB.

### CSV files
The first line names the columns. Time is in seconds, current in ampere, voltage in volt, power in watt, with a point as decimal sign. Places without a value are empty. With **Settings at the top**, lines that start with `#` come first.

### Projects
A `.paproj` file is saved as a whole each time. It holds the recordings, so it is as large as they are together. Save it on a local drive, not in a folder that is synced.

### Settings files
{Instrument > Settings...}, page **System**, exports the settings of the unit. Importing turns the output off, then sets them one by one. A setting that this unit does not have is named and left out.

@@ scpi | SCPI | SCPI | reference
> The unit understands SCPI over the network, so any lab program can drive it. The app uses the same commands.

The **Programming manual** has the answer of every command, more examples and the format of the samples.

### Connecting
| Way | Address |
|---|---|
| **Socket** | `TCPIP::<address>::5025::SOCKET`, lines end with a line feed |
| **HiSLIP** | `TCPIP::<address>::hislip0::INSTR`, for VISA |
| **The app** | The **Console** tab |

Three programs can use the socket at once, two use HiSLIP. The keys on the unit keep working. `SYST:REM`, `SYST:LOC` and `SYST:RWL` are accepted and change nothing.

### First lines
```
*IDN?                 who are you
CURR:LIM 0.1          limit 100 mA
VOLT 3.3              set 3.3 V
OUTP ON               output on
MEAS:CURR?            mean current of 10 ms, in A
OUTP OFF              output off
SYST:ERR?             0,"No error"
```

### Rules
- Capitals are the short form: `VOLT` and `VOLTAGE` are the same.
- A question mark asks. Values come back in V, A, W and s.
- Suffixes work: `100 mA`, `3300 mV`. `MIN`, `MAX` and `DEF` work for values with a range.
- After a wrong line, `SYST:ERR?` says what was wrong. It keeps 8 errors.

### Output commands
%gen scpi output

### Measurement commands
%gen scpi measure

### Protection commands
%gen scpi protect

### Zero and calibration commands
%gen scpi cal

### Battery and sequence commands
%gen scpi seq

### Trigger commands
%gen scpi trig

### Logic port commands
%gen scpi logic

The port must be on, `DIG:ENAB ON`, with 3.3 to 5.5 V from your board on VCC_EXT.

### UART, SPI and I2C commands
Bytes are pairs of hex digits without spaces, 264 bytes at most in one command. Set `DIG:MODE` first.
%gen scpi bus

```
DIG:ENAB ON
DIG:MODE I2C
DIG:I2C:CONF 400000
DIG:I2C:SCAN?               60,104
DIG:I2C:WRRD? 104,1,75      68
```

### System commands
%gen scpi system

### Status and common commands
%gen scpi common

### SCPI errors
%gen scpi errors

### Samples over the network
Port 5026 sends the raw samples to one program at a time. Use the Python package to read them, it knows the format and the calibration.

@@ python | Python | Python | reference
> A small package that talks to the unit itself. The app does not have to run.

### Install the package
Python 3.9 or newer. In the folder `python` of the source:
```
pip install .
```

### First script
```
import poweranalyzer

with poweranalyzer.connect("192.168.1.50") as pa:
    pa.voltage = 3.3
    pa.current_limit = 0.1
    with pa.powered():                    # off after the block, also on an error
        print(pa.measure())               # volts, amps, watts
        rec = pa.record(5, "run.pacap")   # every sample of 5 s

print(rec.mean_current, rec.max_current)
print(rec.charge, rec.energy)             # C, J
```

### Calls
{tight}
| Call | Does |
|---|---|
| `connect(address)` | Connects |
| `pa.voltage` | Reads or sets the voltage |
| `pa.current_limit` | Reads or sets the limit |
| `pa.range` | `"auto"`, `"low"`, `"mid"`, `"high"` |
| `pa.on()` `pa.off()` | Output |
| `pa.output` | Whether it is on |
| `pa.powered()` | On inside a `with` block |
| `pa.measure()` | Volts, amps, watts |
| `pa.measure_voltage()` `pa.measure_current()` `pa.measure_power()` | One of them |
| `pa.max_voltage` | The voltage ceiling of the unit |
| `pa.record(seconds, path)` | Every sample. Without a path: in memory |
| `pa.faults()` `pa.clear_faults()` | The live faults, and clears them |
| `pa.send(line)` | Any SCPI line |
| `pa.identify()` | Maker, model, serial, firmware |
| `pa.close()` | Ends the connection. A `with` block does it by itself |
| `load(path)` | Opens a recording |
| `rec.samples()` | Time, amps, volts, for numpy |
| `rec.mean_current` `rec.min_current` `rec.max_current` | A |
| `rec.mean_voltage` `rec.min_voltage` `rec.max_voltage` | V |
| `rec.mean_power` `rec.charge` `rec.energy` | W, C, J |
| `rec.figures()` | All figures |
| `rec.blocks()` | The samples in blocks of 256, for long recordings |
| `rec.save(path)` | Writes a `.pacap` file. Never replaces one |
| `rec.problems` | Why a figure is missing |

### Errors in Python
| Error | Means |
|---|---|
| `LinkError` | No connection |
| `UnitError` | The unit refused a line. Its answer is in the error |
| `RecordingError` | Samples are lost, over range or missing, so the figure would be wrong |

### Tests
The package brings a fixture for pytest.
```
def test_sleep_current(pa):
    pa.voltage = 3.3
    pa.current_limit = 0.1
    pa.on()
    assert pa.record(5).mean_current < 5e-6
```
```
pytest --pa-unit 192.168.1.50
```
The output goes off after each test, also after an error. A test fails at once when the output is already on.

!tip From clicks to a script. | **Copy as Python** in the **Console** tab turns the lines you tried into a script.

@@ agents | Command line and agents | Agents | reference
> The desktop app can be used by programs on the same computer. This is off until you turn it on.

### Agent access levels
Open {Tools > Agent access...} in the desktop app.
| Level | Allows |
|---|---|
| **Off** | Nobody connects |
| **Read only** | Measure, record and compare |
| **Control** | Also set voltage and limit. It ends when the agent leaves or the app closes |

None of the tools below switches the output on.

| Item | Shows or does |
|---|---|
| **Command** | The line to add to your agent |
| **Copy** | Copies it |
| **Connected** | Who is connected. **Disconnect** ends it |
| **Last calls** | What it asked, with refusals in red |

### Connect an agent
1. Set **Read only** or **Control**.
2. Copy the command, `poweranalyzer mcp`, and add it as an MCP server in your agent.
  => A bar over the plot says who is connected.

| Tool | Does |
|---|---|
| `status` | Unit, output, settings, faults, newest reading |
| `measure` | Mean, lowest, highest, charge and energy of the last seconds |
| `record` | Records up to 25 s and opens it in the app |
| `compare` | Two open recordings against each other |
| `set_voltage` | With **Control** only |
| `set_limit` | With **Control** only |

### Command line
`pa` comes with the desktop app.
| Line | Does |
|---|---|
| `pa readout` | The reading now |
| `pa window 2s` | Mean, lowest and highest of the last 2 s |
| `pa capture 10s` | Records and opens it in the app |
| `pa scpi "VOLT?"` | Any SCPI line. Settings need **Control** |
| `pa test limits.json --file run.pacap` | Checks a recording. Ends with 0 when all pass |
| `pa test limits.json --unit <address>` | Records first, then checks |

### Options of a test
| Option | Does |
|---|---|
| `--seconds 10` | Length of the recording with `--unit` |
| `--out run.pacap` | Keeps that recording under this name |
| `--ref good.pacap` | The recording to compare with, in place of the one in the file |
| `--json` | Prints the result as JSON |
| `--junit report.xml` | Also writes a report for a build server |
| `--md report.md` | Also writes a report to read |

### Without the app window
`poweranalyzer` is the desktop program itself. These lines go straight to the unit or the file, and **Agent access** can stay off.
| Line | Does |
|---|---|
| `poweranalyzer record --unit <address> --seconds 10 --out run.pacap` | Records and prints the name of the file |
| `poweranalyzer figures --file run.pacap --from 0 --to 5` | Mean, peak, charge and more, as JSON |
| `poweranalyzer samples --file run.pacap` | Every sample as three 64-bit numbers: s, A, V |
| `poweranalyzer test limits.json --file run.pacap` | As `pa test` |

### Python library of the desktop app
`poweranalyzer.py` lies in the folder `clients` of the desktop app. It works through the running app, and has the corrections of the app. It has the same name as the Python package, so use one of the two in a program.
| Call | Does |
|---|---|
| `connect("my-script")` | Connects to the app. The name shows in **Agent access** |
| `pa.readout()` | The reading now |
| `pa.window(2)` | Mean, lowest and highest of the last 2 s |
| `pa.capture(10)` | Records and opens it in the app |
| `pa.scpi("VOLT?")` | Any SCPI line. Settings need **Control** |
| `record(address, 10, path)` | Records without the app window |
| `live(address, 5)` | The samples as they come |
| `open(path)` | A recording: `samples()`, `chunks()`, `blocks()`, `figures()` |
| `test(limits, file=path)` | A test. `ok` and `checks` hold the result |

### Test limits file
```
{"reference": "good.pacap", "checks": [
  {"measure": "mean", "max": "320 uA"},
  {"measure": "peak", "max": "120 mA", "from": 0, "to": 5},
  {"measure": "time", "above": "1 mA", "min": "9 ms", "max": "11 ms"},
  {"measure": "charge", "max_change": "5 %"}]}
```
`measure` is one of `mean`, `peak`, `lowest_voltage`, `charge`, `energy` and `time`.
