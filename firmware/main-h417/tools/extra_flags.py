"""Language flags per compiler. build_flags reaches C and C++ alike, and a C-only -std there makes every
C++ compile warn, so each language gets its own here. No warnings from our build."""
Import("env")
import hashlib
import os

env.Append(
    CFLAGS=["-std=gnu11"],
    CXXFLAGS=[
        "-std=gnu++17",
        "-fno-rtti",
        "-fno-exceptions",
        "-fno-threadsafe-statics",   # single core, no RTOS: no __cxa_guard calls for function statics
        "-Wno-psabi",
    ],
)

# Smaller code where no time is counted: the register saves of a function become a call (-msave-restore), a few cycles
# a call. Never a file with an interrupt, a sample, a range, a guard, a stream, USB, Ethernet or drawing in it.
SMALL = {
    "main_v5f": ["net/Http.cpp", "net/HttpParse.cpp", "net/WebUpdate.cpp", "net/WebStore.cpp", "net/Hislip.cpp",
                 "net/Scpi.cpp", "net/ScpiDig.cpp", "net/ScpiCal.cpp", "board/CalGuide.cpp", "net/CardOps.cpp", "net/FwUpdate.cpp", "board/FwBoard.cpp", "v5f/PanelUi.cpp", "v5f/DisplayLink.cpp", "v5f/WebCard.cpp", "system/Console.cpp",
                 "system/LadderRunner.cpp", "board/SelfTest.cpp", "board/ZeroSweep.cpp", "board/ScpiBoard.cpp",
                 "board/PanelLink.cpp", "board/Eeprom.cpp", "board/Store.cpp", "display/Shot.cpp",
                 "display/FontPack.cpp"],
    "main_v3f": ["v3f/Panel.cpp", "v3f/FatW.cpp", "v3f/Fat32.cpp", "v3f/SdFile.cpp", "v3f/SdIo.cpp", "v3f/SdFonts.cpp",
                 "display/FontPack.cpp", "display/PanelText.cpp"],
}

# Switches as compares in these too: their tables would be read from flash.
SWITCH = {"main_v3f": SMALL["main_v3f"] + ["display/PanelScreen.cpp"]}

# -malign-data=natural: texts take the bytes they have, not the next multiple of 4. It also takes the alignment from byte
# buffers, and a DMA buffer needs it: one added to these files gets alignas(4). -fno-jump-tables: a switch as compares,
# the table is read from flash; for the files in SMALL that are in TEXT too, and in SWITCH.
TEXT = {
    "main_v5f": SMALL["main_v5f"] +
                ["board/Acq.cpp", "board/Cal.cpp", "board/CapModel.cpp", "board/ChargePump.cpp", "board/Eth.cpp",
                 "board/Logic.cpp", "board/OutCurrent.cpp", "board/OutputSeq.cpp", "board/Ovp.cpp", "board/Protect.cpp",
                 "board/PumpMon.cpp", "board/RailMon.cpp", "board/RangeCmp.cpp", "board/Relay.cpp", "board/Sense.cpp",
                 "board/Setpoints.cpp", "board/Settings.cpp", "board/SourceEnable.cpp", "board/SourceMode.cpp",
                 "board/Watchdog.cpp", "board/Disturb.cpp", "board/CurCal.cpp", "board/ZeroAll.cpp",
                 "board/UsbPd.cpp", "board/Vio.cpp", "board/Clock.cpp", "board/Cores.cpp", "board/Pins.cpp", "net/CardOps.cpp", "net/Net.cpp",
                 "system/Debug.cpp", "system/Fault.cpp", "v5f/App.cpp", "v5f/Ladder.cpp", "v5f/board_faults.cpp",
                 "board/Adc51701.cpp", "board/Ads1115.cpp", "board/DebugUart.cpp", "board/DigIo.cpp", "board/FlashTry.cpp",
                 "board/I2c4.cpp", "board/LimitMode.cpp", "board/Retain.cpp", "board/Spi2.cpp", "net/Hash.cpp",
                 "system/Fmt.cpp", "system/Hal_h417.cpp", "shared/Gpio_h417.cpp"],
    "main_v3f": ["display/PanelScreen.cpp", "display/PanelText.cpp", "display/FontPack.cpp", "display/UpdateScreen.cpp",   # texts only, no buffer a DMA uses
                 "display/TestScreens.cpp", "v3f/Panel.cpp", "v3f/Play.cpp", "v3f/SdFonts.cpp", "v3f/Fat32.cpp", "v3f/FatW.cpp", "shared/Gpio_h417.cpp"],
}


def build(small, text, switch):
    def one(env, node):   # the env the file is built with (include paths), not the one of this script
        flags = [f for f in env["CCFLAGS"] if not (small and f == "-mno-save-restore")]
        flags += ["-msave-restore"] if small else []
        flags += ["-fno-jump-tables"] if (small and text) or switch else []
        flags += ["-malign-data=natural"] if text else []
        return env.Object(node, CCFLAGS=flags)
    return one


near = hashlib.sha1(b"".join(open(os.path.join(env.subst("$PROJECT_DIR"), n), "rb").read()
                            for n in ("tools/near_calls.py", "tools/near_calls.txt", "tools/fmt_pack.py", "tools/outline.py", "tools/outline.txt", "src/system/FmtPairs.h"))).hexdigest()[:8]   # in the command: a change compiles all
for core in SMALL:
    if env.subst("$PIOENV").startswith(core):
        # Calls from flash code to RAM go over one jump per function: 4 B a call instead of 8 (tools/near_calls.py)
        # and cold functions with the register saves as a call, in every file
        env.Append(CXXFLAGS=["-fno-ipa-ra", "-wrapper", env.subst("$PYTHONEXE").replace("\\", "/") + ",tools/near_calls.py,=" + near])
        if core == "main_v3f":
            env.Append(LINKFLAGS=["-Wl,--wrap=GPIO_IPD_Unused"])   # src/v3f/UnusedPins.cpp
        for f in sorted(set(SMALL[core] + TEXT.get(core, []) + SWITCH.get(core, []))):
            env.AddBuildMiddleware(build(f in SMALL[core], f in TEXT.get(core, []), f in SWITCH.get(core, [])), "*/src/" + f)
