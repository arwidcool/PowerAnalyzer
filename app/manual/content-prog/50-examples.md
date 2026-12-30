@@ ex-measure | Measure | Measure | howto
> Change the address, the voltage and the limit to yours. Each program leaves the output off.

### Sleep current and charge of a wake-up
```
import poweranalyzer

with poweranalyzer.connect("10.77.0.1") as pa:
    with pa.powered(3.3, current_limit=0.2):
        rec = pa.record(10, "sleep.pacap")

print("mean   %.2f uA" % (rec.mean_current * 1e6))
print("peak   %.2f mA" % (rec.max_current * 1e3))
print("charge %.3f mC" % (rec.charge * 1e3))
hours = 1.0 / rec.mean_current           # a cell of 1 Ah
print("1 Ah lasts %.0f days" % (hours / 24))
```

### Current at several voltages
```
import csv
import poweranalyzer

with poweranalyzer.connect("10.77.0.1") as pa, open("sweep.csv", "w", newline="") as f:
    out = csv.writer(f)
    out.writerow(["V", "A"])
    pa.send("APER 0.1")                  # each reading the mean of 100 ms
    with pa.powered(1.8, current_limit=0.1):
        for step in range(16):
            pa.voltage = 1.8 + step * 0.1
            pa.send("*OPC?")             # until the voltage stands
            volts, amps, _ = pa.measure()
            out.writerow([volts, amps])
            print(volts, amps, flush=True)
```

### Log for hours
```
import time
import poweranalyzer

with poweranalyzer.connect("10.77.0.1") as pa, pa.powered(3.3, current_limit=0.1):
    pa.send("APER 0.1")
    with open("log.csv", "a") as f:
        while not pa.faults():
            volts, amps, _ = pa.measure()
            f.write("%s,%.6f,%.9f\n" % (time.strftime("%H:%M:%S"), volts, amps))
            f.flush()
            time.sleep(1)
```
This takes a mean of 100 ms each second and misses what happens between. For every pulse, use `pa.record`.

@@ ex-source | Voltages, batteries, triggers | Source | howto
> The unit times these by itself, so a busy computer changes nothing.

### Dip in the supply
Does the device live through 100 ms at 2.4 V?
```
import poweranalyzer

steps = ["STEP,3.3,0.5,0,1,0", "STEP,2.4,0.5,0,0.1,0", "STEP,3.3,0.5,0,1,0"]

with poweranalyzer.connect("10.77.0.1") as pa:
    pa.current_limit = 0.5
    pa.send("SEQ:CLE")
    for s in steps:
        pa.send("SEQ:ADD " + s)
    pa.send("SEQ:STAT ON")
    pa.on()                              # the sequence starts with the output
    rec = pa.record(1.9, "dip.pacap")
    pa.off()
print("lowest %.3f V" % rec.min_voltage)
```
The voltage falls with about 21 V a second, so it takes some 45 ms to get there. A shorter dip does not reach the bottom. Look at the recording to see how low it came.

### Run from a tired battery
```
import poweranalyzer

curve = [3.0, 3.3, 3.45, 3.5, 3.55, 3.58, 3.6, 3.62, 3.65, 3.68, 3.7,
         3.73, 3.76, 3.8, 3.85, 3.9, 3.95, 4.0, 4.05, 4.12, 4.2]

with poweranalyzer.connect("10.77.0.1") as pa:
    pa.current_limit = 1
    pa.send("BATT:STAT OFF")
    pa.send("BATT:CURV " + ",".join("%.3f" % v for v in curve))
    pa.send("BATT:CAP 0.5")              # Ah
    pa.send("BATT:RES 0.4")              # ohm
    pa.send("BATT:CUT 3.0")
    pa.send("BATT:SOC 15")               # percent
    pa.send("BATT:STAT ON")
    with pa.powered():
        rec = pa.record(20, "battery.pacap")
    pa.send("BATT:STAT OFF")
print("lowest %.3f V at %.0f mA" % (rec.min_voltage, rec.max_current * 1000))
```

### Pulse for an oscilloscope
```
pa.send("TRIG:PULS 0,0.0001")            # at once, 100 us wide
pa.send("TRIG:PORT OUT")
pa.send("TRIG:WHEN ON")                  # when the output goes on
pa.on()
```

@@ ex-bus | Talk to a part | Buses | howto
> Power a sensor, set it up over I2C and see what each mode draws, all from one program.

### Current of a sensor in two modes
Connect SDA to D4, SCL to D5, ground to ground and the supply of the sensor to VCC_EXT too. This is for a sensor at address 104 whose register 107 puts it to sleep with `40` and wakes it with `00`. Take the values from the datasheet of yours.

```
import time
import poweranalyzer

ADDRESS, REGISTER = 104, "6B"

with poweranalyzer.connect("10.77.0.1") as pa:
    with pa.powered(3.3, current_limit=0.05):
        pa.send("DIG:ENAB ON")
        pa.send("DIG:MODE I2C")
        pa.send("DIG:I2C:CONF 400000")
        print("found", pa.send("DIG:I2C:SCAN?"))
        for name, value in (("awake", "00"), ("asleep", "40")):
            pa.send("DIG:I2C:WRIT %d,%s%s" % (ADDRESS, REGISTER, value))
            time.sleep(0.5)
            print(name, "%.1f uA" % (pa.record(2).mean_current * 1e6))
        pa.send("DIG:MODE OFF")
        pa.send("DIG:ENAB OFF")
```
The pull-ups of the port sit on VCC_EXT. Their current counts when VCC_EXT comes from the output.

### Send a command over UART and read the answer
```
import time

pa.send("DIG:ENAB ON")
pa.send("DIG:MODE UART")
pa.send("DIG:UART:CONF 115200,8,N,1")
pa.send("DIG:UART:WRIT " + b"AT\r\n".hex())
time.sleep(0.2)
lost, wrong, data = pa.send("DIG:UART:READ?").split(",")
print(bytes.fromhex(data))
```
