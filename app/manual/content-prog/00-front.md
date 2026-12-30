@@ pgabout | About this manual | About | front
> This manual is for programs that drive PowerAnalyzer: every command with its values and its answer, the Python package, the stream of samples and the command line.

%gen manuals

<div class="doors">
<div class="door"><div class="q"><span>New here</span>I want a first reading.</div><div class="go"><div><<pgfirst::First reading>></div><div><<ways::Ways in>></div><div><<py-start::Python package>></div></div></div>
<div class="door"><div class="q"><span>Lab software</span>I use VISA.</div><div class="go"><div><<visa::VISA>></div><div><<waiting::Waiting for the output>></div><div><<statusreg::Status registers>></div></div></div>
<div class="door"><div class="q"><span>Looking up</span>I need one command.</div><div class="go"><div><<c-all::Every command, A to Z>></div><div><<errors::Errors>></div></div></div>
<div class="door"><div class="q"><span>Copying</span>I want a program to start from.</div><div class="go"><div><<ex-measure::Measure>></div><div><<ex-source::Voltages, batteries, triggers>></div><div><<ex-bus::Talk to a part>></div></div></div>
<div class="door"><div class="q"><span>Every sample</span>I want the raw stream.</div><div class="go"><div><<py-rec::Recordings in Python>></div><div><<stream::Stream format>></div></div></div>
</div>

### Signs in this manual
| You see | It means |
|---|---|
| `VOLT 3.3` | Typed as it stands |
| `VOLT` and ? | The command sets, and with a question mark it asks |
| [ ] | This part of a command can be left out |
| `<address>` | Put the address of your unit here |
| `# text` | A note in Python. It is not sent |

@@ pgfirst | First reading | First reading | front
> Five minutes from the cable to a current.

!warning The output is live. | A program switches real voltage on. Set the current limit first, and take batteries and other supplies off your device.

1. Connect **USB-B** or **Ethernet** and switch the unit on.
2. Find the address. Over USB it is `10.77.0.1`. Over Ethernet the display shows it.
3. Install the Python package, see <<py-start#Install>>.
4. Run this, with your address:

```
import poweranalyzer

with poweranalyzer.connect("10.77.0.1") as pa:
    print(pa.identify())
    pa.current_limit = 0.1               # 100 mA, before the output goes on
    pa.voltage = 3.3
    with pa.powered():                   # off after the block, also on an error
        volts, amps, watts = pa.measure()
        print(volts, "V", amps, "A", watts, "W")
```

The same without Python, line by line over the socket:

```
*IDN?
CURR:LIM 0.1
VOLT 3.3
OUTP ON
MEAS?
OUTP OFF
SYST:ERR?
```
