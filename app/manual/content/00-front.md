@@ start | Start here | Start here | front
> PowerAnalyzer is a bench supply that measures what it delivers. It sources 0 to 15 V at up to 3 A and samples the current 400,000 times a second, from a sleeping chip to a sending radio.

<div class="doors">
<div class="door"><div class="q"><span>New here</span>I have never used it.</div><div class="go"><div><<quick::Quick start>></div><div><<setup::Set up the unit>></div><div><<t-first::Your first measurement>></div><div><<products::Which PowerAnalyzer you have>></div></div></div>
<div class="door"><div class="q"><span>A job to do</span>I know what I want.</div><div class="go"><div><<tasks::Find a task>></div><div><<do-measure#Measure sleep current::Measure sleep current>></div><div><<do-analyse#Estimate battery life::Estimate battery life>></div></div></div>
<div class="door stuck"><div class="q"><span>Stuck</span>Something is wrong.</div><div class="go"><div><<trouble::Fix it by what you see>></div><div><<faults::Every fault>></div><div><<messages::Every message>></div></div></div>
<div class="door"><div class="q"><span>Looking up</span>I need one fact.</div><div class="go"><div><<card::One-page card>></div><div><<keys::Keys>></div><div><<specs::Specifications>></div><div><<update::Update and recovery>></div></div></div>
<div class="door"><div class="q"><span>A program</span>I want to script it.</div><div class="go"><div><<python::Python>></div><div><<scpi::SCPI commands>></div><div><<agents::Agents and command line>></div></div></div>
</div>

### Help in the app
Point at anything and press [[F1]]. The guide opens at the section that explains it. {Help > Guide} opens it where you left it.

### How to read this manual
{tight}
| You see | It means |
|---|---|
| **Record** | A word on the screen |
| {File > Export...} | A menu, then a row in it |
| [[Ctrl+E]] | A key |
| `VOLT 3.3` | Text you type |
| *"Link lost."* | A message, in its exact words |
| **You should see** | What the step leads to |
| A picture | The app with its demo signal. Its figures are not measurements of a unit |

@@ quick | Quick start | Quick start | front
> Ten minutes, in three groups. It also works with the demo signal. For the same at a slower pace, see <<t-first::Your first measurement>>.

### Connect
%show connect
1. Plug in the power: a USB-C charger with 20 V at 3 A or more.
2. Press POWER on the unit and connect the network cable.
3. Open {Instrument > Connect...} and pick the unit, or type its address and press **Connect**.
  => The left end of the status bar says **Link Ethernet**, or **Link Web** when the unit serves the page itself.
  !! No unit in the list | Type the address the unit shows under **Network**.

No unit yet? Pick **PowerAnalyzer Demo 0**. It plays a sensor node that wakes and sleeps.

### Power a device and read its current
%show voltage
![setwin](The window behind Set.){w=52}

1. With the output off, connect your device to the output posts. The demo starts with its output on: press **Output off**.
2. Press **Limit** over the current and set a limit your device can take.
3. Press **Set** over the voltage and type the supply voltage.
4. Press **Output on**.
  => The button turns orange and says **Output off**. The box under it says **CV**.
5. Read the current. The box that is lit under **Range** is the range in use.
  => The plot runs from right to left with current, voltage and power.

### Record and measure
%show record
![first](The output on, the plot running and the statistics filling.){w=124}

1. Type **10 s** beside **Record** and press **Record**.
  => The recording opens in its own tab when it ends.
2. Drag over one part of the plot.
  => **Selections** on the right shows its mean current, peak, charge and energy.
3. Open **Battery** on the right and type the capacity of your cell.
  => **Battery life** says how long it lasts with this load.
