"""fw_rules.py - the PowerAnalyzer MAIN RULE checker: zero blocking code, zero bit-banging.

Usage: python tools/fw_rules.py [files...]   (no files: every .c/.cpp/.h/.hpp under src/ and include/)
Exit 1 with one line per violation. Waiver: `fw-rules: allow(<rule>) <reason>` on the line or the line above.
Not checked: src/test/ (bench test images), src/boot/ (startup asm), the WCH SDK.
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIP = ("src/test/", "src/boot/", "include/soak_mailbox.hpp", "attic/")

BUS = r"(SCK|SCL|SDA|MOSI|MISO|CLK|SCLK|_TX\b|_RX\b|PWM|SDI|SDO|DIN|DOUT)"
RULES = [
    ("delay", re.compile(r"\b(delay|delayMicroseconds|Delay_Ms|Delay_Us|usleep|sleep_ms)\s*\("),
     "blocking delay: use a timer, a deadline checked in task(), or an IRQ"),
    ("spin", re.compile(r"^(?!\s*\}).*\bwhile\s*\(.*\)\s*;"),
     "empty-body while: a busy-wait. Finish in the IRQ / DMA handler or poll once per task()"),
    ("spin", re.compile(r"\bwhile\s*\(.*(GetFlagStatus|GetITStatus|GetStatus|->STATR|->SR\b|->CTLR|->INTFR|->ISR|_FLAG_|BUSY|BSY|TXE|RXNE|READY|ready|done|busy)"),
     "loop polling a status flag: a busy-wait. Use the interrupt or DMA complete"),
    ("spin", re.compile(r"\b(while|for)\s*\(.*\)\s*\{\s*\}"),
     "empty-body loop: a busy-wait. Finish in the IRQ / DMA handler or poll once per task()"),
    ("spin", re.compile(r"\bfor\s*\(.*\)\s*(\{\s*)?__asm\w*\s*(volatile\s*)?\(\s*\"nop"),
     "nop loop: a busy-wait. Use a timer"),
    ("spin", re.compile(r"^\s*__asm\w*\s*(volatile\s*)?\(\s*\"nop\"\s*\)\s*;\s*$"),
     "nop padding: timing by instruction count. Use a timer or the peripheral"),
    ("bitbang", re.compile(r"\bdigital(Write|Read)\s*\(\s*PIN_\w*" + BUS),
     "GPIO driving a bus / clock / data pin: bit-banging. Use the SPI / I2C / USART / timer peripheral"),
    ("bitbang", re.compile(r"\b(GPIO_(Set|Reset|Write)Bits?|GPIO_ReadInputDataBit)\s*\(.*" + BUS),
     "GPIO driving a bus pin: bit-banging. Use the peripheral"),
]
# data already in RAM looked through on a timer tick = polling (owner, 2026-12-16: used the moment it lands)
TICK = re.compile(r"\bvoid\s+(SysTick\w*|TIM\w*)_(IRQ)?Handler\s*\(\s*(void)?\s*\)\s*\{?\s*$")
LOOP = re.compile(r"\b(for|while)\s*\(")
GPIO_IO = re.compile(r"\b(digitalWrite|digitalRead|GPIO_SetBits|GPIO_ResetBits|GPIO_WriteBit|GPIO_ReadInputDataBit)\s*\(")
# a GPIO whose level comes from shifting data, toggling, or another pin: a hand-made waveform
WAVE = re.compile(r"\b(digitalWrite|GPIO_WriteBit)\s*\([^;]*(>>|<<|\^|!digitalRead|&\s*1u?\b)")
WAIVE = re.compile(r"fw-rules:\s*allow\((\w+)\)\s*\S")


def strip(line):
    line = re.sub(r"//.*$", "", line)
    return re.sub(r"/\*.*?\*/", "", line)


def check(path):
    rel = os.path.relpath(path, ROOT).replace("\\", "/")
    if any(rel.startswith(s) for s in SKIP):
        return []
    try:
        lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    except OSError:
        return []
    out, in_block, loop_depth, depth, loop_stack = [], False, 0, 0, []
    tick = None   # brace depth a timer handler's body starts at
    for i, raw in enumerate(lines):
        line = raw
        if in_block:
            if "*/" not in line:
                continue
            line, in_block = line.split("*/", 1)[1], False
        if "/*" in line and "*/" not in line.split("/*", 1)[1]:
            line, in_block = line.split("/*", 1)[0], True
        code = strip(line)
        waived = {m.group(1) for m in WAIVE.finditer(raw + (lines[i - 1] if i else ""))}
        hits = [(n, msg) for n, rx, msg in RULES if rx.search(code)]
        # GPIO toggled inside a loop = a hand-made waveform
        if WAVE.search(code):
            hits.append(("bitbang", "GPIO level built from data bits or toggled: a hand-made waveform. Use the peripheral"))
        if LOOP.search(code) and GPIO_IO.search(code) and not re.search(r"\[\s*\w+\s*\]\.pin|kRows|r\.pin", code):
            hits.append(("bitbang", "GPIO read/write in a loop header: a hand-made waveform. Use the peripheral"))
        if TICK.search(code):
            tick = depth
        elif tick is not None and depth > tick and LOOP.search(code):
            hits.append(("tick", "loop over data in a timer interrupt: polling on a tick. Let the DMA drive hardware, or use its completion interrupt"))
        seen = set()
        for n, msg in hits:
            if n in waived or (n, msg) in seen:
                continue
            seen.add((n, msg))
            out.append(f"{rel}:{i + 1}: [{n}] {msg}\n    {raw.strip()}")
        # track loop bodies by brace depth
        if LOOP.search(code) and "{" in code:
            loop_stack.append(depth)
        depth += code.count("{") - code.count("}")
        if tick is not None and "}" in code and depth <= tick:
            tick = None
        while loop_stack and depth <= loop_stack[-1]:
            loop_stack.pop()
    return out


def files(args):
    if args:
        return [os.path.abspath(a) for a in args if a.endswith((".c", ".cpp", ".h", ".hpp"))]
    found = []
    for top in ("src", "include", "lib"):
        for d, _, fs in os.walk(os.path.join(ROOT, top)):
            found += [os.path.join(d, f) for f in fs if f.endswith((".c", ".cpp", ".h", ".hpp"))]
    return found


def no_hiding():
    """Owner rule 12-19: a fix never hides the error. The shown current is never held to cover a model error,
    so the step filter's band must start at 0 (bench: 'cal soak'). Run log 26.289."""
    p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "board", "CapLogic.h")
    try:
        t = open(p, encoding="utf-8").read()
    except OSError:
        return []
    if "g_soakPm[2] = {0, 0};" in t:
        return []
    return ["src/board/CapLogic.h: g_soakPm must start at {0, 0}: the reading is never held to cover a model error "
            "(owner 12-19, a fix never hides the error). Fix the model, score it on the raw reading."]


def main(argv):
    bad = [v for f in files(argv) for v in check(f)] + no_hiding()
    if bad:
        print("fw_rules: MAIN RULE broken (zero blocking, zero bit-banging, peripherals + DMA). AGENTS.md:")
        print("\n".join(bad))
        print(f"fw_rules: {len(bad)} violation(s)")
        return 1
    print("fw_rules: clean")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
