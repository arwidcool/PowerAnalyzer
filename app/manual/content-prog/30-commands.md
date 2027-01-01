@@ c-output | Output commands | Output | reference
> The voltage, the limit, the relays and what happens at the limit.

%gen cmds output

### Order
The limit comes first. Without one, `OUTP ON` is refused with *"set CURR first"*.

```
CURR:LIM 0.5
VOLT 5
OUTP ON
```

### At the limit
| Mode | The unit |
|---|---|
| `HOLD` | Holds the current at the limit |
| `FOLD` | Drops to 100 mA in a short, and tries the limit once a second |
| `TRIP` | Switches off after `CURR:LIM:DEL` |

@@ c-measure | Measurement commands | Measure | reference
> Readings, the three ranges and the sampling behind them.

%gen cmds measure

### Fix a range
`CURR:RANG` takes the current you expect and keeps the range that fits it.

| You send | Range |
|---|---|
| up to 0.6 mA | Low |
| up to 60 mA | Mid |
| more | High |

Low and Mid are refused while more current flows than they carry. A fixed range that is too small gives `9.9E+37`. `CURR:RANG:AUTO ON` lets the unit pick again.

@@ c-protect | Protection commands | Protection | reference
> Trips, ceilings and faults.

%gen cmds protect

A ceiling holds for every program, the app and the keys. The voltage and the limit cannot go over it.

### After a trip
The output stays off until the fault is cleared.

```
SYST:FAUL?                  ask what it was
SYST:FAUL:CLE
OUTP ON
```

@@ c-source | Battery and sequence commands | Battery, sequence | reference
> The output can follow a battery, or play a list of steps timed by the unit.

%gen cmds seq

### Battery
1. Set the curve, the capacity, the resistance and the charge.
2. Send `BATT:STAT ON`, then `OUTP ON`.
  => `BATT?` shows the charge fall as your device draws current.

The curve has 21 voltages from empty to full, 5 % apart, none lower than the one before. The capacity, the resistance and the cut-off can change only while it is off. A `VOLT` command ends the battery.

### Sequence
A step is `shape, voltage, limit, ramp, hold, stop current`, 256 at most. Times are in seconds, in steps of 100 µs, up to 10 h.

| Shape | Ramp | Hold | The output |
|---|---|---|---|
| `STEP`, `HOLD` | 0 | Time to stay | Goes to the voltage at once |
| `RAMP` | Time to get there | Time to stay | Moves evenly to the voltage |
| `SIN`, `SQU` | One period, 1 ms or more | How long in all | Swings between the voltage before and this one |

The stop current ends the sequence with the output off when more flows. 0 leaves it out.

```
SEQ:CLE
SEQ:ADD STEP,3.3,0.5,0,1,0
SEQ:ADD RAMP,1.8,0.5,2,1,0
SEQ:ADD SIN,2.2,0.5,0.01,5,0
SEQ:REP 3
SEQ:STAT ON
OUTP ON
```
Started with the output off, it waits for `OUTP ON`. The output is off when it ends. `OUTP OFF` stops it.

@@ c-trig | Trigger commands | Trigger | reference
> The trigger terminal takes a pulse in, or gives one out.

%gen cmds trig

### Pulse out
```
TRIG:PULS 0,0.0001          no delay, 100 µs wide
TRIG:PORT OUT
TRIG:WHEN ON                a pulse when the output goes on
```
`*TRG` sends one at any time. Delay and width go up to 100 ms, the shortest pulse is 3 µs.

### Pulse in
```
TRIG:PORT IN
TRIG:EDGE RISE
TRIG:ACT ON                 a pulse switches the output on
```

`TRIG:EVEN?` gives the times as sample numbers. They are the numbers of the sample stream, 1,000,000 a second.

@@ c-logic | Logic port commands | Logic port | reference
> Eight lines, each an input or an output.

![hw-contacts](The logic port among the front connectors.){w=150}

%gen cmds logic

### Before you use it
1. Connect ground, and 3.3 to 5.5 V from your board to VCC_EXT.
2. Send `DIG:ENAB ON`.

!caution Two outputs on one wire. | A line set as an output must not meet an output of your board.

### Set lines
Each line is one bit: D0 is 1, D1 is 2, D2 is 4, up to D7 with 128. Set the level first, then the direction. The line then never starts at the wrong level.

