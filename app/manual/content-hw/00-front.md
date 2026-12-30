@@ hwstart | About this manual | About | front
%full
> PowerAnalyzer is a source-measure unit. It powers your device with 0 to 15 V at up to 3 A and measures the current it takes, in three ranges that change by themselves.
%end
%solo
> The standalone is PowerAnalyzer without a front panel: the main board in a small flat case. It powers your device with 0 to 15 V at up to 3 A, measures the current it takes, and is used from a browser.
%end

This manual covers the hardware: connecting, operating limits, protection, specifications, care and service. The app has its own manual.
%gen manuals

<div class="doors">
<div class="door"><div class="q"><span>New here</span>I have it on my desk.</div><div class="go"><div><<hwsafety::Safety>></div><div><<look::The unit at a glance>></div><div><<install::Set up and first power-on>></div></div></div>
<div class="door"><div class="q"><span>Wiring</span>I want to connect a device.</div><div class="go"><div><<contacts::Connectors and contacts>></div><div><<device::Connect a device>></div><div><<area::Operating limits>></div></div></div>
<div class="door stuck"><div class="q"><span>Stuck</span>Something is wrong.</div><div class="go"><div><<trouble::Troubleshooting>></div><div><<faultlist::Every fault>></div></div></div>
<div class="door"><div class="q"><span>Looking up</span>I need one figure.</div><div class="go"><div><<specs::Specifications>></div><div><<contacts#Logic port::Logic port pins>></div><div><<size::Size and drawing>></div></div></div>
<div class="door"><div class="q"><span>Service</span>I want to check, open or build it.</div><div class="go"><div><<check::Performance check>></div><div><<care::Care and opening the case>></div><div><<parts::Parts>></div></div></div>
</div>

### Signs in this manual
{tight}
| You see | It means |
|---|---|
| **OUTPUT** | A key or a word on the unit or in the app |
| *"Over-voltage"* | A message, in its exact words |
| **You should see** | What the step leads to |
| 1, 2, 3 in orange | The part with this number in the drawing above the table |
| WARNING | You can be hurt, or something can catch fire |
| CAUTION | The unit or your device can be damaged |
| Typical | A measured figure. Your unit can differ |

@@ hwsafety | Safety | Safety | front
> Read this page before you connect anything.

%full
!warning Mains voltage inside. | The mains inlet, its tabs and the mains module carry mains voltage. Pull the mains plug before you open the case. Never work on the open unit with the plug in.

!warning Mains only at the inlet. | Never connect mains voltage to any other connector.
%end
%solo
!warning Low voltage only. | The unit takes USB-C power and gives 15 V at most. Never connect mains voltage to any connector.
%end

!warning Do not use it where a failure can hurt someone. | Not for medical, life support or safety equipment. The unit has no safety approval.

### Ratings
{tight}
| Connector | Highest value |
|---|---|
%full
| **Mains inlet** | The mains voltage the module inside is made for, see its data sheet |
| **24 V DC terminal**, inside | 25.5 V DC. Plus and minus must be right |
%end
| **USB-C** | A USB-C PD charger. Power only |
| **Output posts** | 15 V, 3 A out of the unit. Nothing may be fed in |
| **Sense** | The voltage of the output |
| **Trigger** | 10.8 V, plus or minus |
| **VCC_EXT** on the logic port | 3.3 to 5.5 V |
| **Logic lines** | Not above VCC_EXT |

### Never connect
| Do not connect | Why |
|---|---|
| A battery, a charged pack or another supply to the output posts | The unit only sources. It cannot take current |
| A motor that drives current back | The same |
| A battery while the output is discharged | The unit puts 94 Ω across it |
%full
| Mains and USB-C power together | Use one supply. With both, the higher voltage is used |
%end
| A computer on USB-B and a debugger on the inner header together | They share two wires |

### Not isolated
The black post, sense minus, logic ground, trigger ground and the USB ground are one. With USB connected, the black post is at the ground of your computer.

!warning Mind the ground. | Do not connect the black post to a point at another voltage. Current then flows through the USB cable and the computer. An unshielded Ethernet cable instead of USB leaves this path out. The supply can be tied to earth as well.

%full
### Before you open the case
!warning Pull the mains plug first. | Then take off USB-C, USB, Ethernet and your device. The switch on the inlet is not enough.

!warning Charge stays in the module. | The capacitors of the mains module stay charged after the plug is out. Do not touch the module or the tabs of the inlet. A person qualified for mains work checks that they are discharged.

Only a person qualified to work on mains may wire, change or repair the inlet, its fuse holder, the module and the wires between them. Every tab and joint that carries mains must be insulated.

### Mains supply
- Use an undamaged mains cable with an IEC C13 plug at the unit.
- Keep the plug or the socket within reach, so that you can pull it at once.
- Dry rooms only. No liquid on or beside the unit.
- Change the fuse in the drawer only with the plug out, and only for the same type.
%end
