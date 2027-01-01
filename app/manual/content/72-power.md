@@ power | Power | Power | reference
> The unit takes power from mains through its 24 V module, or from a USB-C charger. This chapter says which supplies work and what each limits.

### Supplies that work
| Supply | What it must give | Note |
|---|---|---|
| **USB-C PD** | 20 V or 21 V at 3 A or more | One cable |
| **Mains** | What the module inside is made for | Full instrument only. The module gives 24 V to the DC input |
| **DC input** | 24 V, for 3 A or more | Screw terminal inside the full case |
| **5 V from USB only** | Not enough | The unit starts and says so. The output stays off |

The standalone takes USB-C PD only.

### Pick a USB-C charger
Read the label on the charger. You need a line that says **20 V** with **3 A** or more, so 60 W at least. A 45 W charger gives 20 V at 2.25 A and does not start the output.

!caution The charger decides. | A charger without 20 V at 3 A cannot start the output. The unit reports *"USB-C power refused"* or *"Weak charger. Use 20 V 3 A."*

A USB-C charger can add a hum at 100 Hz, up to 1.6 µA peak. For the lowest noise use a 24 V DC supply.

### The DC input
In the full instrument the AC to DC module feeds this screw terminal. It is inside, reached with the case open and the unit unplugged.

!warning Mains voltage inside. | Unplug the full instrument before you open it. The module keeps a charge after unplugging. Only a person qualified for mains wiring works on it.

Check plus and minus with a meter before you connect.

| Voltage at the input | What the unit does |
|---|---|
| Under 17 V | Warns, and the output goes off |
| 17 to 25.5 V | Works |
| Over 26 V | Warns. Stay at 25.5 V or under: the surge clamp starts at about 26 V |

Figures at 3 A are for a 24 V DC supply.

!warning One source at a time. | Plug in one supply. With both, the higher voltage is used.

### How much current you get
The output gives 3 A up to 15 V. Below about 4.5 V the unit holds the heat in the output stage at 5 W. This is heat inside the unit, not output power. It lowers the current only at very low voltages. With a limit of 3 A and a 24 V DC supply:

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
