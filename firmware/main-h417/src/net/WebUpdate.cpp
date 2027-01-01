/*
 * net/WebUpdate.cpp - see WebUpdate.h. Each request is one resumable function (include/pt.h): a card operation is
 * started, then waited for on later task() passes; nothing here ever waits in a loop.
 * The requests are PA_COLD and are not polled: what one waits for is checked by waiting() from RAM every pass, and the
 * request itself runs only when that is done (12-23).
 */
#include "net/WebUpdate.h"

#include <string.h>

#include "board_config.h"
#include "net/FwUpdate.h"
#include "net/Hash.h"
#include "net/WebStore.h"
#include "pa_cold.h"
#include "pt.h"
#include "system/Fmt.h"

namespace {

using WebStore::Op;
using WebStore::Res;

PA_COLD_DATA const char kIndex[11] = {'I', 'N', 'D', 'E', 'X', ' ', ' ', ' ', 'H', 'T', 'M'};
constexpr uint8_t kWho = WebStore::kUpdWho;
PA_COLD_DATA const char kUpd[] = "UPD        ";
PA_COLD_DATA const char kVer[] = "PA      VER";
PA_COLD_DATA const char kFlg[] = "COMMIT  FLG";
PA_COLD_DATA const char kDel[] = "DELETE  LST";
PA_COLD_DATA const char kFw[]  = "FW      PAF";   /* the firmware file: stored like a clip, net/FwUpdate checks and uses it */
PA_COLD_DATA const char kPut[] = "PUT     FLG";   /* holds the 8.3 name of a complete clip on its way to the root */

struct Item {
    char     name[11];
    bool     staged;
    uint32_t bytes;
    uint8_t  sha[32];
};

enum class Job : uint8_t { None, Begin, File, Commit, Abort, Boot, Put };

uint32_t (*s_ms)();
WebUpdate::Stats s_st;

/* Two lists of an app update. CPU only, in shared SRAM, not zeroed: what is not counted is not read (net/Services.cpp PA_V5FMSG) */
#if defined(CH32H417)
#define UPD_FAR __attribute__((section(".v5fmsg"), aligned(4)))
#else
#define UPD_FAR
#endif
UPD_FAR Item s_man[CFG_WEB_FILES_MAX];
uint8_t  s_manN;
UPD_FAR char s_del[CFG_WEB_FILES_MAX][11];
uint8_t  s_delN;

Job      s_job;
Pt       s_pt, s_swPt;
bool     s_staging, s_booting, s_answered, s_gone, s_rx, s_swOk;
bool     s_held, s_op, s_hash;   /* the card is ours; a card operation, a hash over buf is waited for */
bool     s_resume;   /* the boot check runs again after this job: a stopped swap is finished (review 12-21), a cut clip upload dropped */
uint16_t s_status;
char     s_ans[200];
char     s_name[11];
uint32_t s_bodyLeft, s_fill, s_chunk, s_lastMs, s_updMs;
uint32_t s_i, s_off, s_hAt, s_backOff;

WebStore::Req s_req;
Res           s_r;
uint32_t      s_size, s_got;
Hash::Sha256  s_sha;
uint8_t       s_dig[32], s_digBack[32];   /* of the body; of the file read back */

const WebStore::Port *P() { return WebStore::port(); }

/* ---------------------------------------------------------------- answers */

PA_COLD char *put(char *d, const char *s)
{
    for (Fmt::Text t(s); (*d = *t) != '\0'; ++t) {
        d++;
    }
    return d;
}

PA_COLD char *putU(char *d, uint32_t v)
{
    char     t[11];
    unsigned n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n) {
        *d++ = t[--n];
    }
    *d = '\0';
    return d;
}

/* s_gone: nobody waits for what the job says. The text and the status may be the refusal of another page by then (start()) */
PA_COLD void ok()
{
    if (s_gone) {
        return;
    }
    s_status = 200u;
    put(s_ans, "{\"ok\":true}");
}

/* why: a fixed text; name: an 8.3 file name put in front of it, or nullptr */
PA_COLD void bad(uint16_t st, const char *name, const char *why)
{
    if (st >= 500u) {
        s_st.failed++;
        s_st.lastErr = (uint8_t)s_r;
    }
    if (s_gone) {
        return;
    }
    s_status = st;
    char *d  = put(s_ans, "{\"ok\":false,\"error\":\"");
    if (name) {
        WebStore::text83(name, d);
        d += strlen(d);
        *d++ = ' ';
    }
    d = put(d, why);
    put(d, "\"}");
}

PA_COLD const char *resText(Res r)
{
    switch (r) {
    case Res::NoCard:   return "no SD card";
    case Res::NoVolume: return "no FAT32 volume on the card";
    case Res::Full:     return "card full";
    case Res::Bad:      return "card operation refused";
    case Res::NotFound: return "not found on the card";
    case Res::Cancelled: return "card operation cancelled";
    case Res::IoError:  return "card transfer failed";
    default:            return "card error";
    }
}

