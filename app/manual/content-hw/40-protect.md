@@ protect | What protects you | Protection | reference
> What each protection watches, what it does, and how to set it.

### The protections
| Protection | Watches | Then | Setting |
|---|---|---|---|
| **Current limit** | The current, all the time | Hold, fold back or turn off | 0 to 3 A |
| **Over-voltage trip** | The output voltage | Output and relay off | 0.1 to 16 V, at first 16 V |
| **Voltage window** | The output more than 0.5 V and 3 % over the set voltage | Output and relay off | Always on |
| **Over-current trip** | The current, after a delay | Output and relay off | 1 mA to 3.3 A, delay 0 to 1 s, at first 3.3 A and 5 ms |
| **Short guard** | A current that stays over the limit | Output and relay off | On, off |
| **Heat limit** | Heat in the output stage at low voltage | Lowers the current limit | 1 to 5 W of heat, see <<area#Heat at low voltage>> |
| **Supply** | The input under 17 V | Output off | Always on |
| **Remote sense check** | More than 1 V lost in the leads | Back to the own posts | With **Remote sense** |
| **Watchdog** | The unit's own program | Output off when it stops | Always on |
| **Start** | | The output is off | Always |

The current limit works in hardware. The trips are decided by the program from the samples. A mechanical relay then opens, which takes some milliseconds.

### Ceilings and device limits
| Limit | Does |
|---|---|
| **Voltage ceiling**, **Current ceiling** | The highest values anyone can set, also a program |
| **Max voltage**, **Max current** | In the app, for a device you gave a name |

### Set a trip
%full
1. Press SETUP, then LIMITS.
2. Turn the knob to the row and push it.
3. Type the value and press **ENTER**.
%end
%solo
1. Choose {Instrument > Settings...} in the app and open the page **Protection**.
2. Type the value.
3. Press **Save**.
%end

Set the over-voltage trip a little over the highest voltage your device may see, and at least 0.6 V over the set voltage.

### After a trip
1. Read the fault. The code and its cause are in <<faultlist>>.
2. Remove the cause.
3. Press [[full:**CLEAR FAULT** under SETUP, LIMITS, or ]]**Clear fault** in the app.
  => The fault is gone. The output stays off.
4. Turn the output on.

### What they cannot do
- They do not replace a fuse in a high energy circuit.
- They do not protect against current fed into the posts.
- A trip takes time. A device that dies within a millisecond needs its own protection.

@@ faultlist | Every fault | Faults | lookup
> A fault has a name and a code. It is shown [[full:on the display and ]]in the app, and in the answer to the SCPI command `SYST:FAUL?`.

### Faults that switch the output off
%gen faults-off

### Faults that leave the output on
%gen faults-on

### Codes under 32
A step of the start checks failed. Switch the unit off, wait 30 s and start it with nothing connected but the supply. If the code comes back, the unit needs repair.

%full
### Messages on the display
| It says | Do this |
|---|---|
| *"Turn the output off first"* | Press **OUTPUT** |
| *"Clear the fault first"* | Read it, remove the cause, press CLEAR |
| *"Stop the sequence first"* | **STOP** on the page SEQ |
| *"Busy, try again"* | Another program changed something. Try once more |
| *"Weak charger. Use 20 V 3 A."* | Use another charger |
| *"Disturbed. Restart the unit."* | Off with **POWER**, wait 30 s, on |
| *"Set the trigger port to Out"* | SETUP, SYSTEM, Front panel |
| *"No SD card"* | Switch off and put the card in |
%end

@@ trouble | Troubleshooting | Troubleshooting | howto
> Find what you see, then try what is beside it, from the top.

### No power
| You see | Likely cause | Do this |
|---|---|---|
%full
| **POWER** light dark, on the mains | Switch, cable, wall socket or fuse | Red switch on? Try another cable and socket. Then plug out, and look at the fuse, see <<care#Fuses>> |
| **POWER** light dark, on USB-C | Charger or cable | Try another cable for 3 A and another charger |
| Light pulses amber | The charger gave no 20 V | Use a USB-C PD charger with 20 V at 3 A |
| Light red | Supply inside under 17 V or over 26 V | Pull the plug. Try USB-C. If that works, the mains module needs repair |
| Light pulses green slowly | The unit is off, ready | Press **POWER** |
| Light pulses blue | The main board does not answer | Take the power away for 10 s and start again |
| Light purple, keys dead | Firmware is being written | Wait, and leave the power on |
| Light green, display black | The display did not start | Take the power away for 10 s and start again |
%end
%solo
| Power light dark | No supply | Check the charger, the plug and the cable. Try another cable for 3 A |
| Light on, *"USB-C power refused"* in the app | The charger has no 20 V at 3 A | Use another charger |
| Light on, no output | The same, or a fault | Read **Faults** in the app |
%end
| It restarts under load | The supply is too weak | Use one that gives 3 A |

### No output
| You see | Likely cause | Do this |
|---|---|---|
| The output does not switch on | A fault is active | Read it, remove the cause, clear it |
| On, then off at once | A trip | Look at the fault, then <<protect>> |
| *"Output relay is held open. Set it to Auto."* | The relay was set to **Open** | Set it to **Auto** |
| On, but no voltage at the device | A lead or a clip | Measure at the posts, then along the lead |

### The voltage is wrong
| You see | Likely cause | Do this |
|---|---|---|
| Too low, **CC** | The device takes the whole limit | Raise the limit, or look for a short |
| Too low at the device, right at the unit | Drop in the leads | Thicker leads, or <<device#Four wires>> |
| Too low at high current and under 3.5 V | Heat limit of the output stage | See <<area#Heat at low voltage>> |
| Stays up after switching off | Charge in the device | **Discharge now** |
| Off by more than some millivolts at the posts | Calibration | <<check>>, then <<cal>> |

### The current is wrong
| You see | Likely cause | Do this |
|---|---|---|
| Not 0 with nothing connected | The zero moved | Zero with the output off |
| Drifts after a change of voltage | The capacitor of the unit | Wait some seconds |
| Too high in sleep | A programmer, a probe or a pull-up | Take them off one by one |
| Noise with a rhythm of 100 Hz | The charger | Try another charger, or average over 20 ms or more |
| *"Disturbed reading"* | An inner supply is not steady | Restart the unit after 30 s without power |

### No page in the browser
| You see | Likely cause | Do this |
|---|---|---|
| Nothing at `http://10.77.0.1` | USB cable, or another port needed | Try another cable and another port |
| Nothing over Ethernet | Another address or network | [[full:Read the address under SETUP, SYSTEM, Network]][[solo:Connect by USB and read it under **Network**]] |
| The unit answers SCPI, but gives no page | The card is missing or empty | <<care#Memory card>> |

### Still not working
1. Take everything off, wait 30 s, connect the supply only and start.
2. Do the <<check::performance check>>.
3. Write down the fault codes, the firmware version and what you did, and open an issue on the project page.
