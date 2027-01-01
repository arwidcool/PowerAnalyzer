@@ update | Update and recovery | Update | howto
> Firmware for both boards goes on in the app, with one file. No programmer is needed.

### Update the firmware
%goal Install new firmware for the main board and the front panel.
%before The output is off. The unit is connected by network, and nothing is recording.
![update-fw](Update firmware, with example versions: what is on the unit and what the file has.){w=80}

1. Choose {Instrument > Update firmware...}.
  => The dialog shows the version of each board under **On the unit**.
2. Press **GitHub** for the newest release, or **Choose file** for a `.pafw` file you have.
  => **New** shows the versions in the file. Boards with another version are ticked.
3. Press **Update**.
  => The bar shows each step: **Sending**, **Checking**, **Copying**, restarting, checking the new firmware, then the front panel.
4. Wait about half a minute for the line at the end, such as *"Firmware 0.2.3 runs."*
  !! Do not switch off the unit | Its display shows the same steps and **Do not switch off**.

%result The unit runs the new firmware. Settings, calibration and recordings stay.
%ifnot
| *"Output is on."* | Press **Turn off** beside **Output** in the dialog |
| *"The unit does not answer. See its display."* | Wait a minute. Then read the display |
| *"The unit restarted before the end."* | Press **Try again** |
| *"Another page drives the unit. Close it."* | Close it |

### Parts of the dialog
{tight}
| Item | Shows or does |
|---|---|
| **Main board** | Tick to install it |
| **Front panel** | Tick to install it. Without a front panel, the main board updates alone |
| **Loader** | Shown when the file has a newer one. **Update loader** installs it alone |
| **File** | The file chosen. **Choose file** and **GitHub** pick one |
| **Link** | How the unit is reached: Ethernet, or USB, main board only |
| **Output** | On or off, with **Turn off** |
| **Firmware before** | The version before this one, with **Go back** |
| **Update** | Starts. Says **Try again** after a failure |

### Go back to the firmware before
When the unit still has it, **Firmware before** shows its version. Press **Go back**. The unit restarts and runs it.

### Update the app
{Help > Check for updates} compares the app and the unit with the newest release. On the unit's own page, **Update app** loads the web app onto the card, then **Reload**. See <<dialogs#Updates>>.

### If the power fails during an update
The next start finishes the update or goes back to the firmware before. New firmware that does not start is replaced by the old one by itself: on the main board after three tries, about 40 s, on the front panel within about 30 s. The app then says *"New firmware did not start. The old one is back."*

### Over USB, when the network is not there
%goal Put the main board's firmware in through the USB cable. It does not need the card or a running firmware.
%before The desktop app on a computer. No instrument connected in it.
1. Connect the USB-B cable from the unit to the computer. Leave the unit off.
2. Choose {Instrument > Update firmware...} in the app.
3. Switch the unit on.
  => The loader waits 2 s after a start with the cable in. **Link** says **USB, main board only**.
4. Press **Choose file** or **GitHub**, then **Update**.
  => *"Firmware is in. The unit starts it."*

The front panel cannot be updated over USB. Do that over the network afterwards.

### If it does not start
{tight}
| You see | Do this |
|---|---|
| No light on POWER | Check the supply, see <<power>> |
| Light, but a black display | Take the power away for 10 s, then start again |
| *"Disturbed. Restart the unit."* | Switch off with POWER, wait 30 s, switch on |
| No page in the browser | Check the card, see below. SCPI and Python still work |
| *"Update failed"* on the display | Switch off and on, then update again |
| Still nothing | Use the USB way above |
| The USB way finds nothing | A WCH-LinkE on the debug header inside brings back any board. It needs the source and its flash scripts |

### The card
The microSD card inside holds the web app, the fonts, the start clip and the batteries. The web app is updated from the app. Without the card the unit still measures, but it serves no page. When a page still runs, **Pick files** in **Updates** sends the web app over the network.

### Make a new card
%goal Put the web app on an empty card.
1. Format a microSD card as FAT32.
2. Copy all files of the release zip to the top folder: `INDEX.HTM`, `APP.JS`, `APP.CSS`, `ENGINE.WSM`, `PA.VER` and the rest.
3. Copy `FONTS.BIN` beside them. It holds the fonts of the display and is in the folder `firmware/main-h417/sdcard` of the project on GitHub.
4. Put the card in the unit and start it.
