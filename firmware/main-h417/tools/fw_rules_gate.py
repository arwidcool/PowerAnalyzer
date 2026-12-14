# PlatformIO pre-script: the MAIN RULE gate. The build stops if tools/fw_rules.py finds blocking code or
# bit-banging (AGENTS.md). Runs before every compile of the main images.
Import("env")  # noqa: F821
import os, subprocess, sys

root = env.subst("$PROJECT_DIR")  # noqa: F821
r = subprocess.run([sys.executable, os.path.join(root, "tools", "fw_rules.py")], cwd=root,
                   capture_output=True, text=True, timeout=60)
print(r.stdout.rstrip())
if r.returncode != 0:
    sys.stderr.write("fw_rules: build refused. Fix the code above (AGENTS.md MAIN RULE).\n")
    env.Exit(1)  # noqa: F821
