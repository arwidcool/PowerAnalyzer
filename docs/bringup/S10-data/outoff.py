exec(open("../F27-data/ramptest.py", encoding="utf-8").read().split("try:")[0])
off(); print("keithley", kth(), flush=True)