/* ---------------------------------------------------------------- PA.VER */

/* a tiny JSON reader: enough for {"files":[{"file":"APP.JS","bytes":123,"sha256":"..."}, ...], ...}
 * At most CFG_WEB_PARSE_PASS characters per task() pass: the whole PA.VER in one pass took 24.5 ms from flash and the
 * ADC reader fell behind (fault acq, on the board 12-22). */
enum class LexAt : uint8_t { Start, Str, Esc, Num, Word };
struct Lex {
    const uint8_t *t;
    uint32_t       n, i, num, left;   /* left: characters still allowed in this pass */
    char           s[72];
    uint32_t       sl;
    bool           big;   /* number over 32 bits */
    LexAt          at;
    char           tok;   /* the token: { } [ ] : , or " string, 0 number, x word, \0 end, ! string without an end */
};
Lex s_x;

bool tokIs(char c)
{
    s_x.tok = c;
    s_x.at  = LexAt::Start;
    return true;
}

/* true: a token is in s_x.tok. false: this pass is used up, go on in the next */
PA_COLD bool lex()
{
    Lex &x = s_x;
    for (;;) {
        if (x.i >= x.n) {
            return tokIs(x.at == LexAt::Start ? '\0' : x.at == LexAt::Num ? '0' : x.at == LexAt::Word ? 'x' : '!');
        }
        if (x.left == 0u) {
            return false;
        }
        const char c = (char)x.t[x.i];
        switch (x.at) {
        case LexAt::Num:
            if (c < '0' || c > '9') {
                return tokIs('0');
            } else {
                const uint32_t d = (uint32_t)(c - '0');
                x.big = x.big || x.num > (0xFFFFFFFFu - d) / 10u;
                x.num = x.num * 10u + d;
            }
            break;
        case LexAt::Word:   /* true, false, null; a minus sign never comes */
            if (c < 'a' || c > 'z') {
                return tokIs('x');
            }
            break;
        case LexAt::Str:
            if (c == '\\') {   /* names and hashes have no escapes; others are only skipped */
                x.at = LexAt::Esc;
                break;
            }
            if (c == '"') {
                x.s[x.sl] = '\0';
                x.i++;
                x.left--;
                return tokIs('"');
            }
            [[fallthrough]];
        case LexAt::Esc:
            x.at = LexAt::Str;
            if (x.sl < sizeof(x.s) - 1u) {
                x.s[x.sl++] = c;
            }
            break;
        default:
            if (c == '"') {
                x.sl = 0u;
                x.at = LexAt::Str;
            } else if (c >= '0' && c <= '9') {
                x.num = (uint32_t)(c - '0');
                x.big = false;
                x.at  = LexAt::Num;
            } else if (c == '{' || c == '}' || c == '[' || c == ']' || c == ':' || c == ',') {
                x.i++;
                x.left--;
                return tokIs(c);
            } else if (c != ' ' && c != '\n' && c != '\r' && c != '\t') {
                x.at = LexAt::Word;
            }
            break;
        }
        x.i++;
        x.left--;
    }
}

/* skips the value that starts with s_x.tok: s_skOk */
Pt       s_skPt;
uint32_t s_skDepth;
bool     s_skOk;
PA_COLD bool skip()
{
    PT_BEGIN(s_skPt);
    s_skOk = s_x.tok == '"' || s_x.tok == '0' || s_x.tok == 'x';
    if (s_x.tok != '{' && s_x.tok != '[') {
        PT_EXIT(s_skPt);
    }
    for (s_skDepth = 1u; s_skDepth != 0u;) {
        PT_WAIT(s_skPt, lex());
        if (s_x.tok == '\0' || s_x.tok == '!') {
            PT_EXIT(s_skPt);
        }
        s_skDepth += (s_x.tok == '{' || s_x.tok == '[') ? 1u : 0u;
        s_skDepth -= (s_x.tok == '}' || s_x.tok == ']') ? 1u : 0u;
    }
    s_skOk = true;
    PT_END(s_skPt);
}

PA_COLD bool inMan(const char *name)
{
    for (uint8_t k = 0; k < s_manN; k++) {
        if (memcmp(s_man[k].name, name, 11) == 0) {
            return true;
        }
    }
    return false;
}

/* the first n bytes of the card buffer. keep: the file list into s_man. !keep (an old PA.VER): its files not in s_man
 * into s_del. s_why: nullptr when good. A piece per pass, true when done. */