```
DIG:OUTP 1,1                D0 high
DIG:DIR 1                   D0 is an output
DIG:PULS 0,500              D0 low for 500 µs
DIG:LEV?                    all eight levels
```

`DIG:OUTP` changes only the lines named in its mask. Every line is an input again after a restart, a fault and `*RST`.

@@ c-bus | UART, SPI and I2C commands | Buses | reference
> The unit talks to a part on the logic port, one bus at a time.

%gen cmds bus

### Lines of each bus
| Bus | Lines | Speed |
|---|---|---|
| **SPI** | D0 CS, D1 SCK, D2 MISO, D3 MOSI | 781.25 kHz to 50 MHz |
| **I2C** | D4 SDA, D5 SCL | 10 kHz to 1 MHz |
| **UART** | D6 TX, out of the unit. D7 RX, into it | 3100 baud to 12.5 Mbaud |

One command carries 264 bytes at most. The unit makes the speed that is nearest to yours. Ask with `?` for the real one.

### UART
```
DIG:MODE UART
DIG:UART:CONF 115200,8,N,1
DIG:UART:WRIT 41540D0A      AT, carriage return, line feed
DIG:UART:READ?              0,0,4F4B0D0A
```
Read often. 4096 bytes wait in the unit, and more are lost and counted.

### SPI
```
DIG:MODE SPI
DIG:SPI:CONF 1000000,0,MSB,LOW
DIG:SPI:TRAN? 9F000000      00EF4018
```
SPI sends and reads at the same time. Add bytes of 00 for those you want back. With `NONE` the unit leaves CS alone.

### I2C
```
DIG:MODE I2C
DIG:I2C:CONF 400000
DIG:I2C:SCAN?               60,104
DIG:I2C:WRIT 104,6B00       two bytes to address 104
DIG:I2C:WRRD? 104,1,75      write 75, then read one byte
```
Addresses have 7 bits, decimal or with `0x`.

@@ c-cal | Zero and calibration commands | Calibration | reference
> Zero is quick and safe. Calibration needs a multimeter and takes care.

%gen cmds cal

!warning Up to 15 V at the output. | `CURR:CAL` drives the output to 15 V for 4 minutes. Take your device off first.

### Zero
```
OUTP OFF
CURR:ZERO
CURR:ZERO?                  1 while it runs, 0 when done
```
With the output on, `CURR:ZERO` makes the current that flows now read 0. `CURR:ZERO:CLE` takes that back.

### Calibrate a point
`CAL:POIN` works in two parts: the item and the point make the unit take its own reading, then the same with the value of your meter. Items `VSET`, `LDO`, `ADS0` and `ADS1` take V, the others A. Each has two points, `ISET` has five.

```
OUTP ON
CAL:POIN VSET,1             the unit sets and reads
CAL:STAT?                   2 in front: it waits for the meter
CAL:POIN VSET,1,1.00012     what your meter shows
```
Nothing is kept until `CAL:SAVE`.

### Guided calibration
What the app uses in {Instrument > Calibrate...}. The unit knows the points, tests the wires and refuses a wrong value.

| Command | Does |
|---|---|
| `CAL:GUID:STAR VOLT,FEW` | Turns the output off and begins a part. `FEW` points to type, `MANY` for a connected meter, `CHEC` only compares |
| `CAL:GUID:STAR LOW,FEW,10000,0.25` | `LOW`, `MID`, `HIGH` and `LIM` need the ohms and watts of the resistor. 0 ohms is an electronic load, for `MID` and `HIGH` |
| `CAL:GUID:NEXT` | The wires are ready |
| `CAL:GUID:TAKE` | Begins the mean of the unit anew, before a connected meter reads |
| `CAL:GUID:VAL 4.99872` | The value of the meter, in V or A, with all its decimals. Volts may follow the amps |
| `CAL:GUID:SKIP`, `CAL:GUID:BACK` | Leaves the point out, one point back |
| `CAL:GUID:APPL` | Uses the new values, not saved yet |
| `CAL:GUID:SAVE`, `CAL:GUID:ABOR` | Keeps them, or puts the old ones back |
| `CAL:GUID:STAT?` | State, part, point, points, left out, set V, set A, unit V, unit A, seconds left, seconds of the mean, 1 when not saved, note |
| `CAL:GUID:POIN? 1` | A point: state, set V, set A, meter, volts of the meter, unit before, unit after |
| `CAL:GUID:DATA? 0` | `"PACAL1"`, unit, blocks, bytes, checksum. `DATA? 1` and up give the blocks |
| `CAL:GUID:DATA 1,<hex>` | Puts a block back. After the last one: `DATA 0,<unit>,<bytes>,<checksum>` |

