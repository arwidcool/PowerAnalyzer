"""outline_test.py - runs of instructions that cold code repeats stand once (tools/outline.py): only where no register and no branch is in the way.
python test/outline_test.py"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import outline

RUN = ["lui\ta5,%hi(g_far)", "lw\ta4,%lo(g_far)(a5)", "addi\ta4,a4,1000", "sw\ta4,%lo(g_far)(a5)"]
fails = 0


def check(ok, what):
    global fails
    fails += not ok
    print(("ok    " if ok else "FAIL  ") + what)


def function(name, body, section=".text.cold"):
    return "\t.section\t%s,\"ax\",@progbits\n\t.type\t%s, @function\n%s:\n%s\n\t.size\t%s, .-%s\n" % (
        section, name, name, "\n".join(x if x.endswith(":") else "\t" + x for x in body), name, name)


def places(text, name):
    """How a run is entered in this function"""
    body = re.search(r"^%s:\n(.*?)^\t\.size\t%s," % (name, name), text, re.M | re.S)[1]
    return re.findall(r"(call\t|tail\t|jal\tt0,)__out_", body)


NONE = re.compile(r"irqSafe")
mk = lambda *f: outline.share("".join(f), NONE, [])
end = ["mv\ts1,a4", "beq\ts1,zero,.L1", ".L1:", "ret"]
t = mk(*[function("f%d" % k, RUN + end) for k in range(4)], function("usesT0", ["mv\tt0,a0"] + RUN + ["add\ta0,a4,t0", "beq\ta0,zero,.L9", ".L9:", "ret"]),
       function("irqSafe", RUN + end), function("hot", RUN + end, ".text"), function("saves", ["call\tt0,__riscv_save_0"] + RUN + end),
       function("middle", RUN[:2] + [".L7:"] + RUN[2:] + ["bne\ta4,zero,.L7", "ret"]))
check(places(t, "f0") == ["jal\tt0,"], "a run in the middle: entered by t0")
ends = re.findall(r"(?s)__out_L_\w+:\n(.*?)\t\.size", t)
check(ends and all(x.endswith("\t.option\tnorvc\n\tjalr\tzero,0(t0)\n\t.option\tpop\n") for x in ends) and "c.jr" not in t, "and it ends with the 4 byte jump")
check(places(t, "usesT0") == [], "a function that uses t0 itself: left alone")
check(places(t, "irqSafe") == [], "a function an interrupt reaches: left alone")
check(places(t, "hot") == [], "code in RAM: left alone")
check(places(t, "saves") == ["jal\tt0,"], "t0 for the register saves only: taken")
check(places(t, "middle") == [], "a branch target in it: left alone")
args = ["lui\ta0,%hi(g_far)", "addi\ta0,a0,%lo(g_far)", "li\ta1,2000"]
t = mk(*[function("g%d" % k, args + ["call\tf", "sw\ta0,0(s0)", "beq\ta0,zero,.L1", ".L1:", "ret"]) for k in range(4)],
       *[function("h%d" % k, ["lw\ts3,2000(ra)"] + [x.replace("2000", "2001") for x in args] + ["call\tother", "beq\ta0,zero,.L1", ".L1:", "ret"]) for k in range(4)])
check(places(t, "g0") == ["call\t"] and "\ttail\tf" in t, "a run with its call: entered by a call, ends with a jump")
check(places(t, "h0") == ["call\t"] and all("(ra)" not in x for x in re.findall(r"(?s)__out_L_\w+:\n(.*?)\.size", t)), "ra in front of it stays outside")
t = mk(*[function("e%d" % k, ["beq\ta0,zero,.L1", ".L1:", "lw\tra,28(sp)", "lw\ts0,24(sp)", "li\ta0,3000", "addi\tsp,sp,1024", "ret"]) for k in range(6)])
check(places(t, "e0") == ["tail\t"], "the end of a function: a jump")
own = function("here", ["ret"]) + "".join(function("k%d" % k, args + ["call\there"] + end) for k in range(3))
check(not outline.alien(("call\there",), *outline.own_names(own)), "a name of this file is not shared with others")
check(outline.alien(("call\tf",), *outline.own_names(own)), "a name from elsewhere is")
t = mk(*[function("f%d" % k, RUN + end) for k in range(4)])
check(outline.back(t) != outline.back(t.replace("addi\ta4,a4,1000", "addi\ta4,a4,1001")), "a wrong instruction in a run is seen when it is put back")
print("OUTLINE " + ("FAIL: %d" % fails if fails else "PASS"))
sys.exit(fails != 0)
