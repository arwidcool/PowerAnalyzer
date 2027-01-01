# poweranalyzer

Control the PowerAnalyzer from Python over the network. Nothing else to install.
Python 3.9 or newer.

## Install

    pip install .

## First example

    import poweranalyzer

    with poweranalyzer.connect("192.168.1.50") as pa:
        pa.voltage = 3.3
        pa.current_limit = 0.1
        with pa.powered():                  # off after the block, also on an error
            print(pa.measure())             # volts, amps, watts
            rec = pa.record(5, "run.pacap") # without a name: in memory
        print(rec.mean_current, rec.min_current, rec.max_current)
        print(rec.charge, rec.energy)       # C, J

Every call, with examples: [programming manual](../docs/manuals/PowerAnalyzer-Programming-Manual.pdf).

| Call | Does |
|---|---|
| `pa.voltage`, `pa.current_limit` | read or set |
| `pa.range` | "auto", "low", "mid", "high" |
| `pa.on()`, `pa.off()`, `pa.output` | output |
| `pa.measure()` | volts, amps, watts |
| `pa.faults()`, `pa.clear_faults()` | faults |
| `pa.record(seconds, path)` | every sample |
| `pa.send(line)` | any SCPI line |
| `poweranalyzer.load(path)` | open a recording |

A value over the unit's limits raises `UnitError` with the unit's answer.

A figure raises `RecordingError` when samples are lost, over range or missing.
`rec.figures()` gives the raw figures and `rec.problems` says why.
`rec.samples()` gives time, amps and volts, and numpy reads them.

## Connect a multimeter

    python -m poweranalyzer.meter 192.168.1.50

Opens the unit's page on `http://localhost:8890`, where **Instrument > Calibrate...** can read your meter.
Serial ports need `pyserial`, VISA needs `pyvisa`.

## pytest

    def test_sleep_current(pa):
        pa.voltage = 3.3
        pa.current_limit = 0.1
        pa.on()
        assert pa.record(5).mean_current < 5e-6

    pytest --pa-unit 192.168.1.50

Or set `PA_UNIT`. The output is off after each test, also after an error.
A test fails at the start when the output is already on.

## Folders

| Path | What |
|---|---|
| `poweranalyzer/` | The package: commands, sample stream, recordings, multimeter helper, pytest plugin |
| `tests/` | Tests against a stand-in unit |
| `check_unit.py` | Runs every call once on a unit with nothing connected: `python -u check_unit.py 192.168.1.50` |

Tests of the package, run in this folder. They need no unit:

```
python -m unittest discover -s tests
```

The unit serves the same interfaces on Ethernet and USB, see [the app](../app/README.md).
