"""Language flags per compiler. build_flags reaches C and C++ alike, and a C-only -std there makes every
C++ compile warn, so each language gets its own here. AGENTS.md 3 - no warnings from our build."""
Import("env")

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
                 "net/Scpi.cpp", "net/FwUpdate.cpp", "board/FwBoard.cpp", "v5f/PanelUi.cpp", "v5f/DisplayLink.cpp", "v5f/WebCard.cpp", "system/Console.cpp",
                 "system/LadderRunner.cpp", "board/SelfTest.cpp", "board/ZeroSweep.cpp", "board/ScpiBoard.cpp",
                 "board/PanelLink.cpp", "board/Eeprom.cpp", "board/Store.cpp", "display/Shot.cpp",
                 "display/FontPack.cpp"],
    "main_v3f": ["v3f/FatW.cpp", "v3f/Fat32.cpp", "v3f/SdFile.cpp", "v3f/SdIo.cpp", "v3f/SdFonts.cpp",
                 "display/FontPack.cpp"],
}

# -malign-data=natural: texts take the bytes they have, not the next multiple of 4. It also takes the alignment from byte
# buffers, and a DMA buffer needs it: one added to these files gets alignas(4). -fno-jump-tables: a switch as compares,
# the table is read from flash; only for the files in SMALL.
TEXT = {
    "main_v5f": SMALL["main_v5f"] +
                ["board/Acq.cpp", "board/Cal.cpp", "board/CapModel.cpp", "board/ChargePump.cpp", "board/Eth.cpp",
                 "board/Logic.cpp", "board/OutCurrent.cpp", "board/OutputSeq.cpp", "board/Ovp.cpp", "board/Protect.cpp",
                 "board/PumpMon.cpp", "board/RailMon.cpp", "board/RangeCmp.cpp", "board/Relay.cpp", "board/Sense.cpp",
                 "board/Setpoints.cpp", "board/Settings.cpp", "board/SourceEnable.cpp", "board/SourceMode.cpp",
                 "board/UsbPd.cpp", "board/Vio.cpp", "board/Clock.cpp", "board/Cores.cpp", "board/Pins.cpp", "net/CardOps.cpp", "net/Net.cpp",
                 "system/Debug.cpp", "system/Fault.cpp", "v5f/App.cpp", "v5f/Ladder.cpp", "v5f/board_faults.cpp"],
}


def build(small, text):
    def one(env, node):   # the env the file is built with (include paths), not the one of this script
        flags = [f for f in env["CCFLAGS"] if not (small and f == "-mno-save-restore")]
        flags += ["-msave-restore"] if small else []
        flags += ["-fno-jump-tables"] if small and text else []
        flags += ["-malign-data=natural"] if text else []
        return env.Object(node, CCFLAGS=flags)
    return one


for core in SMALL:
    if env.subst("$PIOENV").startswith(core):
        for f in sorted(set(SMALL[core] + TEXT.get(core, []))):
            env.AddBuildMiddleware(build(f in SMALL[core], f in TEXT.get(core, [])), "*/src/" + f)