Pt          s_pvPt;
const char *s_why;
Item        s_it;
char        s_key[8];
bool        s_pvList, s_pvApp, s_pvVer, s_itName, s_itBytes, s_itSha;
#define TOK()    PT_WAIT(s_pvPt, lex())
#define NOPE(w)  do { s_why = (w); PT_EXIT(s_pvPt); } while (0)
PA_COLD bool parseVer(uint32_t n, bool keep = true)
{
    s_x.left = CFG_WEB_PARSE_PASS;
    PT_BEGIN(s_pvPt);
    s_x.t  = P()->buf;
    s_x.n  = n;
    s_x.i  = 0u;
    s_x.at = LexAt::Start;
    s_why  = nullptr;
    if (keep) {
        s_manN = 0u;
    }
    s_pvList = s_pvApp = s_pvVer = false;
    TOK();
    if (s_x.tok != '{') {
        NOPE("PA.VER is not a JSON object");
    }
    for (;;) {
        TOK();
        if (s_x.tok == '}') {
            break;
        }
        if (s_x.tok == ',') {
            continue;
        }
        if (s_x.tok != '"') {
            NOPE("PA.VER: bad JSON");
        }
        strncpy(s_key, s_x.s, sizeof(s_key) - 1u);
        if (strcmp(s_x.s, "files") != 0 && strcmp(s_x.s, "app") != 0) {
            s_key[0] = strcmp(s_x.s, "version") == 0 ? 'v' : '-';   /* seven letters: told apart by one */
        }
        TOK();
        if (s_x.tok != ':') {
            NOPE("PA.VER: bad JSON");
        }
        TOK();
        if ((s_key[0] == 'a' || s_key[0] == 'v') && s_x.tok == '"') {
            s_pvApp = s_pvApp || (s_key[0] == 'a' && strcmp(s_x.s, "PowerAnalyzer") == 0);
            s_pvVer = s_pvVer || (s_key[0] == 'v' && s_x.sl != 0u);
            continue;
        }
        if (s_key[0] != 'f') {
            PT_CALL(s_pvPt, s_skPt, skip());
            if (!s_skOk) {
                NOPE("PA.VER: bad JSON");
            }
            continue;
        }
        if (s_x.tok != '[') {
            NOPE("PA.VER: files is not a list");
        }
        s_pvList = true;
        for (;;) {
            TOK();
            if (s_x.tok == ']') {
                break;
            }
            if (s_x.tok == ',') {
                continue;
            }
            if (s_x.tok != '{') {
                NOPE("PA.VER: bad file entry");
            }
            s_it     = Item{};
            s_itName = s_itBytes = s_itSha = false;
            for (;;) {
                TOK();
                if (s_x.tok == '}') {
                    break;
                }
                if (s_x.tok == ',') {
                    continue;
                }
                if (s_x.tok != '"') {
                    NOPE("PA.VER: bad file entry");
                }
                strncpy(s_key, s_x.s, sizeof(s_key) - 1u);
                TOK();
                if (s_x.tok != ':') {
                    NOPE("PA.VER: bad file entry");
                }
                TOK();
                if (strcmp(s_key, "file") == 0 && s_x.tok == '"') {
                    s_itName = WebStore::name83(s_x.s, s_x.sl, s_it.name);
                    if (!s_itName || WebStore::type83(s_it.name) == nullptr || memcmp(s_it.name, kVer, 11) == 0) {
                        NOPE("PA.VER: a file name is not an app file (8.3, HTM JS CSS WSM WF2 TXT)");
                    }
                } else if (strcmp(s_key, "bytes") == 0 && s_x.tok == '0' && !s_x.big) {
                    s_it.bytes = s_x.num;
                    s_itBytes  = true;
                } else if (strcmp(s_key, "sha256") == 0 && s_x.tok == '"') {
                    s_itSha = s_x.sl == 64u && Hash::unhex32(s_x.s, s_it.sha);
                } else {
                    PT_CALL(s_pvPt, s_skPt, skip());
                    if (!s_skOk) {
                        NOPE("PA.VER: bad JSON");
                    }
                }
            }
            if (!s_itName || !s_itBytes || !s_itSha) {
                NOPE("PA.VER: a file needs file, bytes and sha256");
            }
            if (!keep) {
                if (!inMan(s_it.name) && s_delN < CFG_WEB_FILES_MAX) {
                    memcpy(s_del[s_delN++], s_it.name, 11);
                }
                continue;
            }
            if (inMan(s_it.name)) {
                NOPE("PA.VER: a file is listed twice");
            }
            if (s_manN == CFG_WEB_FILES_MAX) {
                NOPE("PA.VER: too many files");
            }
            s_man[s_manN++] = s_it;
        }
    }
    if (!keep) {
        PT_EXIT(s_pvPt);
    }
    if (!s_pvApp) {
        NOPE("PA.VER: app is not PowerAnalyzer");
    }
    if (!s_pvVer) {
        NOPE("PA.VER: no version");
    }
    if (!s_pvList || s_manN == 0u) {
        NOPE("PA.VER: no files");
    }
    if (!inMan(kIndex)) {
        NOPE("PA.VER: INDEX.HTM is not listed");   /* without it the unit serves no page */
    }
    PT_END(s_pvPt);
}
#undef TOK
#undef NOPE

