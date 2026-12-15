exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
cmd("fold 1", 0.5); cmd("fold", 0.5); cmd("faults", 0.5)
print("keithley", kth(), flush=True)
