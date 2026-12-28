@@ standalone | The standalone | Standalone | reference
> The main board alone in a small flat black case with orange and white accents. Coming soon.

### What it is
The same main board as the full instrument, without the front panel. It has a small power light and no display, keys or knob. You use it from the app, over USB or Ethernet. It takes power from USB-C PD only and is on as soon as it has power.

![case-standalone](Render of the standalone.){w=130 pdf}

### Ports
![ports-standalone](Render of the standalone ports, front and left side.){w=170 pdf}

| Side | From left or front | Ports |
|---|---|---|
| **Front** | Left to right | Trigger, logic port, sense, black post, red post, power light |
| **Left side** | Front to rear | Network, USB-B, USB-C |

### How to use it
1. Connect a USB-C charger with 20 V at 3 A.
  => The unit starts by itself.
2. Connect the network cable, or a USB cable to your computer.
3. Open the unit's address in a browser. Over USB it is `http://10.77.0.1`.
4. Connect your device to the output posts, and go on as in <<t-first>>.

The app has every setting, trip, battery and sequence.

### Without a display
| To | On the standalone |
|---|---|
| Find the address | Use the name `poweranalyzer-xxxx.local`, or your router's list |
| Switch the output | **Output on** and **Output off** in the app, [[Ctrl+O]] |
| Switch the unit off | Take the power away |
| See what is wrong | The red bar and **Faults** in the app |

!warning Turn the output off first. | Taking the power away drops the output at once, and settings changed in the last seconds may not be kept.
