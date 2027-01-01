@@ stream | Stream format | Stream | reference
> Connect to port 5026 and frames come, one after the other, until you close. You send nothing. All numbers are little-endian.

!tip The package reads it. | `pa.record` and `rec.blocks()` of the Python package do all of this part. Read on when you write a reader in another language.

### A frame
| Part | Size | Holds |
|---|---|---|
| Header | Bytes 6 and 7 of the header say how long it is | The table below |
| Codes | 2 bytes for each sample | The value of the converter, 0 to 65535 |
| Flags | 1 byte for each sample | What the sample is |
| Logic | 1 byte for two samples, only while the port listens | The eight lines, D0 is bit 0 |

A full frame has 2048 samples. While sampling is off, a header comes alone every 100 ms with a count of 0. Take the places of the codes and the flags from the header, because it can grow.

### Header
| Byte | Type | Name | Means |
|---|---|---|---|
| 0 | 4 bytes | `magic` | `PAS1` |
| 4 | u16 | `proto` | Version of the format |
| 6 | u16 | `hdrBytes` | Length of the header |
| 8 | u32 | `frameBytes` | Length of the frame |
| 12 | u32 | `seq` | One more with each frame |
| 16 | u32 | `run` | One more with each start of the sampling |
| 20 | u32 | `first` | Number of the first sample in this run |
| 24 | u16 | `count` | Samples in the frame |
| 26 | u16 | `flags` | The table below |
| 28 | u32 | `lostGap` | Samples lost before this frame |
| 32 | u32 | `lostTotal` | Samples lost since you connected |
| 36 | u32 | `acqDrops` | Samples the unit left out itself |
| 40 | u32 | `sps` | Samples a second, voltage and current together |
| 44 | u32 | `tUs` | Clock of the unit, µs |
| 48 | u8 | `lag` | For the app |
| 49 | i24 | `g24` | Correction, takes turns. See <<convert#Correction>> |
| 52 | u32 | `codesOff` | Where the codes start |
| 56 | u32 | `flagsOff` | Where the flags start |
| 60 | i32 | `corrNa` | Correction, nA |
| 64 | 6 x i32 | `ends` | Correction of Mid and High |
| 88 | u16 | `moveAt` | For the app |
| 90 | u16 | `relays` | The output relay, see below. 0: not told |

### Flags of a frame
| Value | Means |
|---|---|
| 1, 2 | Range at the start: 0 Low, 1 Mid, 2 High |
| 4 | The posts are not connected. Take 0 V and 0 A |
| 8 | The current of the unit's own capacitor is still in the samples |
| 16 | The output is on |
| 32 | The frame before this one was damaged. Drop it |
| 64 | The correction is valid |
| 128 | The set voltage moves in this frame |
| High byte | Lines that the logic bytes hold. 0: no logic bytes |

### Output relay
| Bits of `relays` | Means |
|---|---|
| 13 | The unit tells the state of the relay |
| 14 | Closed at the end of the frame |
| 11 | It changed in this frame |
| 0 to 10 | The sample at which it changed |

While the relay is open nothing is at the posts. Take 0 V and 0 A.

### Flag of a sample
| Bits | Means |
|---|---|
| 0 to 2 | 0 current in Low, 1 in Mid, 2 in High, 3 voltage |
| 4, 5 | 0 valid. Anything else: leave the value out |
| 3, 6, 7 | A pause before this sample. Bit 3 is 1 µs, bit 6 is 2 µs, bit 7 is 4 µs |

### Keep up
The unit holds about 20 ms. A program that reads too slowly loses samples, and `lostGap` counts them. Read in a thread of its own, write to a file, and work the values out later. Give the socket a large receive buffer before you connect, 8 MB for example.

@@ convert | From codes to amperes | Conversion | reference
> The codes are raw. The header carries the calibration of the unit, so a saved stream corrects itself.

### Nominal values
| Value | Formula |
|---|---|
| Voltage, V | `code * 2.5 / 65536 / 0.153976` |
| Current, A | `(code * 2.5 / 65536 - 0.05008) / G` |

`G` is 4000 in Low, 40 in Mid and 0.4 in High. A code of 65535 is over range. A code under 107 in Low or Mid is under it. Neither has a value.

### Correction
`g24` holds another value in each frame. Collect them all, which takes 16 frames.

| `seq` | `g24` is | Unit |
|---|---|---|
| Odd | To add to the voltage | µV |
| Even, `(seq >> 1) & 7` is 0, 1, 2 | Gain of Low, Mid, High: `gain = 1 + g24 / 2^24` | |
| 3, 4 | Used with a zero taken while the output was on | |
| 5 | Bend of High, in full: `knee` | µA |
| 6 | Current from which the bend is full: `kneeAt` | µA |
| 7 | The unit's own capacitor, `C` | nF |

Then, for each current sample:

```
I = nominal * gain[range] + corrNa * 1e-9
if range is Mid or High:
    I += value of ends at the present voltage
if range is High:
    I += knee * clamp(I / kneeAt, 0, 1)
if flag 8 is set:
    I -= 1.056 * C * (change of the voltage per second)
```

`ends` holds six numbers: the lowest and the highest voltage of the frame in µV, then what Mid adds at each in nA, then what High adds at each in nA. Between them it is a straight line. Is `corrNa` -2147483648, the current has no value.

### Mean of two
The app and the figures of this manual take the mean of two current samples as one value: 800,000 samples become 400,000 values a second.