/* DELETE.LST in the card buffer: one 8.3 name a line, one line per pass */
Pt       s_dlPt;
uint32_t s_dlN;
PA_COLD bool parseDel(uint32_t n)
{
    PT_BEGIN(s_dlPt);
    s_delN = 0u;
    for (s_dlN = 0u; s_dlN < n && s_delN < CFG_WEB_FILES_MAX;) {
        {
            const uint8_t *t = P()->buf + s_dlN;
            uint32_t       e = 0u;
            while (e < n - s_dlN && e < 13u && t[e] != '\n') {   /* a name is 12 at most: a longer line goes in pieces, none a name */
                e++;
            }
            char nm[11];
            if (e <= 12u && WebStore::name83((const char *)t, e, nm) && WebStore::type83(nm) != nullptr) {
                memcpy(s_del[s_delN++], nm, 11);
            }
            s_dlN += e + 1u;
        }
        PT_YIELD(s_dlPt);
    }
    PT_END(s_dlPt);
}

/* s_del into the card buffer, s_dlN bytes; one name per pass */
PA_COLD bool writeDel()
{
    PT_BEGIN(s_dlPt);
    s_dlN = 0u;
    for (s_i = 0u; s_i < s_delN; s_i++) {
        {
            char *d = (char *)P()->buf + s_dlN;
            WebStore::text83(s_del[s_i], d);
            const uint32_t k = (uint32_t)strlen(d);
            d[k] = '\n';
            s_dlN += k + 1u;
        }
        PT_YIELD(s_dlPt);
    }
    PT_END(s_dlPt);
}

/* ---------------------------------------------------------------- card operations */

PA_COLD void req(Op op, uint8_t dir, const char *name, uint32_t off = 0u, uint32_t len = 0u, uint8_t dir2 = WebStore::kRoot)
{
    s_req.op   = op;
    s_req.dir  = dir;
    s_req.dir2 = dir2;
    memcpy(s_req.name, name, 11);
    s_req.off = off;
    s_req.len = len;
}

bool s_started;

/* starts s_req once the card side takes it, then true once it is done (s_r, s_size, s_got) */
bool storeStep()
{
    if (!s_started) {
        if (!P()->start(s_req)) {
            return false;
        }
        s_started = true;
    }
    s_r = P()->poll(s_size, s_got);
    if (s_r == Res::Busy) {
        return false;
    }
    s_started = false;
    return true;
}

// clang-format off
#define CALL(pt, ...) do { req(__VA_ARGS__); s_started = false; s_op = true; PT_WAIT(pt, !s_op); } while (0)
#define FAIL(st, name, why) do { bad((st), (name), (why)); PT_EXIT(s_pt); } while (0)
#define OKAY(r) ((r) == Res::Ok || (r) == Res::NotFound)
/* begin and abort drop UPD: never while it holds a committed swap, that would leave the root half old, half new */
#define NOT_COMMITTED(pt) do { CALL(pt, Op::Stat, WebStore::kUpd, kFlg);                                          \
        if (s_r == Res::Ok) { s_resume = true; FAIL(503u, nullptr, "finishing the last update first"); }        \
        if (s_r != Res::NotFound) { FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r)); }              \
    } while (0)
/* the same for a clip whose move was cut: it may stand in UPD and in the root, one chain (FatW.cpp, move) */
#define NO_CLIP_LEFT(pt) do { CALL(pt, Op::Stat, WebStore::kUpd, kPut);                                           \
        if (s_r == Res::Ok) { s_resume = true; FAIL(503u, nullptr, "finishing the last upload first"); }        \
        if (s_r != Res::NotFound) { FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r)); }              \
    } while (0)
// clang-format on

bool expired() { return (uint32_t)(s_ms() - s_lastMs) >= CFG_WEB_REQ_MS; }

/* the swap after COMMIT.FLG: every step may run again after a power cut */
PA_COLD bool swap()
{
    PT_BEGIN(s_swPt);
    s_swOk = false;
    s_st.swaps++;
    for (s_i = 0u; s_i < s_manN; s_i++) {
        CALL(s_swPt, Op::Move, WebStore::kUpd, s_man[s_i].name, 0u, 0u, WebStore::kRoot);
        if (!OKAY(s_r)) {
            PT_EXIT(s_swPt);
        }
    }
    for (s_i = 0u; s_i < s_delN; s_i++) {
        CALL(s_swPt, Op::Remove, WebStore::kRoot, s_del[s_i]);
        if (!OKAY(s_r)) {
            PT_EXIT(s_swPt);
        }
    }
    CALL(s_swPt, Op::Move, WebStore::kUpd, kVer, 0u, 0u, WebStore::kRoot);
    if (!OKAY(s_r)) {
        PT_EXIT(s_swPt);
    }
    CALL(s_swPt, Op::Rmdir, WebStore::kRoot, kUpd);
    s_swOk = OKAY(s_r);
    PT_END(s_swPt);
}

