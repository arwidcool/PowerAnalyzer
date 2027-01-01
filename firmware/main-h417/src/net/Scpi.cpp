/*
 * net/Scpi.cpp - see Scpi.h. The command list is kCmds.
 */
#include "net/Scpi.h"

#include <string.h>

#include "net/CardOps.h"
#include "net/ScpiCal.h"
#include "net/ScpiDig.h"
#include "net/Hislip.h"
#include "net/Http.h"
#include "net/Net.h"
#include "net/NetCfg.h"
#include "net/Services.h"
#include "pa_cold.h"
#include "system/Fmt.h"
#if defined(Core_V5F)
#include "system/FmtPairs.h"
#define PA_PAIRS kScpiPairs
#else
#define PA_PAIRS nullptr
#endif

namespace {

using Scpi::Session;
using Scpi::Wait;

enum : uint8_t { kOpcBit = 1u, kQye = 4u, kDde = 8u, kExe = 16u, kCme = 32u, kPon = 128u };
enum : uint16_t { kOperOn = 256u, kOperMeas = 16u, kOperAcq = 512u };

enum Id : uint8_t {
    cIdn, cRst, cCls, cEse, cEsr, cSre, cStb, cOpc, cWai, cTst, cTrg,
    cErr, cErrCount, cErrAll, cVers, cFault, cFaultClear, cHard, cPanel, cIpAddr, cRemote, cPreset, cSettings, cRec,
    cOut, cDischarge, cVolt, cCurr, cOvp, cSense, cRange, cRangeAuto, cZero, cZeroFull, cZeroClear, cZeroState, cZeroSweep, cHide,
    cMeas, cMeasV, cMeasI, cMeasP, cAper, cAcq, cAcqRate, cAcqPort,
    cOperEv, cOperCond, cOperEn, cQuesEv, cQuesCond, cQuesEn,
    cStream,
    cCap, cBatt, cBattCurve, cSeq, cSeqClear, cSeqAdd, cMode, cRangeTime, cRangeState, cCurCal, cCurCalStat, cCurCalAbort, cCal, cCalPoint, cCalSave, cCalAbort,
    cTime, cDate, cLink, cUsbLink, cPulse, cPulsesIn, cLogicLevel, cLogicPins, cDigDir, cDigOut, cDigList,
    cReboot, cSupply, cFaultLog, cDriver, cFiles, cDelete, cFactory, cLimits, cLimState,
    cPar0,   /* from here on: cPar0 + ScpiDev::Par */
};
constexpr Id par(ScpiDev::Par p) { return (Id)(cPar0 + (uint8_t)p); }
enum : uint8_t { kSet = 1u, kQry = 2u, kArg = 4u /* the set form needs a value */ };

struct Cmd {
    char        pat[51];   /* capitals = short form, [..] = may be left out. In the table: a literal would stay in flash */
    Id          id;
    uint8_t     f;
};

constexpr Cmd kList[] = {
    {"*IDN", cIdn, kQry},
    {"*RST", cRst, kSet},
    {"*CLS", cCls, kSet},
    {"*ESE", cEse, kSet | kQry | kArg},
    {"*ESR", cEsr, kQry},
    {"*SRE", cSre, kSet | kQry | kArg},
    {"*STB", cStb, kQry},
    {"*OPC", cOpc, kSet | kQry},
    {"*WAI", cWai, kSet},
    {"*TST", cTst, kQry},
    {"*TRG", cTrg, kSet},
    {"SYSTem:ERRor[:NEXT]", cErr, kQry},
    {"SYSTem:ERRor:COUNt", cErrCount, kQry},
    {"SYSTem:ERRor:ALL", cErrAll, kQry},
    {"SYSTem:VERSion", cVers, kQry},
    {"SYSTem:FAULt[:LIST]", cFault, kQry},
    {"SYSTem:FAULt:CLEar", cFaultClear, kSet},
    {"SYSTem:HARDware", cHard, kQry},
    {"SYSTem:PANel", cPanel, kQry},
    {"SYSTem:SETTings:COUNt", cSettings, kQry},
    {"SYSTem:STReam", cStream, kQry},
    {"SYSTem:RECord", cRec, kSet | kQry | kArg},
    {"SYSTem:COMMunicate:LAN:ADDRess", cIpAddr, kSet | kQry | kArg},
    {"SYSTem:COMMunicate:LAN:MASK", par(ScpiDev::Par::Mask), kSet | kQry | kArg},
    {"SYSTem:COMMunicate:LAN:DHCP", par(ScpiDev::Par::Dhcp), kSet | kQry | kArg},
    {"SYSTem:COMMunicate:LAN:LINK", cLink, kQry},
    {"SYSTem:COMMunicate:USB:LINK", cUsbLink, kQry},
    {"SYSTem:CAPability", cCap, kQry},
    {"SYSTem:PANel:BRIGhtness", par(ScpiDev::Par::Backlight), kSet | kQry | kArg},
    {"SYSTem:PANel:STARt", par(ScpiDev::Par::StartScreen), kSet | kQry | kArg},
    {"SYSTem:TIME", cTime, kSet | kQry | kArg},
    {"SYSTem:DATE", cDate, kSet | kQry | kArg},
    {"SYSTem:REMote", cRemote, kSet},
    {"SYSTem:LOCal", cRemote, kSet},
    {"SYSTem:RWLock", cRemote, kSet},
    {"SYSTem:RSENse[:STATe]", cSense, kSet | kQry | kArg},
    {"SYSTem:PRESet", cRst, kSet},
    {"OUTPut[:STATe]", cOut, kSet | kQry | kArg},
    {"OUTPut:DISCharge[:STATe]", cDischarge, kSet | kQry | kArg},
    {"[SOURce]:VOLTage[:LEVel][:IMMediate][:AMPLitude]", cVolt, kSet | kQry | kArg},
    {"[SOURce]:CURRent[:LEVel][:IMMediate][:AMPLitude]", cCurr, kSet | kQry | kArg},
    {"[SOURce]:CURRent:LIMit[:AMPLitude]", cCurr, kSet | kQry | kArg},
    {"[SOURce]:VOLTage:PROTection[:LEVel]", cOvp, kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe[:UPPer]", cRange, kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:AUTO", cRangeAuto, kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:ZERO[:IMMediate]", cZero, kSet | kQry},
    {"[SENSe]:CURRent[:DC]:ZERO:FULL", cZeroFull, kSet},
    {"[SENSe]:CURRent[:DC]:ZERO:CLEar", cZeroClear, kSet},
    {"[SENSe]:CURRent[:DC]:ZERO:STATe", cZeroState, kQry},
    {"[SENSe]:CURRent[:DC]:ZERO:SWEep", cZeroSweep, kQry},
    {"[SENSe]:CURRent[:DC]:HIDE", cHide, kSet | kQry | kArg},
    {"[SENSe]:APERture", cAper, kSet | kQry | kArg},
    {"MEASure[:SCALar][:ALL]", cMeas, kQry},
    {"MEASure[:SCALar]:VOLTage[:DC]", cMeasV, kQry},
    {"MEASure[:SCALar]:CURRent[:DC]", cMeasI, kQry},
    {"MEASure[:SCALar]:POWer[:DC]", cMeasP, kQry},
    {"READ[:ALL]", cMeas, kQry},
    {"ACQuire[:STATe]", cAcq, kSet | kQry | kArg},
    {"ACQuire:SRATe", cAcqRate, kQry},
    {"ACQuire:PORT", cAcqPort, kQry},
    {"STATus:OPERation[:EVENt]", cOperEv, kQry},
    {"STATus:OPERation:CONDition", cOperCond, kQry},
    {"STATus:OPERation:ENABle", cOperEn, kSet | kQry | kArg},
    {"STATus:QUEStionable[:EVENt]", cQuesEv, kQry},
    {"STATus:QUEStionable:CONDition", cQuesCond, kQry},
    {"STATus:QUEStionable:ENABle", cQuesEn, kSet | kQry | kArg},
    {"STATus:PRESet", cPreset, kSet},
    {"[SOURce]:BATTery", cBatt, kQry},
    {"[SOURce]:BATTery:CURVe", cBattCurve, kSet | kQry | kArg},
    {"[SOURce]:BATTery:CAPacity", par(ScpiDev::Par::BattCap), kSet | kQry | kArg},
    {"[SOURce]:BATTery:SOC", par(ScpiDev::Par::BattSoc), kSet | kQry | kArg},
    {"[SOURce]:BATTery:RESistance", par(ScpiDev::Par::BattRes), kSet | kQry | kArg},
    {"[SOURce]:BATTery:CUToff", par(ScpiDev::Par::BattCut), kSet | kQry | kArg},
    {"[SOURce]:BATTery:SPEed", par(ScpiDev::Par::BattSpeed), kSet | kQry | kArg},
    {"[SOURce]:BATTery:EMPTy", par(ScpiDev::Par::BattEmpty), kSet | kQry | kArg},
    {"[SOURce]:BATTery:STATe", par(ScpiDev::Par::BattState), kSet | kQry | kArg},
    {"[SOURce]:SEQuence", cSeq, kQry},
    {"[SOURce]:SEQuence:CLEar", cSeqClear, kSet},
    {"[SOURce]:SEQuence:ADD", cSeqAdd, kSet | kQry | kArg},
    {"[SOURce]:SEQuence:REPeat", par(ScpiDev::Par::SeqRepeat), kSet | kQry | kArg},
    {"[SOURce]:SEQuence:STATe", par(ScpiDev::Par::SeqState), kSet | kQry | kArg},
    {"[SOURce]:CURRent:PROTection[:LEVel]", par(ScpiDev::Par::OverCurr), kSet | kQry | kArg},
    {"[SOURce]:CURRent:PROTection:DELay", par(ScpiDev::Par::OverDelay), kSet | kQry | kArg},
    {"[SOURce]:POWer:LIMit", par(ScpiDev::Par::Power), kSet | kQry | kArg},
    {"[SOURce]:VOLTage:MAXimum", par(ScpiDev::Par::MaxVolt), kSet | kQry | kArg},
    {"[SOURce]:CURRent:MAXimum", par(ScpiDev::Par::MaxCurr), kSet | kQry | kArg},
    {"OUTPut:RELay", par(ScpiDev::Par::Relay), kSet | kQry | kArg},
    {"OUTPut:RELay:CHARge", par(ScpiDev::Par::ChargeFirst), kSet | kQry | kArg},
    {"OUTPut:DISCharge:AUTO", par(ScpiDev::Par::DisAuto), kSet | kQry | kArg},
    {"OUTPut:DISCharge:TIME", par(ScpiDev::Par::DisTime), kSet | kQry | kArg},
    {"OUTPut:PROTection:SHORt", par(ScpiDev::Par::ShortGuard), kSet | kQry | kArg},
    {"OUTPut:MODE", cMode, kQry},
    {"[SENSe]:CURRent[:DC]:RANGe:MODE", par(ScpiDev::Par::RangeMode), kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:LOW", par(ScpiDev::Par::RangeLow), kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:MID", par(ScpiDev::Par::RangeMid), kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:PARTs", par(ScpiDev::Par::RangeParts), kSet | kQry | kArg},
    {"[SENSe]:CURRent[:DC]:RANGe:TIME", cRangeTime, kQry},
    {"[SENSe]:CURRent[:DC]:CALibration[:IMMediate]", cCurCal, kSet},   /* nothing connected, 4 minutes, up to 15 V */
    {"[SENSe]:CURRent[:DC]:CALibration:STATe", cCurCalStat, kQry},
    {"[SENSe]:CURRent[:DC]:CALibration:ABORt", cCurCalAbort, kSet},
    {"[SENSe]:CURRent[:DC]:RANGe:STATe", cRangeState, kQry},   /* 0 fits, 1 over a fixed range, 2 LOW and 3 MID left for HIGH */
    {"CALibration:STATe", cCal, kQry},
    {"CALibration:POINt", cCalPoint, kSet | kArg},
    {"CALibration:SAVE", cCalSave, kSet},
    {"CALibration:ABORt", cCalAbort, kSet},
    {"TRIGger:PORT", par(ScpiDev::Par::TrigPort), kSet | kQry | kArg},
    {"TRIGger:EDGE", par(ScpiDev::Par::TrigEdge), kSet | kQry | kArg},
    {"TRIGger:PULSe", cPulse, kSet | kQry | kArg},
    {"TRIGger:ACTion", par(ScpiDev::Par::TrigAct), kSet | kQry | kArg},
    {"TRIGger:WHEN", par(ScpiDev::Par::TrigWhen), kSet | kQry | kArg},
    {"TRIGger:EVENt", cPulsesIn, kQry},   /* run, count, newest first */
    {"DIGital:LEVel", cLogicLevel, kQry},
    {"DIGital:STATe", cLogicPins, kQry},
    {"DIGital:DIRection", cDigDir, kSet | kQry | kArg},
    {"DIGital:OUTPut", cDigOut, kSet | kQry | kArg},
    {"DIGital:LISTen", cDigList, kSet | kQry | kArg},
    {"DIGital:ENABle", par(ScpiDev::Par::Logic), kSet | kQry | kArg},
    {"SYSTem:REBoot", cReboot, kSet},
    {"SYSTem:POWer:SOURce", cSupply, kQry},
    {"SYSTem:FAULt:LOG", cFaultLog, kQry},
    {"SYSTem:COMMunicate:DRIVer", cDriver, kQry},
    {"[SENSe]:CURRent[:DC]:ZERO:AUTO", par(ScpiDev::Par::StartZero), kSet | kQry | kArg},
    {"MMEMory:CATalog", cFiles, kQry | kArg},
    {"MMEMory:DELete", cDelete, kSet | kArg},
    {"SYSTem:FACTory", cFactory, kSet},
    {"OUTPut:MODE:EVENt", cLimits, kQry},
    {"[SOURce]:CURRent:LIMit:MODE", par(ScpiDev::Par::AtLimit), kSet | kQry | kArg},
    {"[SOURce]:CURRent:LIMit:DELay", par(ScpiDev::Par::LimitDelay), kSet | kQry | kArg},
    {"[SOURce]:CURRent:LIMit:STATe", cLimState, kQry},
};

/* The search runs from RAM over kKeys: reading every pattern from flash held the main loop 2 ms a command, up to 10 [V].
 * The patterns stay in flash, read for the few whose key fits. Packed by the compiler from kList: id, f, pattern, 0. In the V5F image the
 * pattern is folded as its printf texts are, with pairs of its own (tools/fmt_pack.py): 1.3 kB less. */
struct Folded {
    char    b[sizeof(Cmd::pat)];
    uint8_t n;
};
constexpr Folded fold(const char *p)
{
    Folded t{};
    for (; p[t.n]; t.n++) {
        t.b[t.n] = p[t.n];
    }
#if defined(Core_V5F)
    for (uint8_t k = 0u; k < 64u && kScpiPairs[k] != 0u; k++) {
        const char a = (char)(kScpiPairs[k] & 0xFFu), b = (char)(kScpiPairs[k] >> 8);
        uint8_t    n = 0u;
        for (uint8_t i = 0u; i < t.n; n++) {
            const bool two = i + 1u < t.n && t.b[i] == a && t.b[i + 1u] == b;
            t.b[n]         = two ? (char)(0x80u + k) : t.b[i];
            i              = (uint8_t)(i + (two ? 2u : 1u));
        }
        t.n = n;
    }
#endif
    return t;
}
constexpr uint32_t packedBytes()
{
    uint32_t n = 0u;
    for (const Cmd &c : kList) {
        n += fold(c.pat).n + 3u;
    }
    return n;
}
struct Packed {
    char b[packedBytes()];
};
constexpr Packed pack()
{
    Packed   t{};
    uint32_t n = 0u;
    for (const Cmd &c : kList) {
        const Folded p = fold(c.pat);
        t.b[n++] = (char)c.id;
        t.b[n++] = (char)c.f;
        for (uint8_t i = 0u; i < p.n; i++) {
            t.b[n++] = p.b[i];
        }
        n++;
    }
    return t;
}
PA_COLD_DATA constexpr Packed kCmds = pack();

/* The first three letters of a node: the same in the short and the long form. Never 0. */
constexpr uint8_t nodeKey(const char *p, uint8_t n)
{
    const uint32_t a = (uint32_t)(uint8_t)p[0] & 31u;
    const uint32_t b = n > 1u ? (uint32_t)(uint8_t)p[1] & 31u : 0u;
    const uint32_t c = n > 2u ? (uint32_t)(uint8_t)p[2] & 31u : 0u;
    const uint32_t k = (a * 37u + b * 101u + c * 11u) & 255u;
    return (uint8_t)(k == 0u ? 1u : k);
}
constexpr uint16_t nodeBit(uint8_t key) { return (uint16_t)(1u << ((key ^ (key >> 4)) & 15u)); }
constexpr uint32_t kCmdN = sizeof kList / sizeof kList[0];
struct Keys {
    uint16_t need[kCmdN];   /* the bits of the nodes a header must have */
    uint8_t  last[kCmdN];   /* key of the last of them ... */
    uint8_t  len[kCmdN];    /* ... kEnds: nothing may follow it. Lengths stay under 128 */
};
constexpr uint8_t kEnds = 0x80u;
constexpr Keys keys()
{
    Keys t{};
    for (uint32_t i = 0; i < kCmdN; i++) {
        const char *p   = kList[i].pat;
        bool        opt = false;
        while (*p) {
            if (*p == '[' || *p == ']' || *p == ':') {
                opt = *p == '[' ? true : *p == ']' ? false : opt;
                p++;
                continue;
            }
            uint8_t n = 0u;
            while (p[n] && p[n] != ':' && p[n] != '[' && p[n] != ']') {
                n++;
            }
            if (!opt) {
                t.last[i] = nodeKey(p, n);
                t.need[i] = (uint16_t)(t.need[i] | nodeBit(t.last[i]));
            }
            t.len[i] = opt ? 0u : kEnds;
            p += n;
        }
        t.len[i] = (uint8_t)(t.len[i] | fold(kList[i].pat).n);
    }
    return t;
}
#if defined(__riscv)
__attribute__((section(".itcm.const")))
#endif
constexpr Keys kKeys = keys();

struct Hit {
    Id      id;
    uint8_t f;   /* 0 = no such command */
};

struct ErrText {
    int16_t     code;
    const char *text;
};
PA_COLD_DATA const ErrText kErrText[] = {
    {0, "No error"},
    {-102, "Syntax error"},
    {-104, "Data type error"},
    {-108, "Parameter not allowed"},
    {-109, "Missing parameter"},
    {-113, "Undefined header"},
    {-131, "Invalid suffix"},
    {-200, "Execution error"},
    {-221, "Settings conflict"},
    {-222, "Data out of range"},
    {-224, "Illegal parameter value"},
    {-230, "Data corrupt or stale"},
    {-250, "Mass storage error"},
    {-252, "Missing media"},
    {-256, "File name not found"},
    {-257, "File name error"},
    {-350, "Queue overflow"},
    {-363, "Input buffer overrun"},
    {-365, ""},   /* the reason alone */
    {-410, "Query INTERRUPTED"},
    {-430, "Query DEADLOCKED"},
};

inline char up(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
inline bool  space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

PA_COLD bool word(const char *a, const char *b)   /* b in capitals */
{
    while (*a && up(*a) == *b) {
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* ---------------------------------------------------------------- headers */

struct Node {
    const char *s;
    uint8_t     n;
    bool        opt;
};

PA_HOT uint8_t split(const char *p, Node *v, uint8_t max)
{
    uint8_t k = 0u;
    bool    opt = false;
    while (*p && k < max) {
        if (*p == '[' || *p == ']' || *p == ':') {
            opt = *p == '[' ? true : *p == ']' ? false : opt;
            p++;
            continue;
        }
        v[k].s   = p;
        v[k].opt = opt;
        while (*p && *p != ':' && *p != '[' && *p != ']') {
            p++;
        }
        v[k].n = (uint8_t)(p - v[k].s);
        k++;
    }
    return *p ? (uint8_t)0xFFu : k;
}

PA_HOT bool node(const Node &pat, const Node &h)   /* short or long form, a trailing 1 allowed */
{
    uint8_t sh = 0u;
    while (sh < pat.n && !(pat.s[sh] >= 'a' && pat.s[sh] <= 'z')) {
        sh++;
    }
    const uint8_t n = h.n > 1u && h.s[h.n - 1u] == '1' ? (uint8_t)(h.n - 1u) : h.n;
    if (n != sh && n != pat.n) {
        return false;
    }
    for (uint8_t i = 0; i < n; i++) {
        if (up(h.s[i]) != up(pat.s[i])) {
            return false;
        }
    }
    return true;
}

PA_HOT bool match(const Node *p, uint8_t pn, const Node *h, uint8_t hn)
{
    for (;;) {
        if (pn == 0u) {
            return hn == 0u;
        }
        if (p->opt && match(p + 1, (uint8_t)(pn - 1u), h, hn)) {
            return true;
        }
        if (hn == 0u || !node(*p, *h)) {
            return false;
        }
        p++;
        h++;
        pn--;
        hn--;
    }
}

PA_HOT Hit find(const char *hdr)
{
    Node h[6], p[6];
    const uint8_t hn = split(hdr, h, 6u);
    if (hn == 0u || hn == 0xFFu) {
        return {cIdn, 0u};
    }
    uint16_t have = 0u;
    uint8_t  key  = 0u;   /* of its last node */
    for (uint8_t k = 0u; k < hn; k++) {
        key  = nodeKey(h[k].s, h[k].n > 1u && h[k].s[h[k].n - 1u] == '1' ? (uint8_t)(h[k].n - 1u) : h[k].n);
        have = (uint16_t)(have | nodeBit(key));
    }
    const char *t = kCmds.b;
    for (uint32_t i = 0u; i < kCmdN; t += (kKeys.len[i] & (uint8_t)~kEnds) + 3u, i++) {
        if ((kKeys.need[i] & (uint16_t)~have) != 0u || ((kKeys.len[i] & kEnds) != 0u && kKeys.last[i] != key)) {
            continue;   /* nearly all of the table ends here: a pattern read from flash costs 20 us [V] 12-24 */
        }
        char    pat[sizeof(Cmd::pat)];
        uint8_t n = 0u;
        for (Fmt::Text x(t + 2, PA_PAIRS); (pat[n] = *x) != '\0'; ++x) {
            n++;
        }
        const uint8_t pn = split(pat, p, 6u);
        if (match(p, pn, h, hn)) {
            return {(Id)(uint8_t)t[0], (uint8_t)t[1]};
        }
    }
    return {cIdn, 0u};
}

/* ---------------------------------------------------------------- values */

/* A number with its unit ('V', 'A', 'S', 'W', 'H' = Ah, 'O' = Ohm, '%'; 0 = none), times 10^exp: millionths, or whole
 * without a unit. 0 = fine, else the error. */
PA_COLD int16_t number(const char *s, char unit, uint32_t &out, int32_t exp = 6)
{
    bool     neg = false, dot = false, any = false;
    uint32_t m = 0u;
    int32_t  e = unit ? exp : 0;
    if (*s == '+' || *s == '-') {
        neg = *s++ == '-';
    }
    for (; (*s >= '0' && *s <= '9') || (*s == '.' && !dot); s++) {
        if (*s == '.') {
            dot = true;
            continue;
        }
        any = true;
        if (m < 100000000u) {
            m = m * 10u + (uint32_t)(*s - '0');
            e -= dot ? 1 : 0;
        } else {
            e += dot ? 0 : 1;
        }
    }
    if (!any) {
        return -104;
    }
    if (up(*s) == 'E' && ((s[1] >= '0' && s[1] <= '9') || ((s[1] == '-' || s[1] == '+') && s[2] >= '0' && s[2] <= '9'))) {
        s++;
        const bool en = *s == '-';
        if (*s == '-' || *s == '+') {
            s++;
        }
        int32_t x = 0;
        for (; *s >= '0' && *s <= '9'; s++) {
            x = x < 100 ? x * 10 + (*s - '0') : x;
        }
        e += en ? -x : x;
    }
    while (space(*s)) {
        s++;
    }
    if (*s) {
        if (unit == 0) {
            return -131;
        }
        const char c = up(*s);
        if (unit != 'O' && (c == 'M' || c == 'U' || c == 'N' || c == 'K')) {   /* MOHM is a megaohm in SCPI: not taken */
            e += c == 'M' ? -3 : c == 'U' ? -6 : c == 'N' ? -9 : 3;
            s++;
        }
        const char one[2] = {unit, '\0'};
        if (!word(s, unit == 'O' ? "OHM" : unit == 'H' ? "AH" : one)) {
            return -131;
        }
    }
    for (; e > 0 && m; e--) {
        if (m > 0xFFFFFFFFu / 10u) {
            return -222;
        }
        m *= 10u;
    }
    for (; e < 0 && m; e++) {
        m = e == -1 ? (m + 5u) / 10u : m / 10u;
    }
    if (neg && m) {
        return -222;
    }
    out = m;
    return 0;
}

PA_COLD int16_t value(const char *s, char unit, uint32_t lo, uint32_t hi, uint32_t def, uint32_t &out)
{
    const bool text = up(*s) >= 'A' && up(*s) <= 'Z';   /* a number skips the six words */
    if (text && (word(s, "MIN") || word(s, "MINIMUM"))) {
        out = lo;
    } else if (text && (word(s, "MAX") || word(s, "MAXIMUM"))) {
        out = hi;
    } else if (text && (word(s, "DEF") || word(s, "DEFAULT"))) {
        out = def;
    } else {
        const int16_t e = number(s, unit, out);
        if (e) {
            return e;
        }
        if (out < lo || out > hi) {
            return -222;
        }
    }
    return 0;
}

PA_COLD int16_t boolean(const char *s, bool &on)
{
    if (word(s, "ON") || word(s, "OFF")) {
        on = up(s[1]) == 'N';
        return 0;
    }
    uint32_t v;
    const int16_t e = number(s, 0, v);
    on = v != 0u;
    return e;
}

/* The next value of a list, without the spaces around it; the line moves on past it. "" = there is none. */
PA_HOT char *item(char *&p)
{
    while (space(*p)) {
        p++;
    }
    char *a = p;
    while (*p && *p != ',') {
        p++;
    }
    char *e = p;
    if (*p) {
        p++;
    }
    while (e > a && space(e[-1])) {
        e--;
    }
    *e = '\0';
    return a;
}

/* One of "AUTO,OPEN,CLOSed", short or long: its place, 0xFF = none */
PA_COLD uint8_t choice(const char *a, const char *list)
{
    const size_t n = strlen(a);
    for (uint8_t k = 0u; *list; k++) {
        size_t len = 0u, sh = 0u;
        for (; list[len] && list[len] != ','; len++) {
            sh += list[len] >= 'a' ? 0u : 1u;
        }
        size_t i = 0u;
        while (i < n && i < len && up(a[i]) == up(list[i])) {
            i++;
        }
        if (n != 0u && i == n && (n == sh || n == len)) {
            return k;
        }
        list += len + (list[len] ? 1u : 0u);
    }
    return 0xFFu;
}
/* ... and the short form of the k-th */
PA_COLD void choiceName(char *d, uint8_t k, const char *list)
{
    for (; k && *list; list++) {
        k = (uint8_t)(k - (*list == ',' ? 1u : 0u));
    }
    for (; *list && *list != ','; list++) {
        if (*list < 'a') {
            *d++ = *list;
        }
    }
    *d = '\0';
}

/* "192.168.1.47", with or without quotes */
PA_COLD bool address(const char *s, uint32_t &ip)
{
    const char q = *s == '"' || *s == '\'' ? *s++ : '\0';
    ip = 0u;
    for (uint8_t i = 0u; i < 4u; i++) {
        uint32_t v = 0u, n = 0u;
        for (; *s >= '0' && *s <= '9' && n < 4u; s++, n++) {
            v = v * 10u + (uint32_t)(*s - '0');
        }
        if (n == 0u || v > 255u || (i < 3u && *s++ != '.')) {
            return false;
        }
        ip = ip << 8 | v;
    }
    return q ? *s == q && s[1] == '\0' : *s == '\0';
}

/* Unix seconds and the calendar (H. Hinnant's days from civil), 32 bits: 1970 to 2105 */
PA_COLD uint32_t daysOf(uint32_t y, uint32_t m, uint32_t d)
{
    y -= m <= 2u ? 1u : 0u;
    const uint32_t era = y / 400u, yoe = y - era * 400u;
    const uint32_t doy = (153u * (m > 2u ? m - 3u : m + 9u) + 2u) / 5u + d - 1u;
    return era * 146097u + yoe * 365u + yoe / 4u - yoe / 100u + doy - 719468u;
}

/* ---------------------------------------------------------------- answers */

PA_HOT void put(Session &s, const char *t)   /* one turn a character: from flash a long answer took 0.15 ms more */
{
    if (s.outN && s.outN < CFG_SCPI_OUT - 2u) {
        s.out[s.outN++] = ';';
    }
    for (Fmt::Text x(t); *x && s.outN < CFG_SCPI_OUT - 2u; ++x) {   /* room for the newline */
        s.out[s.outN++] = *x;
    }
}
PA_HOT void putU(Session &s, uint32_t v)
{
    char b[12];
    Fmt::format(b, sizeof(b), "%lu", (unsigned long)v);
    put(s, b);
}
/* mag / 10^dec */
PA_HOT char *dec(char *b, size_t n, bool neg, uint32_t mag, uint8_t digits)
{
    uint32_t p = 1u;
    for (uint8_t i = 0; i < digits; i++) {
        p *= 10u;
    }
    Fmt::format(b, n, "%s%lu.%0*lu", neg && mag ? "-" : "", (unsigned long)(mag / p), (int)digits, (unsigned long)(mag % p));
    return b;
}
PA_HOT void putMicro(Session &s, uint32_t v)
{
    char b[20];
    put(s, dec(b, sizeof(b), false, v, 6u));
}

/* One more value of the same answer. from: outN before its first value */
PA_COLD void more(Session &s, uint16_t from, const char *t)
{
    const uint16_t at = s.outN;
    put(s, t);
    if (at != from && at < s.outN) {
        s.out[at] = ',';
    }
}
PA_COLD void moreMicro(Session &s, uint16_t from, uint32_t v)
{
    char b[20];
    more(s, from, dec(b, sizeof(b), false, v, 6u));
}
PA_COLD void moreU(Session &s, uint16_t from, uint32_t v)
{
    char b[12];
    Fmt::format(b, sizeof(b), "%lu", (unsigned long)v);
    more(s, from, b);
}
PA_COLD void putIp(Session &s, uint32_t ip)
{
    char b[20];
    Fmt::format(b, sizeof(b), "\"%u.%u.%u.%u\"", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255u), (unsigned)(ip >> 8 & 255u),
                (unsigned)(ip & 255u));
    put(s, b);
}

uint32_t mag64(int64_t v)
{
    const uint64_t a = (uint64_t)(v < 0 ? -v : v);
    return a > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)a;
}

PA_COLD void putMeas(Session &s, uint8_t what, const ScpiDev::Meas &m)
{
    char    b[64];
    size_t  n = 0u;
    if (what & 1u) {
        dec(b, sizeof(b), m.uv < 0, (uint32_t)(m.uv < 0 ? -m.uv : m.uv), 6u);
        n = strlen(b);
    }
    if (what & 2u) {
        if (n) {
            b[n++] = ',';
        }
        if (m.none) {
            strcpy(b + n, "9.91E+37");
        } else if (m.over) {
            strcpy(b + n, "9.9E+37");   /* SCPI: over range */
        } else {
            dec(b + n, sizeof(b) - n, m.na < 0, mag64(m.na), 9u);
        }
        n = strlen(b);
    }
    if (what & 4u) {
        if (n) {
            b[n++] = ',';
        }
        const int64_t fw = (int64_t)m.uv * m.na;   /* 1e-15 W */
        if (m.none) {
            strcpy(b + n, "9.91E+37");
        } else if (m.over) {
            strcpy(b + n, "9.9E+37");
        } else if (mag64(fw / 1000000) < 4000000000u) {
            dec(b + n, sizeof(b) - n, fw < 0, mag64(fw / 1000000), 9u);
        } else {
            dec(b + n, sizeof(b) - n, fw < 0, mag64(fw / 1000000000), 6u);
        }
    }
    put(s, b);
}

PA_HOT void errText(char *b, size_t n, const Scpi::Err &e)
{
    const char *t = "Error";
    for (const ErrText &x : kErrText) {
        if (x.code == e.code) {
            t = x.text;
            break;   /* "No error" comes first: the rest of the list stays unread */
        }
    }
    Fmt::format(b, n, "%d,\"%s%s%s\"", (int)e.code, t, e.why && *t ? "; " : "", e.why ? e.why : "");
}

PA_HOT Scpi::Err popErr(Session &s)
{
    Scpi::Err e = {0, nullptr};
    if (s.errN) {
        e = s.err[0];
        s.errN--;
        for (uint8_t i = 0; i < s.errN; i++) {
            s.err[i] = s.err[i + 1u];
        }
    }
    return e;
}

/* ---------------------------------------------------------------- status */

uint16_t operCond()
{
    return (uint16_t)((ScpiDev::out() == ScpiDev::Out::On ? (uint32_t)kOperOn : 0u) |
                      (ScpiDev::acqOn() ? (uint32_t)kOperAcq : 0u));
}

void latch(Session &s)
{
    const uint16_t o = operCond(), q = ScpiDev::questionable();
    s.operEv  = (uint16_t)(s.operEv | (o & ~s.operWas));
    s.quesEv  = (uint16_t)(s.quesEv | (q & ~s.quesWas));
    s.operWas = o;
    s.quesWas = q;
}

/* ---------------------------------------------------------------- one command */

PA_COLD void result(Session &s, const char *why)
{
    if (why) {
        Scpi::error(s, -221, why);
    }
}

/* The settings with one value, in the order of ScpiDev::Par. kind: a unit of number(), 'n' a whole number, 'b' on or off,
 * 'w' one of the words, 'i' an address. */
struct ParDef {
    char kind;
    union {
        uint32_t    lo;
        const char *words;   /* kind 'w' */
    };
    uint32_t hi, def;
    constexpr ParDef(char k, uint32_t l, uint32_t h, uint32_t d) : kind(k), lo(l), hi(h), def(d) {}
    constexpr explicit ParDef(const char *w) : kind('w'), words(w), hi(0u), def(0u) {}
};
PA_COLD_DATA constexpr ParDef kPars[] = {
    {'H', CFG_BATT_CAP_MIN_UAH, CFG_BATT_CAP_MAX_UAH, 1000000u},
    {'%', 0u, 100000000u, 100000000u},
    {'O', 0u, CFG_BATT_RES_MAX_MOHM * 1000u, 0u},
    {'V', 0u, CFG_BATT_MAX_UV, 0u},
    {'n', 1u, 100u, 1u},
    ParDef("OFF,HOLD"),
    ParDef("OFF,ON,PAUSe"),
    {'n', 1u, CFG_SEQ_REPEATS, 1u},
    {'b', 0u, 1u, 0u},
    ParDef("AUTO,OPEN,CLOSed"),
    {'b', 0u, 1u, 0u},
    {'S', CFG_DISCHARGE_MIN_MS * 1000u, CFG_DISCHARGE_MAX_MS * 1000u, CFG_DISCHARGE_MAX_MS * 1000u},
    {'b', 0u, 1u, 0u},
    {'A', 1000u, CFG_ISET_MAX_MA * 1000u, CFG_ISET_MAX_MA * 1000u},
    {'S', 0u, CFG_OCP_DELAY_MAX_US, CFG_OCP_DELAY_US},
    {'b', 0u, 1u, 1u},
    {'W', CFG_LDO_P_MIN_MW * 1000u, CFG_LDO_P_MAX_MW * 1000u, CFG_LDO_P_MAX_MW * 1000u},
    {'V', 0u, CFG_VOUT_MAX_MV * 1000u, CFG_VOUT_MAX_MV * 1000u},
    {'A', 1000u, CFG_ISET_MAX_MA * 1000u, CFG_ISET_MAX_MA * 1000u},
    ParDef("SOFT"),
    {'A', CFG_RLIM_LOW_MIN_UA, CFG_RLIM_LOW_MAX_UA, 400u},
    {'A', CFG_RLIM_MID_MIN_MA * 1000u, CFG_RLIM_MID_MAX_MA * 1000u, 20000u},
    {'n', 0u, 100u, 100u},
    ParDef("HOME,GRAPH"),
    {'b', 0u, 1u, 1u},
    {'i', 0u, 0u, 0u},
    {'i', 0u, 0u, 0u},
    ParDef("OFF,IN,OUT"),
    ParDef("RISE,FALL"),
    ParDef("NONE,ON,OFF,SEQuence"),
    ParDef("BUS,ON,OFF,LIMit,STEP,FAULt"),
    {'b', 0u, 1u, 0u},
    {'b', 0u, 1u, 1u},
    ParDef("HOLD,FOLD,TRIP"),
    {'S', CFG_LIMOFF_MIN_MS * 1000u, CFG_LIMOFF_MAX_MS * 1000u, CFG_LIMOFF_MS * 1000u},
    ParDef("OLD,NEW"),
};
static_assert(sizeof(kPars) / sizeof(kPars[0]) == (size_t)ScpiDev::Par::RangeParts + 1u, "one line per ScpiDev::Par");

PA_COLD void setPar(Session &s, ScpiDev::Par p, uint32_t v)
{
    const char *why = ScpiDev::set(p, v);
    if (why == ScpiDev::kBusy) {
        s.wait = Wait::Par;
        s.what = (uint8_t)p;
        s.parV = v;
        return;
    }
    result(s, why);
}

PA_COLD int16_t parameter(Session &s, ScpiDev::Par p, bool q, char *arg)
{
    const ParDef &d = kPars[(uint8_t)p];
    const char    u = d.kind == 'n' ? '\0' : d.kind;
    uint32_t      v = 0u;
    int16_t       e = 0;
    bool          on;
    char          b[8];
    if (q && *arg && (d.kind == 'b' || d.kind == 'w' || d.kind == 'i')) {
        return -108;
    }
    if (q) {
        v = ScpiDev::get(p);
        if (*arg && (e = value(arg, u, d.lo, d.hi, d.def, v)) != 0) {
            return e;
        }
        if (d.kind == 'w') {
            choiceName(b, (uint8_t)v, d.words);
            put(s, b);
        } else if (d.kind == 'i') {
            putIp(s, v);
        } else if (u == '\0' || d.kind == 'b') {
            putU(s, v);
        } else {
            putMicro(s, v);
        }
        return 0;
    }
    if (d.kind == 'b') {
        e = boolean(arg, on);
        v = e == 0 && on ? 1u : 0u;
    } else if (d.kind == 'w') {
        v = choice(arg, d.words);
        e = v == 0xFFu ? -224 : 0;
    } else if (d.kind == 'i') {
        const bool ok = address(arg, v);
        const uint32_t low = ~v;   /* a mask: ones, then at least two zeros. An address: not 0, 127 or over 223 */
        const uint32_t top = v >> 24;
        e = !ok ? -104 : (p == ScpiDev::Par::Mask ? v == 0u || low < 3u || (low & (low + 1u)) != 0u : top == 0u || top == 127u || top > 223u) ? -222 : 0;
    } else {
        e = value(arg, u, d.lo, d.hi, d.def, v);
        if (e == 0 && p == ScpiDev::Par::BattSpeed && v != 1u && v != 10u && v != 100u) {
            e = -222;
        }
    }
    if (e == 0) {
        setPar(s, p, v);
    }
    return e;
}

PA_COLD_DATA constexpr char kShapes[] = "STEP,RAMP,HOLD,SIN,SQU";
constexpr int32_t kTickExp = CFG_SEQ_TICK_US == 100u ? 4 : -1;   /* seconds to ticks: a power of ten */
static_assert(kTickExp == 4, "sequence times are read in ticks of 100 us");

/* <shape>,<V>,<A>,<ramp s>,<hold s>,<stop A or 0> */
PA_COLD int16_t seqAdd(Session &s, char *p)
{
    ScpiDev::Step t = {};
    t.shape = choice(item(p), kShapes);
    if (t.shape == 0xFFu) {
        return -224;
    }
    uint32_t v[5];
    for (uint8_t i = 0u; i < 5u; i++) {
        const char *a = item(p);
        if (*a == '\0') {
            return -109;
        }
        const char    u = i == 0u ? 'V' : i == 2u || i == 3u ? 'S' : 'A';
        const int16_t e = number(a, u, v[i], u == 'S' ? kTickExp : 6);
        if (e) {
            return e;
        }
    }
    if (*p) {
        return -108;
    }
    const bool wave = t.shape >= 3u;   /* ramp: one period, hold: how long in all */
    if (v[0] > ScpiDev::get(ScpiDev::Par::MaxVolt) || v[1] == 0u || v[1] > ScpiDev::get(ScpiDev::Par::MaxCurr) || v[2] > CFG_SEQ_MAX_TICKS ||
        v[3] > CFG_SEQ_MAX_TICKS || v[4] > CFG_ISET_MAX_MA * 1000u || (wave && (v[2] < CFG_SEQ_PERIOD_MIN || v[3] == 0u))) {
        return -222;
    }
    t.uv     = v[0];
    t.ua     = v[1];
    t.ramp   = v[2];
    t.hold   = v[3];
    t.stopUa = v[4];
    result(s, ScpiDev::seqAdd(t));
    return 0;
}

PA_COLD int16_t seqStep(Session &s, const char *arg)
{
    uint32_t      n = 0u;
    ScpiDev::Step t = {};
    if (*arg == '\0') {
        return -109;
    }
    if (const int16_t e = number(arg, 0, n)) {
        return e;
    }
    if (n == 0u || !ScpiDev::seqStep(n - 1u, t)) {
        return -222;
    }
    char           b[24];
    const uint16_t from = s.outN;
    choiceName(b, t.shape, kShapes);
    more(s, from, b);
    moreMicro(s, from, t.uv);
    moreMicro(s, from, t.ua);
    more(s, from, dec(b, sizeof(b), false, t.ramp, 4u));
    more(s, from, dec(b, sizeof(b), false, t.hold, 4u));
    moreMicro(s, from, t.stopUa);
    return 0;
}

PA_COLD int16_t battCurve(Session &s, char *p)
{
    uint32_t uv[21];
    for (uint32_t &v : uv) {
        const char *a = item(p);
        if (*a == '\0') {
            return -109;
        }
        if (const int16_t e = number(a, 'V', v)) {
            return e;
        }
    }
    if (*p) {
        return -108;
    }
    for (uint8_t i = 0u; i < 21u; i++) {
        if (uv[i] > CFG_BATT_MAX_UV || (i != 0u && uv[i] < uv[i - 1u])) {
            return -222;
        }
    }
    if (uv[20] == 0u) {
        return -222;
    }
    result(s, ScpiDev::battCurve(uv));
    return 0;
}

PA_COLD_DATA constexpr char kCalItems[] = "VSET,LDO,ADS0,ADS1,LOW,MID,HIGH,ISET";

/* <item>,<n>: the unit's reading is taken, or the output set. <item>,<n>,<the meter's value>: the point is done */
PA_COLD int16_t calPoint(Session &s, char *p)
{
    const uint8_t which = choice(item(p), kCalItems);
    if (which == 0xFFu) {
        return -224;
    }
    const char *a = item(p);
    uint32_t    n = 0u, v = 0u;
    if (*a == '\0') {
        return -109;
    }
    if (const int16_t e = value(a, 0, 1u, which == 7u ? 5u : 2u, 1u, n)) {
        return e;
    }
    a = item(p);
    if (*p) {
        return -108;
    }
    if (*a == '\0') {
        result(s, ScpiDev::calPoint(which, (uint8_t)n));
        return 0;
    }
    if (const int16_t e = which < 4u ? number(a, 'V', v) : number(a, 'A', v, 9)) {
        return e;
    }
    result(s, ScpiDev::calValue(which, (uint8_t)n, v));
    return 0;
}

/* SYST:TIME h,m,s and SYST:DATE y,m,d */
PA_COLD int16_t clock(Session &s, bool date, bool q, char *p)
{
    uint32_t   t = 0u, v[3] = {0u, 0u, 0u};
    const bool have = ScpiDev::clock(t);
    if (q) {
        if (*p) {
            return -108;
        }
        if (!have) {
            Scpi::error(s, -221, "clock not set");
            return 0;
        }
        const uint32_t sec = t % 86400u;
        if (date) {
            Scpi::dateOf(t / 86400u, v[0], v[1], v[2]);
        } else {
            v[0] = sec / 3600u;
            v[1] = sec / 60u % 60u;
            v[2] = sec % 60u;
        }
        const uint16_t from = s.outN;
        for (const uint32_t x : v) {
            moreU(s, from, x);
        }
        return 0;
    }
    for (uint32_t &x : v) {
        const char *a = item(p);
        if (*a == '\0') {
            return -109;
        }
        if (const int16_t e = number(a, 0, x)) {
            return e;
        }
    }
    if (*p) {
        return -108;
    }
    if (date) {
        if (v[0] < 2020u || v[0] > 2099u || v[1] < 1u || v[1] > 12u || v[2] < 1u || v[2] > 31u) {
            return -222;
        }
        const uint32_t days = daysOf(v[0], v[1], v[2]);
        uint32_t       y, m, d;
        Scpi::dateOf(days, y, m, d);
        if (d != v[2]) {
            return -222;   /* no such day in this month */
        }
        t = days * 86400u + (have ? t % 86400u : 0u);
    } else {
        if (v[0] > 23u || v[1] > 59u || v[2] > 59u) {
            return -222;
        }
        if (!have) {
            Scpi::error(s, -221, "set the date first");
            return 0;
        }
        t = t - t % 86400u + v[0] * 3600u + v[1] * 60u + v[2];
    }
    result(s, ScpiDev::setClock(t));
    return 0;
}

/* a list as long as n: put() would cut it short, and a cut list looks like a whole one */
PA_COLD bool listFits(Session &s, uint16_t n)
{
    if (s.outN + n < CFG_SCPI_OUT - 2u) {
        return true;
    }
    Scpi::error(s, -221, "ask for this list alone");
    return false;
}

/* <code>,"<name>",<s ago>,<value>, newest first */
PA_COLD void faultLog(Session &s)
{
    if (!listFits(s, CFG_FAULT_LOG_ENTRIES * 48u)) {
        return;
    }
    const uint16_t   from = s.outN;
    char             b[48];
    ScpiDev::LogLine l;
    uint8_t          i = 0u;
    for (; ScpiDev::faultLog(i, l); i++) {
        Fmt::format(b, sizeof(b), "%u,\"%s\"", (unsigned)l.code, l.name);
        more(s, from, b);
        if (l.before) {
            more(s, from, "9.91E+37");
        } else {
            moreU(s, from, l.ago);
        }
        moreU(s, from, l.value);
    }
    if (i == 0u) {
        put(s, "0,\"No fault\",0,0");
    }
}

PA_COLD int16_t cardDelete(Session &s, char *a)
{
    const char q = *a == '"' || *a == '\'' ? *a++ : '\0';
    size_t     n = strlen(a);
    char       name[11];
    if (q != '\0') {
        if (n == 0u || a[n - 1u] != q) {
            return -102;
        }
        n--;
    }
    if (!WebStore::name83(a, n, name)) {
        return -257;
    }
    if (CardOps::unitFile(name)) {
        Scpi::error(s, -221, "the unit needs this file");
    } else if (CardOps::remove(&s, name)) {
        s.wait = Wait::Card;
    } else {
        Scpi::error(s, -250, "SD card in use");
    }
    return 0;
}

/* CardOps is done: "<name>",<bytes>,<y-m-d> for each file, or the error */
PA_COLD void cardAnswer(Session &s, const CardOps::Got &g)
{
    using WebStore::Res;
    if (g.res != Res::Ok) {
        const bool gone = g.res == Res::NoCard || g.res == Res::NoVolume;
        Scpi::error(s, gone ? -252 : g.res == Res::NotFound ? -256 : -250,
                    g.res == Res::Cancelled ? "SD card in use" : g.res == Res::NoVolume ? "no FAT32 on the card" : nullptr);
        return;
    }
    if (g.buf == nullptr || s.what != 0u) {
        return;
    }
    const uint16_t from = s.outN;
    for (uint32_t o = 0u; o + 32u <= g.bytes; o += 32u) {
        const uint8_t *e = g.buf + o;
        char           name[16], b[48], raw[11];
        memcpy(raw, e, 11);
        WebStore::text83(raw, name);
        const uint32_t size = (uint32_t)e[28] | (uint32_t)e[29] << 8 | (uint32_t)e[30] << 16 | (uint32_t)e[31] << 24;
        const uint32_t d    = (uint32_t)e[24] | (uint32_t)e[25] << 8;
        Fmt::format(b, sizeof(b), "\"%s\",%lu,%u-%02u-%02u", name, (unsigned long)size, (unsigned)(1980u + (d >> 9)),
                    (unsigned)(d >> 5 & 15u), (unsigned)(d & 31u));
        more(s, from, b);
    }
    if (g.bytes == 0u) {
        put(s, "\"\",0,0");
    }
}

PA_COLD_DATA const char *const kBus[4] = {"OFF", "SPI", "I2C", "UART"};

PA_COLD_DATA constexpr uint32_t kRangeMaxUa[4] = {0u, CFG_SCPI_RANGE_LOW_UA, CFG_SCPI_RANGE_MID_UA, CFG_ISET_MAX_MA * 1000u};

PA_COLD void run(Session &s, const Hit &c, bool q, char *arg)
{
    int16_t  e  = 0;
    uint32_t v  = 0u;
    bool     on = false;
    char     b[CFG_SCPI_TEXT];
    const uint16_t from = s.outN;
    if (c.id >= cPar0) {
        if (const int16_t bad = parameter(s, (ScpiDev::Par)(c.id - cPar0), q, arg)) {
            Scpi::error(s, bad);
        }
        return;
    }
    switch (c.id) {
    case cIdn:
        ScpiDev::idn(b, sizeof(b));
        put(s, b);
        break;
    case cRst:
        ScpiDev::reset();
        s.aperUs = CFG_SCPI_APER_US;
        s.opc    = false;
        break;
    case cCls:
        s.errN = 0u;
        s.esr = 0u;
        s.operEv = s.quesEv = 0u;
        s.opc = false;
        break;
    case cEse:
    case cSre:
    case cOperEn:
    case cQuesEn: {
        const bool wide = c.id == cOperEn || c.id == cQuesEn;
        uint16_t  &r16  = c.id == cOperEn ? s.operEn : s.quesEn;
        uint8_t   &r8   = c.id == cEse ? s.ese : s.sre;
        if (q) {
            putU(s, wide ? r16 : r8);
        } else if ((e = value(arg, 0, 0u, wide ? 32767u : 255u, 0u, v)) == 0) {
            if (wide) {
                r16 = (uint16_t)v;
            } else {
                r8 = (uint8_t)(c.id == cSre ? v & ~64u : v);
            }
        }
        break;
    }
    case cEsr:
        putU(s, s.esr);
        s.esr = 0u;
        break;
    case cStb:
        putU(s, Scpi::stb(s, s.outN != 0u));
        break;
    case cOpc:
        if (q) {
            s.wait = Wait::Opc;
        } else {
            s.opc = true;
        }
        break;
    case cWai:
        s.wait = Wait::Wai;
        break;
    case cTst:
        putU(s, ScpiDev::checksFailed());
        break;
    case cTrg:
        result(s, ScpiDev::trigger());
        break;
    case cRemote:
        break;
    case cErr: {
        const Scpi::Err x = popErr(s);
        errText(b, sizeof(b), x);
        put(s, b);
        break;
    }
    case cErrCount:
        putU(s, s.errN);
        break;
    case cErrAll: {
        uint16_t from = 0u;
        do {
            const Scpi::Err x = popErr(s);
            errText(b, sizeof(b), x);
            put(s, b);
            if (from) {
                s.out[from] = ',';   /* one answer, a list */
            }
            from = s.outN;
        } while (s.errN);
        break;
    }
    case cVers:
        put(s, "1999.0");
        break;
    case cFault: {
        const char *name = nullptr;
        bool        any  = false;
        for (uint8_t i = 0; const uint8_t code = ScpiDev::fault(i, name); i++) {
            Fmt::format(b, sizeof(b), "%u,\"%s\"", (unsigned)code, name);
            const uint16_t at = s.outN;
            put(s, b);
            if (any) {
                s.out[at] = ',';
            }
            any = true;
        }
        if (!any) {
            put(s, "0,\"No fault\"");
        }
        break;
    }
    case cFaultClear:
        ScpiDev::clearFaults();
        break;
    case cHard: {
        uint32_t       vin = 0u, pump = 0u;
        const uint32_t bits = ScpiDev::hardware(vin, pump);
        Fmt::format(b, sizeof(b), "%lu,%lu,%lu", (unsigned long)bits, (unsigned long)vin, (unsigned long)pump);
        put(s, b);
        break;
    }
    case cPanel: {
        int32_t v[7] = {0, 0, 0, 0, 0, 0, 0};
        ScpiDev::panel(v);
        Fmt::format(b, sizeof(b), "%ld,%ld,%ld,%ld,%ld,%ld,%ld", (long)v[0], (long)v[1], (long)v[2], (long)v[3], (long)v[4],
                    (long)v[5], (long)v[6]);
        put(s, b);
        break;
    }
    case cSettings:
        Fmt::format(b, sizeof(b), "%lu", (unsigned long)ScpiDev::settingsCount());
        put(s, b);
        break;
    case cStream: {   /* frames lost: all, then by Services::Why */
        const Services::Stats &v = Services::stats();
        Fmt::format(b, sizeof(b), "%lu,%lu,%lu,%lu,%lu", (unsigned long)(v.why[0] + v.why[1] + v.why[2] + v.why[3]),
                    (unsigned long)v.why[0], (unsigned long)v.why[1], (unsigned long)v.why[2], (unsigned long)v.why[3]);
        put(s, b);
        break;
    }
    case cIpAddr:   /* asked: the one in use now */
        if (!q) {
            e = parameter(s, ScpiDev::Par::Addr, false, arg);
        } else if (*arg) {
            e = -108;
        } else {
            putIp(s, Net::ip());
        }
        break;
    case cCap:
        put(s, "BATT,SEQ,RELAY,PROT,ARANGE,CV,CAL,PANEL,CLOCK,LAN,TRIG,LOGIC,RESTART,SUPPLY,FAULTLOG,DRIVER,STARTZERO,FILES,FACTORY,LIMITS,DIGIO,DIGLIST,DIGOUT,DIGBUS,DIGTIME,SEQSTART,ATLIMIT,RSTAT,CURCAL,QZERO,UNZERO,WSGROUP,PACK,CHARGE1,NOTIFY,ZSWEEP,TRIGIN,USBNET,CALGUIDE");
        break;
    case cBatt: {
        uint32_t x[6];
        ScpiDev::batt(x);
        moreU(s, from, x[0]);
        for (uint8_t i = 1u; i < 6u; i++) {
            moreMicro(s, from, x[i]);
        }
        break;
    }
    case cBattCurve:
        if (!q) {
            e = battCurve(s, arg);
        } else if (*arg) {
            e = -108;
        } else {
            uint32_t uv[21];
            ScpiDev::battCurveNow(uv);
            for (const uint32_t x : uv) {
                moreMicro(s, from, x);
            }
        }
        break;
    case cSeq: {
        uint32_t x[5], sw[4];
        ScpiDev::seq(x);
        ScpiDev::sequence(sw);
        if (sw[0] != 0u) {   /* the panel's sweep: never both */
            x[0] = sw[0];
            x[1] = sw[1];
            x[2] = sw[2];
            x[3] = sw[3] / 1000u;
            x[4] = sw[3] % 1000u * 10u;
        }
        moreU(s, from, x[0]);
        moreU(s, from, x[1]);
        moreU(s, from, x[2]);
        Fmt::format(b, sizeof(b), "%lu.%04lu", (unsigned long)x[3], (unsigned long)x[4]);
        more(s, from, b);
        break;
    }
    case cSeqClear:
        result(s, ScpiDev::seqClear());
        break;
    case cSeqAdd:
        e = q ? seqStep(s, arg) : seqAdd(s, arg);
        break;
    case cMode:
        put(s, ScpiDev::mode());
        break;
    case cCurCal:
        result(s, ScpiDev::curCal());
        break;
    case cCurCalAbort:
        ScpiDev::curCalStop();
        break;
    case cCurCalStat: {   /* state, %, s left, part, the most LOW, MID, HIGH were off, A, current at the output, A, s since the start */
        ScpiDev::CurCalNow c;
        ScpiDev::curCalNow(c);
        Fmt::format(b, sizeof(b), "%u,%u,%u,%u", (unsigned)c.st, (unsigned)c.pct, (unsigned)c.leftS, (unsigned)c.part);
        const uint16_t at = s.outN;
        put(s, b);
        for (uint8_t k = 0u; k < 4u; k++) {
            const int32_t v = c.na[k];
            more(s, at, dec(b, sizeof(b), v < 0, (uint32_t)(v < 0 ? -v : v), 9u));
        }
        Fmt::format(b, sizeof(b), "%lu", (unsigned long)c.upS);
        more(s, at, b);
        break;
    }
    case cRangeState:
        b[0] = (char)('0' + ScpiDev::rangeState());
        b[1] = '\0';
        put(s, b);
        break;
    case cRangeTime:
        put(s, dec(b, sizeof(b), false, ScpiDev::rangeTimeNs(), 9u));
        break;
    case cCal: {
        ScpiDev::CalNow n;
        ScpiDev::cal(n);
        moreU(s, from, n.state);
        for (uint8_t i = 0u; i < 20u && (b[i] = up(n.item[i])) != '\0'; i++) {
            b[i + 1u] = '\0';
        }
        more(s, from, b);
        moreU(s, from, n.point);
        more(s, from, dec(b, sizeof(b), n.micro < 0, (uint32_t)(n.micro < 0 ? -n.micro : n.micro), 6u));
        moreU(s, from, n.unsaved ? 1u : 0u);
        moreU(s, from, n.date);
        moreU(s, from, n.zeros);
        break;
    }
    case cCalPoint:
        e = calPoint(s, arg);
        break;
    case cCalSave:
        result(s, ScpiDev::calSave());
        break;
    case cCalAbort:
        result(s, ScpiDev::calAbort());
        break;
    case cTime:
    case cDate:
        e = clock(s, c.id == cDate, q, arg);
        break;
    case cUsbLink: {   /* Mbit/s and the unit's address on that cable */
        static const char *const kUsb[] = {"0,\"\"", "480,\"10.77.0.1\"", "5000,\"10.77.0.1\""};
        static_assert(NET_USB_IP == 0x0A4D0001u, "the text above");
        put(s, kUsb[Net::usbKind()]);
        break;
    }
    case cLink: {
        bool link = false, fast = false, full = false;
        ScpiDev::link(link, fast, full);
        put(s, !link ? "0,DOWN" : fast ? (full ? "100,FULL" : "100,HALF") : full ? "10,FULL" : "10,HALF");
        break;
    }
    case cPulse: {
        uint32_t d = 0u, w = 0u;
        if (q) {
            if (*arg) {
                e = -108;
                break;
            }
            ScpiDev::pulse(d, w);
            moreMicro(s, from, d);
            moreMicro(s, from, w);
            break;
        }
        const char *x = item(arg), *y = item(arg);
        if (*x == '\0' || *y == '\0') {
            e = -109;
        } else if (*arg) {
            e = -108;
        } else if ((e = value(x, 'S', 0u, CFG_TRIG_PULSE_MAX_US, 0u, d)) == 0 &&
                   (e = value(y, 'S', CFG_TRIG_WIDTH_MIN_US, CFG_TRIG_PULSE_MAX_US, CFG_TRIG_OUT_DEFAULT_US, w)) == 0) {
            result(s, ScpiDev::setPulse(d, w));
        }
        break;
    }
    case cPulsesIn: {
        uint32_t run = 0u, n = 0u, at[CFG_TRIG_KEEP];
        const uint8_t k = ScpiDev::pulsesIn(run, n, at);
        moreU(s, from, run);
        moreU(s, from, n);
        for (uint8_t i = 0u; i < k; i++) {
            moreU(s, from, at[i]);
        }
        break;
    }
    case cLogicLevel:   /* the PC app asks for it with the port off too: DIG:ENAB? beside it tells */
        putU(s, ScpiDev::digLevels());
        break;
    case cLogicPins: {
        uint8_t pins = 0u;
        if (const char *why = ScpiDev::logicPins(pins)) {
            Scpi::error(s, -221, why);
        } else {
            putU(s, pins);
        }
        break;
    }
    case cReboot:
        result(s, ScpiDev::restart());
        break;
    case cSupply: {
        bool     usb = false;
        uint32_t mv  = 0u;
        ScpiDev::supply(usb, mv);
        more(s, from, usb ? "USB" : "DC");
        more(s, from, mv != 0u ? dec(b, sizeof(b), false, mv, 3u) : "9.91E+37");
        break;
    }
    case cFaultLog:
        faultLog(s);
        break;
    case cDriver: {   /* a HiSLIP lock goes before the page that drives */
        const uint8_t l = Hislip::lockOf(s);
        putU(s, l != 0u ? l : Http::drives(s));
        break;
    }
    case cFiles:   /* from this file on, 0 = the first */
        if (*arg && (e = value(arg, 0, 0u, 65535u, 0u, v)) != 0) {
            break;
        }
        if (!listFits(s, CFG_SCPI_LIST * 40u)) {
            break;
        }
        if (CardOps::list(&s, *arg ? v : 0u)) {
            s.wait = Wait::Card;
            s.what = 0u;
        } else {
            Scpi::error(s, -250, "SD card in use");
        }
        break;
    case cDelete:
        s.what = 1u;
        e      = cardDelete(s, arg);
        break;
    case cFactory:
        if (const char *why = ScpiDev::factory()) {
            result(s, why);
        } else {
            s.wait = Wait::Fact;
        }
        break;
    case cLimits: {
        uint32_t n = 0u;
        uint64_t us = 0u;
        ScpiDev::limits(n, us);
        const uint64_t d = us - s.limUs;
        moreU(s, from, n - s.limN);
        Fmt::format(b, sizeof(b), "%lu.%06lu", (unsigned long)(d / 1000000u), (unsigned long)(d % 1000000u));
        more(s, from, b);
        s.limN  = n;
        s.limUs = us;
        break;
    }
    case cLimState:
        put(s, ScpiDev::limitState());
        break;
    case cPreset:
        s.operEn = s.quesEn = 0u;
        break;
    case cOut:
        if (q) {
            put(s, ScpiDev::out() == ScpiDev::Out::On ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            if (const char *why = ScpiDev::output(on)) {
                Scpi::error(s, -221, why);
            } else if (on) {
                s.wait = Wait::OutOn;
            }
        }
        break;
    case cDischarge:
        if (q) {
            put(s, ScpiDev::discharging() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::discharge(on));
        }
        break;
    case cVolt:
    case cCurr:
    case cOvp: {
        const uint32_t lo = c.id == cOvp ? CFG_OVP_LIMIT_MIN_MV * 1000u : 0u;
        const uint32_t hi = c.id == cVolt   ? ScpiDev::get(ScpiDev::Par::MaxVolt)
                            : c.id == cCurr ? ScpiDev::get(ScpiDev::Par::MaxCurr)
                                            : CFG_OVP_LIMIT_MAX_MV * 1000u;
        const char     u  = c.id == cCurr ? 'A' : 'V';
        if (q) {
            v = c.id == cVolt ? ScpiDev::volt() : c.id == cCurr ? ScpiDev::curr() : ScpiDev::ovp();
            if (*arg) {
                e = value(arg, u, lo, hi, lo, v);
            }
            if (e == 0) {
                putMicro(s, v);
            }
        } else if ((e = value(arg, u, lo, hi, lo, v)) == 0) {
            uint32_t sw[4] = {0u, 0u, 0u, 0u};
            if (c.id == cVolt) {
                ScpiDev::sequence(sw);   /* the sweep sets the voltage itself: it would undo this at its next step */
            }
            if (sw[0] != 0u) {
                Scpi::error(s, -221, "sweep running");
                break;
            }
            result(s, c.id == cVolt ? ScpiDev::setVolt(v) : c.id == cCurr ? ScpiDev::setCurr(v) : ScpiDev::setOvp(v));
        }
        break;
    }
    case cRec:
        if (q) {
            put(s, ScpiDev::recording() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            ScpiDev::record(on);
        }
        break;
    case cSense:
        if (q) {
            put(s, ScpiDev::sense() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::setSense(on));
        }
        break;
    case cRange:
        if (q) {
            putMicro(s, kRangeMaxUa[(ScpiDev::rangeSet() != 0u ? ScpiDev::rangeSet() : ScpiDev::rangeNow()) & 3u]);
        } else if ((e = value(arg, 'A', 0u, kRangeMaxUa[3], kRangeMaxUa[3], v)) == 0) {
            result(s, ScpiDev::setRange(v <= kRangeMaxUa[1] ? 1u : v <= kRangeMaxUa[2] ? 2u : 3u));
        }
        break;
    case cRangeAuto:
        if (q) {
            put(s, ScpiDev::rangeSet() == 0u ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::setRange(on ? 0u : ScpiDev::rangeNow()));
        }
        break;
    case cZeroFull:   /* output off: as cZero, but waits until LOW stands still, 10 s and more after a load */
        result(s, ScpiDev::zero(true));
        break;
    case cZeroClear:
        ScpiDev::zeroOff();
        break;
    case cZeroSweep: putU(s, ScpiDev::zeroSweep()); break;
    case cZeroState: put(s, ScpiDev::zeroed() ? "1" : "0"); break;
    case cZero:   /* output off: every range, under 1 s; on: what is shown now becomes 0. Query: 1 while it runs */
        if (q) {   /* 1 runs, 0 done, 2,"why" stopped */
            const char *why = nullptr;
            if (ScpiDev::zeroing(why)) {
                put(s, "1");
            } else if (why == nullptr) {
                put(s, "0");
            } else {
                Fmt::format(b, sizeof(b), "2,\"%s\"", why);
                put(s, b);
            }
        } else {
            result(s, ScpiDev::zero(false));
        }
        break;
    case cHide:   /* seconds without a current reading after a voltage change, 0 = off */
        if (q) {
            putMicro(s, ScpiDev::hideUs());
        } else if ((e = value(arg, 'S', 0u, CFG_HIDE_MAX_US, 0u, v)) == 0) {
            setPar(s, ScpiDev::Par::Hide, v);
        }
        break;
    case cAper:
        if (q) {
            putMicro(s, s.aperUs);
        } else if ((e = value(arg, 'S', CFG_SCPI_APER_MIN_US, CFG_SCPI_APER_MAX_US, CFG_SCPI_APER_US, v)) == 0) {
            s.aperUs = v;
        }
        break;
    case cMeas:
    case cMeasV:
    case cMeasI:
    case cMeasP:
        s.what = c.id == cMeas ? 7u : c.id == cMeasV ? 1u : c.id == cMeasI ? 2u : 4u;
        s.wait = Wait::MeasStart;
        break;
    case cAcq:
        if (q) {
            put(s, ScpiDev::acqOn() ? "1" : "0");
        } else if ((e = boolean(arg, on)) == 0) {
            result(s, ScpiDev::acq(on));
        }
        break;
    case cAcqRate:
        putU(s, CFG_ACQ_FIVE ? 400000u : CFG_ACQ_SPS / 2u);   /* values: each current one the mean of two samples */
        break;
    case cAcqPort:
        putU(s, CFG_ETH_PORT_STREAM);
        break;
    case cOperEv:
        putU(s, s.operEv);
        s.operEv = 0u;
        break;
    case cOperCond:
        putU(s, operCond());
        break;
    case cQuesEv:
        putU(s, s.quesEv);
        s.quesEv = 0u;
        break;
    case cQuesCond:
        putU(s, ScpiDev::questionable());
        break;
    case cDigDir:
    case cDigOut:
        ScpiDig::pins(s, c.id == cDigOut, q, arg);
        break;
    case cDigList:
        if (q) {
            put(s, kBus[ScpiDev::digListen() & 3u]);
            break;
        }
        while (v < 4u && !word(arg, kBus[v])) {
            v++;
        }
        if (v == 4u) {
            e = -224;
        } else if (v != 0u && ScpiDev::get(ScpiDev::Par::Logic) == 0u) {
            Scpi::error(s, -365, "Port is off");
        } else {
            ScpiDev::setDigListen((uint8_t)v);
        }
        break;
    default:
        break;
    }
    if (e) {
        Scpi::error(s, e);
    }
}

/* Runs one unit: "HEADer[?] [value]", already cut out of the line. */
/* a, then ':' and b when b is given. Cut at the size, as before. */
PA_HOT void join(char (&d)[CFG_SCPI_TEXT], const char *a, const char *b)
{
    size_t n = 0u;
    for (; *a != '\0' && n < sizeof(d) - 1u; a++) {
        d[n++] = *a;
    }
    if (b != nullptr && n < sizeof(d) - 1u) {
        d[n++] = ':';
        for (; *b != '\0' && n < sizeof(d) - 1u; b++) {
            d[n++] = *b;
        }
    }
    d[n] = '\0';
}

}  // namespace
namespace ScpiUse {
PA_COLD int16_t number(const char *s, char unit, uint32_t &out, int32_t exp) { return ::number(s, unit, out, exp); }
PA_COLD char   *item(char *&p) { return ::item(p); }
PA_COLD uint8_t choice(const char *a, const char *list) { return ::choice(a, list); }
PA_COLD void    choiceName(char *d, uint8_t k, const char *list) { ::choiceName(d, k, list); }
PA_COLD char   *dec(char *b, size_t n, bool neg, uint32_t mag, uint8_t digits) { return ::dec(b, n, neg, mag, digits); }
PA_COLD void    more(Session &s, uint16_t from, const char *t) { ::more(s, from, t); }
}
namespace {

/* unit(), step() and what every command goes through are PA_HOT: from flash they took 0.4 ms of each command [V] 12-24 */
PA_HOT void unit(Session &s, char *u)
{
    while (space(*u)) {
        u++;
    }
    if (*u == '\0') {
        return;
    }
    char *a = u;
    while (*a && !space(*a)) {
        a++;
    }
    char *he = a;
    while (space(*a)) {
        a++;
    }
    for (char *e = a + strlen(a); e > a && space(e[-1]);) {
        *--e = '\0';
    }
    const bool q = he[-1] == '?';
    if (q) {
        he--;
    }
    *he = '\0';

    Hit c{cIdn, 0u};
    if (*u == '*') {
        c = find(u);
    } else {
        char full[CFG_SCPI_TEXT];
        if (*u != ':' && s.path[0] != '\0') {   /* SCPI: the path of the unit before */
            join(full, s.path, u);
            c = find(full);
        }
        if (c.f == 0u) {
            join(full, *u == ':' ? u + 1 : u, nullptr);
            c = find(full);
        }
        if (c.f != 0u) {
            size_t n = 0u;   /* up to its last ':' */
            for (size_t k = 0u; full[k] != '\0'; k++) {
                n = full[k] == ':' ? k : n;
            }
            if (n < sizeof(s.path)) {
                memcpy(s.path, full, n);
                s.path[n] = '\0';
            }
        }
    }
    if (c.f == 0u && *u != '*' && (ScpiDig::unit(s, u, q, a) || ScpiCal::unit(s, u, q, a))) {
        return;   /* the buses of the logic port, the guided calibration: tables of their own, in flash */
    }
    if (!(c.f & (q ? kQry : kSet))) {
        Scpi::error(s, -113);
    } else if (!q && (c.f & kArg) && *a == '\0') {
        Scpi::error(s, -109);
    } else if (*a && !(c.f & kArg)) {
        Scpi::error(s, -108);
    } else {
        run(s, c, q, a);
    }
}

/* What a held session waits for. true = go on. */
PA_COLD bool waited(Session &s)
{
    ScpiDev::Meas m;
    bool          ok = false;
    switch (s.wait) {
    case Wait::None:
        break;   /* step() has seen to it */
    case Wait::Opc:
    case Wait::Wai:
        if (!ScpiDev::settled()) {
            return false;
        }
        if (s.wait == Wait::Opc) {
            put(s, "1");
        }
        break;
    case Wait::OutOn:
        if (ScpiDev::out() == ScpiDev::Out::Starting) {
            return false;
        }
        if (const char *why = ScpiDev::outWhy()) {
            Scpi::error(s, -200, why);
        }
        break;
    case Wait::Par:
        s.wait = Wait::None;
        setPar(s, (ScpiDev::Par)s.what, s.parV);
        return s.wait == Wait::None;
    case Wait::Card: {
        CardOps::Got g;
        if (!CardOps::done(&s, g)) {
            return false;
        }
        cardAnswer(s, g);
        CardOps::end(&s);
        break;
    }
    case Wait::Fact: {
        const char *why = nullptr;
        if (!ScpiDev::factoryDone(why)) {
            return false;
        }
        if (why) {
            Scpi::error(s, -200, why);
        }
        break;
    }
    case Wait::MeasStart:
        if (ScpiDev::measStart(s.aperUs)) {
            s.wait = Wait::Meas;
        }
        return false;
    case Wait::Dig:
        return ScpiDig::waited(s);
    case Wait::Meas:
        if (!ScpiDev::measDone(ok, m)) {
            return false;
        }
        if (ok) {
            putMeas(s, s.what, m);
        } else {
            Scpi::error(s, -230, "no readings");
            put(s, "9.91E+37");   /* SCPI: not a number, so the reader is not left waiting */
        }
        break;
    }
    s.wait = Wait::None;
    return true;
}

PA_HOT void step(Session &s)
{
    if (s.wait != Wait::None && !waited(s)) {
        return;
    }
    char *u = s.next, *p = u;
    char  quote = 0;
    for (; *p && (quote || *p != ';'); p++) {
        if (quote ? *p == quote : (*p == '"' || *p == '\'')) {
            quote = quote ? (char)0 : *p;
        }
    }
    const bool last = *p == '\0';
    *p = '\0';
    if (!last || *u) {
        unit(s, u);
    }
    if (!last) {
        s.next = p + 1;
        return;
    }
    if (s.wait != Wait::None) {
        s.next = p;   /* empty rest: ends the line once the wait is over */
        return;
    }
    s.next = nullptr;
    s.inN  = 0u;
    if (s.outN >= CFG_SCPI_OUT - 2u) {   /* full: put() has cut it, and a cut answer looks like a whole one */
        Scpi::error(s, -221, "ask for this list alone");
    }
    if (s.outN) {
        s.out[s.outN++] = '\n';
        s.ready         = true;
    }
}

}  // namespace

namespace Scpi {

PA_COLD void dateOf(uint32_t days, uint32_t &y, uint32_t &m, uint32_t &d)
{
    const uint32_t z = days + 719468u, era = z / 146097u, doe = z - era * 146097u;
    const uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    const uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u), mp = (5u * doy + 2u) / 153u;
    d = doy - (153u * mp + 2u) / 5u + 1u;
    m = mp < 10u ? mp + 3u : mp - 9u;
    y = yoe + era * 400u + (m <= 2u ? 1u : 0u);
}

PA_COLD void answer(Session &s, const char *t) { put(s, t); }

PA_COLD void reset(Session &s)
{
    CardOps::end(&s);
    ScpiDig::end(s);
    memset((void *)&s, 0, sizeof(s));
    s.esr     = kPon;
    s.aperUs  = CFG_SCPI_APER_US;
    s.operWas = operCond();
    s.quesWas = ScpiDev::questionable();
    ScpiDev::limits(s.limN, s.limUs);
}

PA_COLD void clear(Session &s)
{
    CardOps::end(&s);
    ScpiDig::end(s);
    s.next = nullptr;
    s.inN = s.outN = 0u;
    s.over = s.ready = s.opc = false;
    s.wait = Wait::None;
}

PA_COLD void error(Session &s, int16_t code, const char *why)
{
    s.esr = (uint8_t)(s.esr | (code <= -400 ? kQye : code <= -300 ? kDde : code <= -200 ? kExe : kCme));
    if (s.errN < CFG_SCPI_ERRORS) {
        s.err[s.errN++] = {code, why};
    } else {
        s.err[CFG_SCPI_ERRORS - 1u] = {-350, nullptr};
    }
}

uint32_t feed(Session &s, const uint8_t *d, uint32_t n, bool end)
{
    if (busy(s)) {
        return 0u;
    }
    uint32_t i = 0u;
    bool     line = false;
    while (i < n && !line) {
        const char c = (char)d[i++];
        if (c == '\n') {
            line = true;
        } else if (s.inN < CFG_SCPI_LINE - 1u) {
            s.in[s.inN++] = c;
        } else {
            s.over = true;
        }
    }
    if (!line && !(end && i == n)) {
        return i;
    }
    s.in[s.inN] = '\0';
    if (s.over) {
        s.over = false;
        s.inN  = 0u;
        error(s, -363);
    } else if (s.inN) {
        s.next    = s.in;
        s.path[0] = '\0';
    }
    return i;
}

bool busy(const Session &s) { return s.next != nullptr || s.ready; }

void task(Session &s)
{
    latch(s);
    if (s.opc && ScpiDev::settled()) {
        s.opc = false;
        s.esr |= kOpcBit;
    }
    if (s.next && !s.ready) {
        step(s);
    }
}

void taken(Session &s)
{
    s.ready = false;
    s.outN  = 0u;
}

uint8_t stb(Session &s, bool mav)
{
    uint8_t b = (uint8_t)((s.errN ? 4u : 0u) | ((s.quesEv & s.quesEn) ? 8u : 0u) | (mav ? 16u : 0u) |
                          ((s.esr & s.ese) ? 32u : 0u) | ((s.operEv & s.operEn) ? 128u : 0u));
    return (uint8_t)(b | ((b & s.sre) ? 64u : 0u));
}

}  // namespace Scpi
