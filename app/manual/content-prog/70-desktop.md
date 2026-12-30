@@ cli | Command line | Command line | reference
> The desktop app brings two commands: `pa` talks to the running app, `poweranalyzer` works without its window.

### pa
Turn on {Tools > Agent access...} first.
| Line | Does |
|---|---|
| `pa readout` | The reading now |
| `pa window 2s` | Mean, lowest and highest of the last 2 s |
| `pa capture 10s` | Records and opens it in the app |
| `pa scpi "VOLT?"` | Any SCPI line. Settings need **Control** |
| `pa test limits.json --file run.pacap` | As `poweranalyzer test` |

### poweranalyzer
These go straight to the unit or the file. Agent access can stay off.
| Line | Does |
|---|---|
| `poweranalyzer record --unit <address>` | Records 10 s and prints the name of the file |
| `poweranalyzer figures --file run.pacap` | Mean, peak, charge and more, as JSON |
| `poweranalyzer samples --file run.pacap` | Every sample as three 64-bit numbers: s, A, V |
| `poweranalyzer test limits.json --file run.pacap` | Checks a recording against limits |
| `poweranalyzer mcp` | The server for an agent, see <<mcp>> |

### Options
| Option | Goes with | Does |
|---|---|---|
| `--file run.pacap` | figures, samples, test | The recording to read |
| `--unit <address>` | record, samples, test | Records from the unit first |
| `--seconds 10` | `--unit` | Length. 10 at first |
| `--out run.pacap` | `--unit` | Name of the new file |
| `--from 0`, `--to 5` | figures, samples | Only this part, in seconds |

None of them switches the output on. Do that first, in the app, on the unit or with SCPI.

### Options of a test
| Option | Does |
|---|---|
| `--ref good.pacap` | The recording to compare with, in place of the one in the file |
| `--json` | Prints the result as JSON |
| `--junit report.xml` | Also writes a report for a build server |
| `--md report.md` | Also writes a report to read |

A test prints one line for each check. It ends with 0 when all passed, else with 1.

@@ limitsfile | Limits of a test | Limits file | reference
> A JSON file with one entry for each check.

### Example
```
{"reference": "good.pacap", "checks": [
  {"measure": "mean", "name": "Sleep", "max": "320 uA", "from": 1, "to": 5},
  {"measure": "peak", "max": "120 mA"},
  {"measure": "time", "above": "1 mA", "min": "9 ms", "max": "11 ms"},
  {"measure": "charge", "max_change": "5 %"}]}
```

### Entries
| Entry | Holds |
|---|---|
| `measure` | `mean`, `peak`, `lowest_voltage`, `charge`, `energy` or `time` |
| `name` | Your own name for the check |
| `min`, `max` | Limits, with a unit |
| `min_change`, `max_change` | Change against the reference, in percent |
| `above` | For `time`: the current that counts |
| `from`, `to` | Part of the recording, in seconds |

`reference` is a file beside the limits. Lost samples never give a pass: the check says **UNKNOWN**, and the test fails.

@@ applib | Python library of the app | App library | reference
> `poweranalyzer.py` in the folder `clients` of the desktop app. It works through the running app, and its recordings have every correction of the app.

!note One name, two libraries. | The package of <<py-start>> has the same name. Use one of the two in a program.

### Through the running app
Turn on {Tools > Agent access...} first.
```
import poweranalyzer

pa = poweranalyzer.connect("my-script")
print(pa.readout())                      # the reading now
print(pa.window(2))                      # mean, lowest, highest of the last 2 s
print(pa.capture(10))                    # records and opens it in the app
print(pa.scpi("VOLT?"))                  # settings need Control
pa.close()
```

### Without the app window
| Call | Does |
|---|---|
| `record(address, 10, "run.pacap")` | Records and gives the recording |
| `live(address, 5)` | The samples as they come, about 10 pieces a second |
| `open("run.pacap")` | Opens a recording |
| `test("limits.json", file="run.pacap")` | A test. `ok` says whether all passed, `checks` holds each |

| Of a recording | Gives |
|---|---|
| `rec.samples(0, 0.5)` | `t`, `amps`, `volts` of this part. `nan` where there is no value |
| `rec.chunks()` | The same in pieces, for long files |
| `rec.blocks()` | The blocks of a recording of means |
| `rec.figures()` | Mean, peak, charge and more |

@@ mcp | Agents | Agents | reference
> An agent on the same computer can measure through the desktop app. This is off until you turn it on.

### Connect an agent
1. Open {Tools > Agent access...} and set **Read only** or **Control**.
2. Copy the command, `poweranalyzer mcp`, and add it as an MCP server in your agent.
  => A bar over the plot says who is connected.

### Its tools
| Tool | Values | Does |
|---|---|---|
| `status` | | Unit, output, settings, faults, newest reading, open recordings |
| `measure` | `seconds` up to 600, `quantity` | Mean, lowest, highest, charge and energy of the last seconds |
| `record` | `seconds` up to 25 | Records at the full rate and opens it in the app |
| `compare` | `a`, `b` | Two open recordings, and the change in percent |
| `set_voltage` | `volts`, 0 to 15 | With **Control** only |
| `set_limit` | `amps`, 0 to 3 | With **Control** only |

None of them switches the output on. **Disconnect** in the app ends the connection.