/* hashes buf[0..s_got) in pieces, one per pass */
void hashSome()
{
    const uint32_t k = s_got - s_hAt < CFG_WEB_HASH_PASS ? s_got - s_hAt : CFG_WEB_HASH_PASS;
    Hash::sha256Add(s_sha, P()->buf + s_hAt, k);
    s_hAt += k;
}

#define HASH_GOT(pt) do { s_hAt = 0u; s_hash = true; PT_WAIT(pt, !s_hash); } while (0)

/* body bytes into buf, s_chunk of them; false + answer on a silent or gone peer */
#define FILL(pt)                                                                          \
    do {                                                                                  \
        s_fill  = 0u;                                                                     \
        s_chunk = s_bodyLeft < P()->bufBytes ? s_bodyLeft : P()->bufBytes;                \
        s_rx    = true;                                                                   \
        s_lastMs = s_ms();                                                                \
        PT_WAIT(pt, !s_rx);                                                               \
        if (s_fill != s_chunk) {                                                          \
            FAIL(408u, nullptr, "body did not come");                                     \
        }                                                                                 \
    } while (0)

PA_COLD bool jobBegin()
{
    PT_BEGIN(s_pt);
    s_staging = false;
    NOT_COMMITTED(s_pt);
    NO_CLIP_LEFT(s_pt);
    CALL(s_pt, Op::Rmdir, WebStore::kRoot, kUpd);
    if (!OKAY(s_r)) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r));
    }
    CALL(s_pt, Op::Mkdir, WebStore::kRoot, kUpd);
    if (s_r != Res::Ok) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r));
    }
    FILL(s_pt);
    PT_CALL(s_pt, s_pvPt, parseVer(s_chunk));
    if (s_why) {
        FAIL(400u, nullptr, s_why);
    }
    CALL(s_pt, Op::Create, WebStore::kUpd, kVer);
    if (s_r == Res::Ok) {
        CALL(s_pt, Op::Append, WebStore::kUpd, kVer, 0u, s_chunk);
    }
    if (s_r != Res::Ok) {
        FAIL(500u, nullptr, resText(s_r));
    }
    s_staging = true;
    s_st.begun++;
    ok();
    PT_END(s_pt);
}

PA_COLD Item *item(const char *name)
{
    for (uint8_t k = 0; k < s_manN; k++) {
        if (memcmp(s_man[k].name, name, 11) == 0) {
            return &s_man[k];
        }
    }
    return nullptr;
}

/* a stored file's answer: its hash and size */
PA_COLD void stored()
{
    if (s_gone) {
        return;
    }
    s_status = 200u;
    char *d  = put(s_ans, "{\"ok\":true,\"sha256\":\"");
    Hash::hex(s_dig, 32u, d);
    d = put(d + 64, "\",\"size\":");
    d = putU(d, s_off);
    put(d, "}");
}

PA_COLD bool jobFile()
{
    PT_BEGIN(s_pt);
    item(s_name)->staged = false;
    CALL(s_pt, Op::Create, WebStore::kUpd, s_name);
    if (s_r != Res::Ok) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, s_name, resText(s_r));
    }
    Hash::sha256Begin(s_sha);
    s_size = 0u;
    while (s_bodyLeft != 0u) {
        FILL(s_pt);
        CALL(s_pt, Op::Append, WebStore::kUpd, s_name, s_bodyLeft, s_chunk);   /* 0 left: answered from the card */
        if (s_r != Res::Ok) {
            FAIL(s_r == Res::Full ? 507u : 500u, s_name, resText(s_r));
        }
        s_off += s_chunk;
    }
    Hash::sha256End(s_sha, s_dig);
    {
        Item *it   = item(s_name);
        it->staged = s_off == it->bytes && memcmp(s_dig, it->sha, 32) == 0;
    }
    stored();
    s_st.files++;
    PT_END(s_pt);
}

