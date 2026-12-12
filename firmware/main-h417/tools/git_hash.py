"""Pre-build: GIT_HASH = the short commit, "-dirty" when tracked files differ from it (board_info.h falls back to
"nogit" when git is missing). The firmware's `ver` then names the exact source, e.g. 0.2.0+04eda65."""
Import("env")
import subprocess


def git(*args):
    r = subprocess.run(["git", *args], cwd=env["PROJECT_DIR"], capture_output=True, text=True, timeout=10)
    return r.stdout.strip() if r.returncode == 0 else ""


try:
    h = git("rev-parse", "--short=7", "HEAD") or "nogit"
    if h != "nogit" and git("status", "--porcelain", "--untracked-files=no"):
        h += "-dirty"
except Exception:
    h = "nogit"
env.Append(CPPDEFINES=[("GIT_HASH", env.StringifyMacro(h))])
print("GIT_HASH", h)
