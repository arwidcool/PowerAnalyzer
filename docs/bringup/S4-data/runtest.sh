#!/bin/bash
# runtest.sh tag : KORAD on, output 5 V, pump on, capture VLDO in high, auto, low; park in high.
S=C:/Users/CIA/AppData/Local/Temp/claude/9f86ede73636c5f1/1cc4ab75-e707-4fb5-8e28-0cc2cc8c84c0/scratchpad
L="C:/Users/CIA/Documents/Lab Interface"; F="G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/firmware/main-h417"
t=$1
(cd "$L" && timeout 20 .venv/Scripts/python.exe tools/labctl.py set korad_ka3005ps output true --confirmed < /dev/null)
sleep 4
cd "$F"
timeout 20 python tools/sercmd.py COM17 "en lmr 1" "iset ma 20" "en cos 1" "vout 5" "pump 1" "range high" < /dev/null | grep -v "^$" | tail -4
sleep 2
for r in high auto low; do
  timeout 10 python tools/sercmd.py COM17 "range $r" < /dev/null > /dev/null
  echo "== $r"
  timeout 25 python $S/meas.py $S/${t}_$r.png ":RUN" ":TRIG:SWE AUTO" ":TIM:OFFS 0" ":CHAN1:SCAL 0.5" ":CHAN1:OFFS -5" ":TIM:SCAL 0.002" ":TRIG:EDGE:LEV 5" < /dev/null
done
timeout 10 python tools/sercmd.py COM17 "range high" < /dev/null > /dev/null
