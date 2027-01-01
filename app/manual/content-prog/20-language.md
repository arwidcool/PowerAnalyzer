@@ lines | Lines and values | Lines | reference
> The unit follows SCPI 1999 and the common commands of IEEE 488.2.

### Lines and answers
- A line ends with a line feed. A carriage return before it does no harm.
- A line holds up to 575 characters, an answer up to 1023.
- A question gets one line back. A command gets nothing back.
- Several commands go on one line with a semicolon between. Their answers come on one line, also with semicolons.

```
VOLT?;CURR:LIM?             3.300000;0.100000
```

### Short and long words
Capitals are the short form. Use the short or the long one, in capitals or small letters. `VOLT`, `VOLTAGE` and `volt` are the same, `VOLTA` is an error. Parts in [ ] can be left out.

After a semicolon the next command starts where the one before ended. A colon in front starts from the top.

```
TRIG:PORT OUT;WHEN ON       the same as TRIG:PORT OUT;:TRIG:WHEN ON
```

### Numbers
| You can send | Example |
|---|---|
| A plain number, in V, A, W or s | `CURR:LIM 0.1` |
| An exponent | `CURR:LIM 1e-1` |
| A suffix with m, u, n or k | `CURR:LIM 100 mA`, `VOLT 3300 mV` |
| The ends of the range | `VOLT MIN`, `VOLT MAX`, `VOLT DEF` |
| On and off | `ON`, `OFF`, `1`, `0` |

A question with `MIN`, `MAX` or `DEF` gives that value and changes nothing: `VOLT? MAX`.

The logic port takes whole numbers, `0x` in front for hex, and bytes as pairs of hex digits: `DIG:UART:WRIT 48656C6C6F`.

### Special values
| Answer | Means |
|---|---|
| `9.9E+37` | Over range |
| `9.91E+37` | Not a number: there is no value |

@@ waiting | Waiting for the output | Waiting | explanation
> Some commands take time. The unit holds the next command of the same connection until they are done, so a program needs no pauses of its own.

### Commands that wait
| Command | The next one runs |
|---|---|
| `OUTP ON` | When the output is on, or has refused |
| `MEAS?` and `READ?` | After the measuring time, 10 ms at first. See `APER` |
| `*OPC?` | When the output is on and stands at its voltage. Answers `1` |
| `*WAI` | The same, without an answer |
| `DIG:SPI:TRAN?`, `DIG:I2C` commands | When the transfer has ended |
| `MMEM:CAT?`, `SYST:FACT` | When the card or the memory is done |

Give your connection a timeout of 10 s.

### After a change of voltage
```
VOLT 5
*WAI
MEAS:CURR?
```
The voltage rises within milliseconds and falls with about 21 V a second. The capacitor of the unit settles for some seconds after it. For currents under a few microamperes, wait for that too.

### Measuring time
`APER` sets how long one `MEAS?` takes the mean of. Longer is quieter. Each connection has its own, and it starts at 10 ms.

```
APER 0.1                    100 ms, the longest
MEAS:CURR?
```

@@ errors | Errors | Errors | reference
> A command that is refused changes nothing and puts an error in the queue. Ask for it, or it goes unseen.

### The queue
`SYST:ERR?` gives the oldest error and removes it. `0,"No error"` means that the queue is empty. It keeps 8. `SYST:ERR:ALL?` gives all of them, `*CLS` empties it.

A question that is refused gives no answer. Ask for the status in the same line, then there is always one:

```
VOLT? 99;*STB?              4      the 4 says that an error waits
SYST:ERR?                   -222,"Data out of range"
```

### Reasons
Where it helps, the reason follows the words of the error:

| Error | Reason | Do this |
|---|---|---|
| -221 | set CURR first | Set the current limit before `OUTP ON` |
| -221 | output relay set to open | `OUTP:REL AUTO` |
| -221 | output off | `OUTP:REL CLOS` needs the output on |
| -221 | set voltage over the ceiling | Lower the voltage, or raise `VOLT:MAX` |
| -221 | current limit over the ceiling | Lower the limit, or raise `CURR:MAX` |
| -221 | lower the voltage first | `VOLT:MAX` cannot go under the set voltage |
| -221 | battery on, sequence on | Stop it first, `BATT:STAT OFF` or `SEQ:STAT OFF` |
| -221 | no steps, a step is over the voltage ceiling | Add steps, or change them, before `SEQ:STAT ON` |
| -221 | sweep running | The sweep of the display runs. Stop it there |
| -221 | current too high for this range | Pick a higher range |
| -221 | output not settled | `*WAI`, then again |
| -221 | calibrating | Wait for it, or `CURR:CAL:ABOR` |
| -221 | mode is not UART | Set `DIG:MODE` |
| -221 | the bus uses this pin | `DIG:MODE OFF`, or another line |
| -365 | Port is off | `DIG:ENAB ON` |
| -365 | No answer from 0x3C | Check the address, the wires and VCC_EXT |
| -365 | Bus held low | `DIG:I2C:FREE` |
| -200 | turned off by a protection | `SYST:FAUL?` names it. Comes after `OUTP ON` |

### Error numbers
%gen scpi errors

@@ statusreg | Status registers | Status | reference
> For programs that watch the unit through a status byte. Most programs do well with `SYST:ERR?` and `SYST:FAUL?`.

### Status byte
`*STB?` reads it.
| Bit | Value | Set when |
|---|---|---|
| 2 | 4 | An error is in the queue |
| 3 | 8 | A questionable event is on that its mask lets through |
| 4 | 16 | An answer waits |
| 5 | 32 | A standard event is on that its mask lets through |
| 6 | 64 | The unit asks for service |
| 7 | 128 | An operation event is on that its mask lets through |

### Standard events
`*ESR?` reads and clears them, `*ESE` is the mask.
| Bit | Value | Set when |
|---|---|---|
| 0 | 1 | `*OPC` is done |
| 2 | 4 | A question went wrong, -400 and on |
| 3 | 8 | A device error, -300 and on |
| 4 | 16 | A command could not be done, -200 and on |
| 5 | 32 | A command could not be read, -100 and on |
| 7 | 128 | The connection is new |

### Operation
`STAT:OPER?` holds what happened, `STAT:OPER:COND?` what is now.
| Bit | Value | Means |
|---|---|---|
| 8 | 256 | The output is on |
| 9 | 512 | Sampling runs |

### Questionable
`STAT:QUES?` holds what happened, `STAT:QUES:COND?` what is now.
| Bit | Value | Means |
|---|---|---|
| 0 | 1 | Over-voltage trip |
| 1 | 2 | Over-current trip, or switched off at the limit |
| 3 | 8 | The heat limit lowers the current |
| 9 | 512 | Any other fault. `SYST:FAUL?` names it |

### Service request
Over HiSLIP the unit can call. This asks for a call at a trip or a fault:

```
*CLS
STAT:QUES:ENAB 515          1 + 2 + 512
*SRE 8                      questionable events
```
