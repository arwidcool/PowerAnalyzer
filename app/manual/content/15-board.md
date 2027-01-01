@@ t-board | A sleeping board, start to finish | Sleeping board | tutorial
> You'll take a battery board from two bare wires to a battery life figure you can trust. About fifteen minutes. Your numbers will differ from the example.

**You will learn** to zero before you connect, to read sleep and the mean of a cycle, and to work out a battery life.

### What you need
- Your board, with its battery taken out.
- Two short wires from the output posts to the battery terminals of the board.
- The supply voltage of the board and the highest current it can take. Here: 3.0 V and a radio peak under 120 mA.
- The unit, set up as in <<setup>>.

### Zero before you connect
1. Leave the board off the posts. The output is off.
2. Press **Zero** beside the big figures, or [[Z]].
  => *"All ranges zeroed."*
3. Press **Limit** over the current, type `200 mA` and press **Set**.
4. Press **Set** over the voltage, type `3.0` and press **Set**.
  => **Set** shows **3.0000 V** and the output is still off.

![tb-set](200 mA limit and 3.0 V set, output off.){w=110 pdf}

!tip Let it warm up. | For currents under a few microamperes, switch the unit on 20 minutes before you measure.

### Connect the board
![hw-leads-full](Two wires from the output posts to the board.){w=118 pdf}

1. Connect plus to the plus terminal and minus to the minus terminal.
2. Disconnect programmers and serial cables from the board. They feed current into it, or take it.
3. Press **Output on**.
  => The box under the button says **CV**. The plot shows the start of the board.
  !! CC | The board needs more than 200 mA at start, or a wire is wrong. Switch off and check.

### Wait for sleep
1. Wait until your board goes to sleep.
  => The current falls, and the lit box under **Range** is **Low** between the pulses.
2. Wait until **Settling** has gone from the status bar, then some seconds more.
3. Press **20 s** over the plot, then **Log I**.
  => Sleep and wake pulses are both readable.

![sleeplog](The demo on a log axis. The flat floor is sleep, the needles are pulses.)

### Read the sleep current
1. Drag over a flat stretch between two pulses.
  => **Selections** shows **Mean I**. It agrees with **Sleep** under the current.
2. Widen the stretch.
  => The figure gets steadier. The Low range has about 1 µA of noise at 400,000 points a second, and a mean over 100 ms uses 40,000 of them.

For the accuracy of each range see <<specs#Accuracy>>.

### Record a whole cycle
1. Set the record box to **Timed**, type `60 s`, or as long as three wake periods.
2. Press **Record**, or [[F5]].
  => A tab of its own when the time is over.
3. Open **Statistics** and read **Current**.
  => The mean of the whole cycle. This is the figure battery life needs.

### Work out the battery life
Say the record gives a mean of 28 µA and the board runs on a CR2032 of 220 mAh.

{tight}
| Step | Figure |
|---|---|
| Mean current | 28 µA = 0.028 mA |
| Capacity | 220 mAh |
| Hours | 220 / 0.028 = 7,857 h |
| Days | 7,857 / 24 = 327 days |

Then take off what the cell loses by itself and keep a margin.
1. Open **Battery** in the right pane and type `220` as **Capacity**.
2. Type **Self discharge** and **Margin**.
  => **Battery life** is shorter than the sum above, by what you allowed.
3. Choose {File > Save project}, so the record and the figure stay together.

!caution A coin cell is not a bench supply. | A CR2032 has about 15 Ω inside and dips under a radio pulse. Take the cell out and run the board from a <<battrun::simulated battery>> to see if it survives.

### If your screen does not match
| You see | Why | Do this |
|---|---|---|
| Sleep far above the data sheet | A pull-up, a debugger or a sensor still draws | Disconnect parts one at a time and measure again |
| Sleep near 0 or below | The zero is old | Take the board off and zero again |
| Range stays in **Mid** | The board never sleeps, or **Auto** is off | Press **Auto**, then look at the plot |
| A slow fall after switching on | Capacitors on the board are still filling | Wait, then measure |

### What you did
- Zeroed with the board off
- Read the sleep current and recorded a whole cycle
- Worked out the battery life