Parts in their order: `VOLT`, `FINE`, `ZERO`, `LOW`, `MID`, `HIGH`, `LIM`. `FINE`, `ZERO` and `LIM` read no meter. Send `APPL` after each part and `SAVE` at the end.

| State | Send |
|---|---|
| `WIRE` | The output is off. Connect the wires, then `NEXT`. Note `OFF`: only the meter, in `ZERO` nothing. Note `ON`: the load too |
| `MOVE`, `RUN`, `SAVE` | Nothing. The unit works |
| `SET` | Nothing. Set the electronic load to the set A |
| `TEST`, `READ` | `VAL` |
| `DONE` | `APPL` |
| `IDLE` | `STAR`, or `SAVE` |

```
CAL:GUID:STAR VOLT,FEW
CAL:GUID:NEXT
CAL:GUID:STAT?              READ,VOLT,1,10,0,0.100,...
CAL:GUID:VAL 0.10021        then the other points
CAL:GUID:APPL
CAL:GUID:SAVE
```

Send one of them every 90 seconds at least. Else the unit turns its output off and puts the old calibration back.

@@ c-system | System commands | System | reference
> The network, the clock, the display, the card and the state of the hardware.

%gen cmds system

!caution All settings are lost. | `SYST:FACT` sets everything back and restarts. The calibration stays.

### Bits of SYST:HARD?
| Bit | Value | Means |
|---|---|---|
| 0 | 1 | Pre-regulator on |
| 1 | 2 | Pre-regulator good |
| 2 | 4 | Output stage on |
| 3 | 8 | Output relay closed |
| 4 | 16 | Discharge relay closed |
| 5 | 32 | Discharge transistor on |
| 6 | 64 | Range set by the processor |
| 7 | 128 | 2.5 V reference on |
| 8 | 256 | DC input good |
| 9 | 512 | USB-C power good |
| 10 | 1024 | USB-B cable in |
| 11 | 2048 | Charge pump on |
| 12 | 4096 | Low shunt bridged |
| 13 | 8192 | Mid shunt bridged |
| 14 | 16384 | Current limit set |
| 15 | 32768 | Heat limit at work |
| 16 | 65536 | Remote sense on |
| 17 | 131072 | Sense wires in use |
| 18 | 262144 | Auto discharge on |
| 19 | 524288 | Sampling |
| 20 | 1048576 | Sense wires not connected, the posts are in use |

### Bits of SYST:PAN?
| Value | Means |
|---|---|
| 1 | Input good |
| 2 | Fan does not turn |
| 4 | No temperature sensor |
| 128 | The values are fresh |

### Set a fixed address
```
SYST:COMM:LAN:ADDR "192.168.1.50"
SYST:COMM:LAN:MASK "255.255.255.0"
```
The address turns DHCP off. The mask can be set after it. The connection ends when it changes. `SYST:COMM:LAN:DHCP ON` goes back to the router.

@@ c-common | Common and status commands | Common | reference
> The commands every SCPI instrument has.

%gen cmds common

### What *RST sets
| Setting | After `*RST` |
|---|---|
| Output | Off |
| Voltage and current limit | 0 V, and no limit set. Send both again |
| At the limit | `HOLD` |
| Range | Auto |
| Over-voltage and over-current trip | 16 V, 3.3 A after 5 ms |
| Short guard, heat limit | On, 5 W |
| Remote sense, discharge, battery, sequence | Off |
| Output relay | Auto |
| Trigger port | Off, rising edge, no action, nothing sends a pulse. Pulse of 10 µs without delay |
| Logic port | Every line an input, no bus, not listening |
| Measuring time of this connection | 10 ms |

The ceilings, the network and the calibration stay.

@@ c-all | Every command, A to Z | A to Z | lookup
> Short forms. The page behind each has its values and answers.

%gen all commands