PA_COLD bool jobPut()
{
    PT_BEGIN(s_pt);
    NOT_COMMITTED(s_pt);
    NO_CLIP_LEFT(s_pt);
    CALL(s_pt, Op::Rmdir, WebStore::kRoot, kUpd);
    if (!OKAY(s_r)) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r));
    }
    s_resume = true;   /* every way out but success drops UPD: a half clip does not fill the card */
    CALL(s_pt, Op::Mkdir, WebStore::kRoot, kUpd);
    if (s_r == Res::Ok) {
        CALL(s_pt, Op::Create, WebStore::kUpd, s_name);
    }
    if (s_r != Res::Ok) {
        FAIL(s_r == Res::NoCard ? 503u : s_r == Res::Full ? 507u : 500u, s_name, resText(s_r));
    }
    Hash::sha256Begin(s_sha);
    while (s_bodyLeft != 0u) {
        FILL(s_pt);
        CALL(s_pt, Op::Append, WebStore::kUpd, s_name, s_bodyLeft, s_chunk);   /* 0 left: answered from the card */
        if (s_r != Res::Ok) {
            FAIL(s_r == Res::Full ? 507u : 500u, s_name, resText(s_r));
        }
        s_off += s_chunk;
    }
    Hash::sha256End(s_sha, s_dig);
    Hash::sha256Begin(s_sha);   /* what the card holds, before it replaces the old clip */
    for (s_backOff = 0u; s_backOff < s_off; s_backOff += s_got) {
        CALL(s_pt, Op::Read, WebStore::kUpd, s_name, s_backOff, P()->bufBytes);
        if (s_r != Res::Ok || s_got == 0u) {
            FAIL(500u, s_name, "does not read back from the card");
        }
        HASH_GOT(s_pt);
    }
    Hash::sha256End(s_sha, s_digBack);
    if (memcmp(s_dig, s_digBack, 32) != 0) {
        FAIL(500u, s_name, "reads back different from the card");
    }
    CALL(s_pt, Op::Create, WebStore::kUpd, kPut);
    if (s_r == Res::Ok) {
        memcpy(P()->buf, s_name, 11);
        CALL(s_pt, Op::Append, WebStore::kUpd, kPut, 0u, 11u);   /* from here the boot check finishes the move */
    }
    if (s_r == Res::Ok) {
        CALL(s_pt, Op::Move, WebStore::kUpd, s_name, 0u, 0u, WebStore::kRoot);
    }
    if (s_r != Res::Ok) {
        FAIL(500u, s_name, resText(s_r));
    }
    CALL(s_pt, Op::Rmdir, WebStore::kRoot, kUpd);
    s_resume = !OKAY(s_r);   /* the clip is in place; a folder left over goes with the boot check */
    stored();
    s_st.files++;
    PT_END(s_pt);
}

PA_COLD bool jobCommit()
{
    PT_BEGIN(s_pt);
    for (s_i = 0u; s_i < s_manN; s_i++) {   /* what is on the card, read back, not what came in */
        Hash::sha256Begin(s_sha);
        s_off = 0u;
        for (;;) {
            CALL(s_pt, Op::Read, WebStore::kUpd, s_man[s_i].name, s_off, P()->bufBytes);
            if (s_r == Res::NotFound) {
                FAIL(400u, s_man[s_i].name, "not uploaded");
            }
            if (s_r != Res::Ok) {
                FAIL(s_r == Res::NoCard ? 503u : 500u, s_man[s_i].name, resText(s_r));
            }
            if (s_size != s_man[s_i].bytes) {
                FAIL(400u, s_man[s_i].name, "size differs from PA.VER");
            }
            HASH_GOT(s_pt);
            s_off += s_got;
            if (s_got == 0u || s_off >= s_size) {
                break;
            }
        }
        Hash::sha256End(s_sha, s_dig);
        if (memcmp(s_dig, s_man[s_i].sha, 32) != 0) {
            FAIL(400u, s_man[s_i].name, "sha256 differs from PA.VER");
        }
    }
    s_delN = 0u;
    CALL(s_pt, Op::Read, WebStore::kRoot, kVer, 0u, P()->bufBytes);
    if (s_r == Res::Ok && s_size <= P()->bufBytes) {
        PT_CALL(s_pt, s_pvPt, parseVer(s_size, false));   /* its files not in the new list: deleted by the swap */
    }
    CALL(s_pt, Op::Create, WebStore::kUpd, kDel);
    if (s_r == Res::Ok && s_delN != 0u) {
        PT_CALL(s_pt, s_dlPt, writeDel());
        CALL(s_pt, Op::Append, WebStore::kUpd, kDel, 0u, s_dlN);
    }
    if (s_r == Res::Ok) {
        CALL(s_pt, Op::Create, WebStore::kUpd, kFlg);   /* the commit point */
    }
    if (s_r != Res::Ok) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r));
    }
    s_staging = false;
    PT_CALL(s_pt, s_swPt, swap());
    if (!s_swOk) {
        s_resume = true;   /* run again from the card's own UPD once this answer is out */
        FAIL(500u, nullptr, "swap stopped: it is run again");
    }
    s_st.commits++;
    ok();
    PT_END(s_pt);
}

