exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
cmd("vout 15.3", 0.5); cmd("vout 15.2", 0.5); cmd("vout 0", 0.5); cmd("faults", 0.5)
