@@ power | Power | Power | reference
> The unit takes power from a USB-C charger or from 24 V DC. This chapter says which supplies work and what each limits.

### Supplies that work
| Supply | What it must give | Note |
|---|---|---|
| **USB-C PD** | 20 V or 21 V at 3 A or more | One cable |
| **DC input** | 24 V, for 3 A or more | Screw terminal inside the full case |
| **5 V from USB only** | Not enough | The unit starts and says so. The output stays off |

The standalone takes USB-C PD only.

### Pick a USB-C charger
Read the label on the charger. You need a line that says **20 V** with **3 A** or more, so 60 W at least. A 45 W charger gives 20 V at 2.25 A and does not start the output.

!caution The charger decides. | A charger without 20 V at 3 A cannot start the output. The unit reports *"USB-C power refused"* or *"Weak charger. Use 20 V 3 A."*

A USB-C charger can add a hum at 100 Hz, up to 1.6 µA peak. For the lowest noise use a 24 V DC supply.

### The DC input
24 V DC connects to a screw terminal inside, with the case open and the power off. With the case closed, the unit takes power from USB-C.

Check plus and minus with a meter before you connect.

| Voltage at the input | What the unit does |
|---|---|
| Under 17 V | Warns, and the output goes off |
| 17 to 25.5 V | Works |
| Over 25.5 V | Warns. Never go higher: the surge clamp starts at about 26 V |

Figures at 3 A are for a 24 V DC supply.

!warning One source at a time. | Plug in one supply. With both, the higher voltage is used.

### How much current you get
At output voltages under 3.5 V the 5 W limit of the output stage applies. With a limit of 3 A and a 24 V DC supply:

| Set voltage | Current you can draw |
|---|---|
| 0.93 V | 1.30 A |
| 1.5 V | 1.52 A |
| 2.13 V | 1.88 A |
| 3.55 V and up | 3.00 A |

A lower **LDO power limit** lowers these further, see <<settings#Protection>>.

### Which supply the unit is using
The status bar and the display's top line show the input voltage. **Input** under **Hardware** at the bottom says USB-C or DC. A warning at the right of the menu bar says when the supply is too low or too high.

### Switching on and off
Press POWER on the unit. The standalone has no key and is on while it has power. When you switch off with POWER, the output goes off first and the settings are saved, then the unit switches off, about 3 s later.
