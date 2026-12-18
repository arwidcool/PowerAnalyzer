#!/bin/bash
# swgroups.sh: the 0.5-15.2 V sweep in groups (each its own test, output off in between): relay open 25 s with learning, closed 10 s.
# Stops at the first fault. Up on the 0.5 V grid (zpic-17..20), then down on the 1 V grid (zpic-21..24).
S="G:/Other computers/Main PC/Sebbe Module/SMU/PowerAnalyzer/docs/bringup/S19-data"
run(){ PYTHONIOENCODING=utf-8 python -u "$S/zpic3.py" "$S/zpic-$1.txt" "$2" 25 10 first=$3 > zpic-$1.out 2>&1; grep -E "SETTLED|^fault|FAULT|Traceback" zpic-$1.out; if grep -q "FAULT\|Traceback" zpic-$1.out || ! grep -q '^fault 0' zpic-$1.out; then echo "STOPPED at zpic-$1"; exit 1; fi; }
run 17 0.5,1,1.5,2,2.5,3,3.6,4 45
run 18 4.5,5,5.5,6,6.5,7,7.5,8 110
run 19 8.5,9,9.5,10,10.5,11,11.5,12 150
run 20 12.5,13,13.5,14,14.5,15,15.2 180
run 21 15.2,15,14,13 200
run 22 12,11,10,9 170
run 23 8,7,6,5 130
run 24 4,3,2,1,0.5 90
echo ALLDONE
