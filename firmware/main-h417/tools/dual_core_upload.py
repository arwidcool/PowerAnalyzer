"""main_v3f (and test_soak, via custom_v5f_env): Build also builds main_v5f, and Upload writes BOTH images in one OpenOCD session.

Why: PIO runs `monitor` straight after each env's upload, so "Upload and Monitor" over two envs stops in the
monitor before the second core is flashed. Here one upload writes V5F (0x20000), then update loader + record + V3F
(0x00000) from tools/image_pack.py, verifies both, then resets once. The build also makes firmware.pau for
tools/usb_update.py.
"""
import os
import subprocess
import sys

Import("env")

V5F_ENV = env.GetProjectOption("custom_v5f_env", "main_v5f")   # the V5F env this V3F env pairs with
sys.path.insert(0, os.path.join(env.subst("$PROJECT_DIR"), "tools"))
import image_pack  # noqa: E402

v5f_elf = env.subst("$PROJECT_BUILD_DIR/%s/${PROGNAME}.elf" % V5F_ENV).replace("\\", "/")


def build_v5f(*_args, **_kwargs):
    """Build the V5F image with the same PIO. Fails the V3F build or upload if V5F does not build."""
    cmd = [env.subst("$PYTHONEXE"), "-m", "platformio", "run", "-d", env.subst("$PROJECT_DIR"), "-e", V5F_ENV]
    print("Building %s for the dual-core image" % V5F_ENV)
    sub = dict(os.environ, PA_SUB_BUILD="1")   # V5F's own memory report waits for the V3F's full report
    if subprocess.call(cmd, env=sub) != 0:
        env.Exit(1)


def pack(*_args, **_kwargs):
    print(image_pack.pack(env.subst("$BUILD_DIR/${PROGNAME}.elf"), v5f_elf, env.subst("$BUILD_DIR"))[1])


WLINK_OCD = "D:/pio-build/openocd-wlink/bin/openocd.exe"   # ../../tools/wlink_shim/build.bat


def pick_link(*_args, **_kwargs):
    """The H417's own WCH-LinkE by its USB serial (../../tools/wlink.sh), so the panel's can stay plugged in."""
    sh = os.path.join(env.subst("$PROJECT_DIR"), "..", "tools", "wlink.sh").replace("\\", "/")
    # Git Bash by path: plain "bash" from VS Code is WSL's, which cannot open G: paths (owner 12-21).
    git_bash = next((b for b in (r"C:\Program Files\Git\bin\bash.exe", r"C:\Program Files (x86)\Git\bin\bash.exe")
                     if os.path.isfile(b)), None)
    if git_bash is None:
        print("wlink: Git Bash not found (C:\\Program Files\\Git\\bin\\bash.exe)")
        env.Exit(1)
    r = subprocess.run([git_bash, sh, "pick", "h417"], capture_output=True, text=True, stdin=subprocess.DEVNULL,
                       creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    if r.returncode != 0 or not r.stdout.strip().isdigit():
        print((r.stderr or r.stdout).strip() or "wlink: no H417 link")
        env.Exit(1)
    env["ENV"]["WCH_LINK_INDEX"] = r.stdout.strip()
    print("wlink: h417 on link index %s" % r.stdout.strip())


env.AddPostAction("checkprogsize", build_v5f)   # runs on every build, even when V3F is up to date
env.AddPostAction("checkprogsize", pack)
env.AddPreAction("upload", build_v5f)
env.AddPreAction("upload", pack)
if os.path.isfile(WLINK_OCD):
    env.AddPreAction("upload", pick_link)
    env.Replace(UPLOADER=WLINK_OCD)
elif os.path.isdir("D:/pio-build"):   # the development PC has two programmers: never guess
    def no_shim(*_args, **_kwargs):
        print("wlink: no D:/pio-build/openocd-wlink, run firmware/tools/wlink_shim/build.bat")
        env.Exit(1)
    env.AddPreAction("upload", no_shim)
else:   # one programmer: the platform's own OpenOCD
    print("wlink: no D:/pio-build/openocd-wlink, using the platform's OpenOCD (connect one programmer only)")

flags = list(env["UPLOADERFLAGS"])
one = "program {$SOURCE} verify reset"
if one not in flags:
    raise SystemExit("dual_core_upload.py: the ch32v platform's upload command changed; update this script")
i = flags.index(one)
hexes = [env.subst("$BUILD_DIR/" + n).replace("\\", "/") for n in ("flash_v5f.hex", "flash_v3f.hex")]
flags[i:i + 1] = ["program {%s} verify" % hexes[0], "-c", "program {%s} verify reset" % hexes[1]]
env.Replace(UPLOADERFLAGS=flags)
