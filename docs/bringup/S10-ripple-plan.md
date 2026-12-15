# S10 add-on: output ripple and noise (owner 12-15)

Script: `S10-data/ripple.py` (one line per capture, PNG per capture, load off after each point).
Scope: CH1, AC coupling, 20 MHz bandwidth limit, auto-scaled by `tools/scope_meas.py` (finest 1 mV/div at x1).
Points: 5, 10, 15.2 V x 0, 1.5, 2.9 A (KP184 CR). 2 us/div at every point (buck switching), 500 us/div at 15.2 V.
Read: Vpp per capture. Keithley at the posts for the DC level.

Fixture for both runs, at the output posts: 10 uF electrolytic across OUT+ / OUT- (owner 12-15: industry standard). The usual standard adds 100 nF ceramic in parallel; fit it if at hand and note which was used.
Probe ratio x1 on both (scales down to 1 mV/div).

## Run 1: standard probe on x1, spring tip

1. Output off. Spring tip ground on the fixture's OUT- side, tip on OUT+, right at the caps. Probe switch x1.
2. Owner says go, output on: `python -u ripple.py`
3. About 2 min. Probe held still for the whole run.

## Run 2: 50 R coax method

50 R coax from the fixture to CH1, 50 R termination at the scope, 20 MHz limit, Vpp.

- The DHO804 input is 1 MOhm only [I, check the scope]: use a 50 R feed-through terminator on CH1.
- DC block needed in the coax (series cap, about 0.1-1 uF, 25 V or more): 15 V into 50 R is 300 mA and 4.5 W,
  more than a feed-through terminator takes.
- Run: `python -u ripple.py coax`.

## Pass

Limit not set in CURRENT-SPEC [I]. Record the numbers; the owner sets the limit.
