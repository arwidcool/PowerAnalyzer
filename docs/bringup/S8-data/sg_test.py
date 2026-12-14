import json, subprocess
cases = {
    'timeout 60 python -u x.py 3 | tail -25': 2,
    'python sw.py a b | head': 2,
    'bash tools/flash_run.sh build | tail -12': 2,
    'python -c "print(1)" | head': 0,
    'grep -n hold park.py | head': 0,
    'pio run -e main_v3f 2>&1 | tail -4': 0,
    'cat a.out | tail -3': 0,
    'node rv_gen.mjs x | sort': 2,
    'BSPICE_PORT=1 .venv/Scripts/python.exe x.py | tail': 2,
    'timeout 9 ./rv_run.sh a | tail': 2,
    'sed -n 1,5p run.sh | head': 0,
}
for c, want in cases.items():
    r = subprocess.run(["python", "C:/Users/CIA/.claude/tools/stream_guard.py"], input=json.dumps({"tool_input": {"command": c}}),
                       capture_output=True, text=True)
    print("ok " if r.returncode == want else "BAD", r.returncode, c)
