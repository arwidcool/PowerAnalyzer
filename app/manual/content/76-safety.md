@@ safety | Care, safety and limits | Safety | reference
> What the unit protects, what it cannot protect, and what it does not do. Read it once before you connect something that matters.

### Before you connect a device
1. Make sure the output is off.
2. Set the current limit a little over the highest current the device takes.
3. Set the voltage, and check the figure beside **Set**.
4. For a device that must not see a wrong value, type its name, **Max voltage** and **Max current** under **Unit**.
5. Connect plus to plus and minus to minus, then switch on.

!warning Not isolated. | The black post, USB-B ground, logic ground and trigger ground are one. With USB connected, the black post is at your computer's ground. Do not connect it to a point at another voltage.

### Never do this
| Do not | Why |
|---|---|
| Feed voltage or current into the output posts | The unit only sources. It is no electronic load and cannot take current |
| Connect another supply across the posts | The same. The unit cannot absorb it |
| Leave a battery on the posts and press **Discharge now**, or have **Auto discharge** on | The unit puts 94 Ω across the battery |
| Connect a device with plus and minus swapped | Your device can be damaged, check with a meter |
| Swap plus and minus on the DC input | Check with a meter before you switch on |
| Put a motor or a charged pack that pushes current back on the output | The unit sources only. It does not read or stop current flowing into it |
| Drive the logic lines without your board's supply on **VCC_EXT** | The lines need 3.3 to 5.5 V there |
| Put more than 10.8 V, either way, on the trigger terminal | Designed limit |
| Use a supply over 25.5 V on the DC input | The surge clamp starts at about 26 V |
| Put more than 5.5 V on **VCC_EXT**, or a logic line above VCC_EXT | Over the designed range |
| Use a computer on USB-B and a debugger on the header at once | They share two wires |
| Cover the case or stand it on soft cloth | The output stage and its heatsink get warm |

### What protects you
| Protection | What it does |
|---|---|
| **Current limit** | Holds the current, folds back or switches off, as you choose |
| **Over-voltage trip** | Output and relay off above the value |
| **Over-current trip** | Output and relay off above the value, after the delay |
| **Short guard** | Off when the current stays over the limit |
| **LDO power limit** | Holds the heat in the output stage at 1 to 5 W |
| **Device limits** | No value above the limits of the device is taken |
| **Watchdog** | Output off when the firmware stops |
| **At every start** | The output is off |

### What it cannot do
- When a load is switched on hard, the current can pass the limit for up to about a millisecond.
- The unit's own 44 µF at the output is charged to the set voltage. A device connected to a live output takes that charge at once. Connect with the output off.
- Under a short circuit a limit of 2 or 3 A is lowered to about 1 A, to hold the heat in the output stage at 5 W.
- It does not sink current. A capacitor in your device stays charged until **Discharge now** or the device uses it.
- For the lowest currents, wait some seconds after changing the voltage.
- A charged capacitor on the posts can trip the over-voltage protection at start. Discharge it, or connect the sense wires.
- A range change can move the output by some millivolts, about 17 mV for under 0.5 ms with 10 mA pulses.
- At a range change a few samples, under 0.1 ms, are not measured. The app draws a straight line there.
- There is no password. Anyone on the same network can set the voltage and switch the output on. Use **Voltage ceiling** and **Current ceiling**.
- It comes without a calibration certificate and without EMC or safety approval.

### Care
- Keep it dry, and clean it with a dry or slightly damp cloth.
- Give it free air. The heatsink gets hot at full load.
- Warm it up for 20 minutes before a current calibration.
- Leave the microSD card in. It holds the web app and the fonts.

!warning Mains voltage in the full instrument. | Unplug it before you open the case. Only a person qualified for mains wiring works on the module and the inlet.