PA_COLD bool jobAbort()
{
    PT_BEGIN(s_pt);
    s_staging = false;
    NOT_COMMITTED(s_pt);
    NO_CLIP_LEFT(s_pt);
    CALL(s_pt, Op::Rmdir, WebStore::kRoot, kUpd);
    if (!OKAY(s_r)) {
        FAIL(s_r == Res::NoCard ? 503u : 500u, nullptr, resText(s_r));
    }
    s_st.aborts++;
    ok();
    PT_END(s_pt);
}

PA_COLD bool jobBoot()
{
    PT_BEGIN(s_pt);
    s_staging = false;   /* a staged update does not live past a start or a card change: begin again */
    CALL(s_pt, Op::Stat, WebStore::kUpd, kFlg);
    if (s_r == Res::NotFound) {   /* no COMMIT.FLG: an update that was never committed; the root is whole, UPD/ goes */
        CALL(s_pt, Op::Read, WebStore::kUpd, kPut, 0u, P()->bufBytes);
        if (s_r == Res::Ok && s_size == 11u) {   /* a complete clip: its move first. An empty flag: not yet complete */
            memcpy(s_name, P()->buf, 11);
            CALL(s_pt, Op::Move, WebStore::kUpd, s_name, 0u, 0u, WebStore::kRoot);
        }
        if (!OKAY(s_r)) {   /* UPD stays: dropping it now could free a chain the root uses */
            bad(500u, nullptr, resText(s_r));
            PT_EXIT(s_pt);
        }
        CALL(s_pt, Op::Rmdir, WebStore::kRoot, kUpd);
        if (!OKAY(s_r)) {
            bad(500u, nullptr, resText(s_r));
        }
        s_st.cleared += s_r == Res::Ok ? 1u : 0u;
        PT_EXIT(s_pt);
    }
    if (s_r != Res::Ok) {   /* no card or no volume: looked at again when a card comes */
        PT_EXIT(s_pt);
    }
    s_manN = 0u;
    CALL(s_pt, Op::Read, WebStore::kUpd, kVer, 0u, P()->bufBytes);
    if (s_r == Res::Ok) {
        s_why = "";
        if (s_size <= P()->bufBytes) {
            PT_CALL(s_pt, s_pvPt, parseVer(s_size));
        }
        if (s_why) {
            bad(500u, nullptr, "UPD/PA.VER unreadable: swap not finished");
            PT_EXIT(s_pt);
        }
    }
    if (!OKAY(s_r)) {
        bad(500u, nullptr, resText(s_r));
        PT_EXIT(s_pt);
    }
    s_delN = 0u;
    CALL(s_pt, Op::Read, WebStore::kUpd, kDel, 0u, P()->bufBytes);
    if (s_r == Res::Ok) {
        PT_CALL(s_pt, s_dlPt, parseDel(s_size < P()->bufBytes ? s_size : P()->bufBytes));
    }
    PT_CALL(s_pt, s_swPt, swap());
    if (s_swOk) {
        s_st.resumed++;
    } else {
        bad(500u, nullptr, "swap stopped again");
    }
    PT_END(s_pt);
}

PA_COLD bool runJob()   /* while an upload or the boot check runs */
{
    switch (s_job) {
    case Job::Begin:  return jobBegin();
    case Job::File:   return jobFile();
    case Job::Commit: return jobCommit();
    case Job::Abort:  return jobAbort();
    case Job::Boot:   return jobBoot();
    case Job::Put:    return jobPut();
    default:          return true;
    }
}

/* true while the running request has nothing to do yet: the card is not ours, a card operation runs, body bytes are
 * still to come, or a piece of the hash is left. In RAM, run every pass of a request; the request is in flash */
bool waiting()
{
    if (!s_held) {
        s_held = WebStore::take(kWho);
    }
    if (!s_held) {
        return true;
    }
    if (s_op) {
        s_op = !storeStep();
    }
    if (s_rx) {
        s_rx = !(s_fill == s_chunk || s_gone || expired());
    }
    if (s_hash) {
        if (s_hAt < s_got) {
            hashSome();
        }
        s_hash = s_hAt < s_got;
    }
    return s_op || s_rx || s_hash;
}

/* one pass of the request: true once it is done */
PA_COLD bool step()   /* only while an update of the page runs */
{
    while (!waiting()) {
        if (runJob()) {
            return true;
        }
        if (!s_op && !s_rx && !s_hash) {
            return false;   /* it gave the pass back by itself */
        }
    }
    return false;
}

}  // namespace

