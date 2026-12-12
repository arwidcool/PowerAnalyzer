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