namespace WebUpdate {

PA_COLD void begin(uint32_t (*ms)())
{
    s_ms       = ms;
    s_job      = Job::None;
    s_staging  = false;
    s_booting  = false;
    s_answered = false;
    s_rx       = false;
    s_resume   = false;
    s_held     = false;
    s_op       = false;
    s_hash     = false;
    WebStore::give(kWho);
}

PA_COLD bool boot()
{
    if (s_job != Job::None || P() == nullptr) {
        return false;   /* asked again next pass */
    }
    s_job     = Job::Boot;
    s_booting = true;
    s_gone    = true;   /* no page asked for it */
    s_pt.pc   = 0u;
    return true;
}

bool booting() { return s_booting; }
bool staging() { return s_staging; }

PA_COLD bool start(Kind k, const char *name83, uint32_t bodyBytes)
{
    const bool gone = s_gone;
    s_answered = false;
    s_gone     = false;   /* what follows is for the page that asks now */
    if (P() == nullptr) {
        bad(503u, nullptr, "no SD card side");
    } else if (s_booting) {   /* first: the boot check is a job too */
        bad(503u, nullptr, "finishing the last update");
    } else if (s_job != Job::None) {
        bad(409u, nullptr, "another update request runs");
    } else if (k == Kind::Begin && (bodyBytes == 0u || bodyBytes > P()->bufBytes)) {
        bad(bodyBytes == 0u ? 400u : 413u, nullptr, "PA.VER missing or too big");
    } else if (k == Kind::Put && (name83 == nullptr || (memcmp(name83 + 8, "PAV", 3) != 0 && memcmp(name83, kFw, 11) != 0))) {
        bad(400u, name83, "is not a clip (.PAV)");
    } else if (k == Kind::Put && memcmp(name83, kFw, 11) == 0 && FwUpdate::busy()) {
        bad(409u, nullptr, "a firmware update runs");
    } else if (k == Kind::Put && bodyBytes == 0u) {
        bad(400u, name83, "is empty");
    } else if (k == Kind::Put && s_staging) {
        bad(409u, nullptr, "a web app update runs");
    } else if ((k == Kind::File || k == Kind::Commit) && !s_staging) {
        bad(400u, nullptr, "no update begun");
    } else if (k == Kind::File && (name83 == nullptr || item(name83) == nullptr)) {
        bad(400u, name83, "is not in PA.VER");
    } else if (k == Kind::File && bodyBytes != item(name83)->bytes) {
        bad(400u, name83, "size differs from PA.VER");
    } else {
        s_job      = k == Kind::Begin ? Job::Begin : k == Kind::File ? Job::File : k == Kind::Commit ? Job::Commit : k == Kind::Put ? Job::Put : Job::Abort;
        s_pt.pc    = 0u;
        s_bodyLeft = (k == Kind::Begin || k == Kind::File || k == Kind::Put) ? bodyBytes : 0u;
        s_off      = 0u;
        s_lastMs   = s_ms();
        s_updMs    = s_ms();
        s_rx       = false;
        if (name83) {
            memcpy(s_name, name83, 11);
        }
        return true;
    }
    s_answered = true;
    s_gone     = gone;   /* of the request that still runs */
    return false;
}

PA_COLD uint32_t room()
{
    if (!s_rx) {
        return 0u;
    }
    const uint32_t k = s_chunk - s_fill;
    return k < CFG_WEB_HASH_PASS ? k : CFG_WEB_HASH_PASS;
}

PA_COLD uint32_t body(const uint8_t *d, uint32_t n)   /* a page being uploaded */
{
    if (!s_rx) {
        return 0u;
    }
    uint32_t k = s_chunk - s_fill;
    k          = k < n ? k : n;
    k          = k < CFG_WEB_HASH_PASS ? k : CFG_WEB_HASH_PASS;
    memcpy(P()->buf + s_fill, d, k);
    if (s_job == Job::File || s_job == Job::Put) {
        Hash::sha256Add(s_sha, d, k);
    }
    s_fill += k;
    s_bodyLeft -= k;
    s_lastMs = s_ms();
    return k;
}

void cancel() { s_gone = true; }

PA_COLD static void jobEnd()
{
    if (s_job == Job::Boot) {
        s_booting = false;
        s_answered = false;
    } else {
        s_answered = !s_gone;
    }
    s_job    = Job::None;
    s_rx     = false;
    s_held   = false;
    s_updMs  = s_ms();   /* the idle time counts from the end of the last request (review 12-21) */
    WebStore::give(kWho);
}

void task()
{
    if (s_job != Job::None && step()) {
        jobEnd();
    }
    if (s_resume && s_job == Job::None && !s_answered) {   /* a stopped swap: the boot check runs it again */
        s_resume  = false;
        s_job     = Job::Boot;
        s_booting = true;
        s_gone    = true;
        s_pt.pc   = 0u;
    }
    if (s_staging && s_job == Job::None && (uint32_t)(s_ms() - s_updMs) >= CFG_WEB_UPD_IDLE_MS) {
        s_staging = false;   /* let go; the staging folder stays and the next begin clears it */
    }
}

bool        answered() { return s_answered; }
uint16_t    status() { return s_status; }
const char *answer() { return s_ans; }
void        taken() { s_answered = false; }
const Stats &stats() { return s_st; }

}  // namespace WebUpdate
