// shothold_test.cpp - a screenshot and a display core that answers after the time limit: it must not stay frozen. The real v5f/DisplayLink.cpp,
// linked with /FORCE:UNRESOLVED: only what this path calls is here. Build: test/host_tests.bat
#include <initializer_list>
#include <stdarg.h>
#include <stdio.h>
#include "system/Debug.h"   /* before the chip header */
#include "pins_pre.h"
enum { EXTI15_8_IRQn };
static void NVIC_EnableIRQ(int) {}
static void NVIC_SetPriority(int, int) {}
#include "../src/v5f/DisplayLink.cpp"

static uint32_t T = 1000u;
static bool     g_sending;
uint32_t millis() { return T; }
SharedMailbox g_mailbox;
void Debug::printf(const char *, ...) {}
bool Shot::start(const Shot::Transport &, const uint8_t *, uint32_t, uint16_t, uint16_t, const char *, uint32_t) { return g_sending = true; }
bool Shot::active() { return g_sending; }

static bool     g_held;   // the display core, v3f/Panel.cpp: it acts on the newest request only
static uint32_t g_seen;
static void display()
{
    if (g_mailbox.req.seq == g_seen) return;
    g_seen = g_mailbox.req.seq;
    if (g_mailbox.req.kind == Mbox::kReqHold) g_held = g_mailbox.req.arg != 0u;
    g_mailbox.disp.ack = Mbox::kAckOk; g_mailbox.disp.ack_seq = g_seen;
}
static void pass(uint32_t ms, bool up) { for (; ms != 0u; ms--) { T++; if (up) display(); answer(T); shoot(); } }
static int bad;
static void is(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }

int main()
{
    g_mailbox.disp.magic = CFG_MBOX_MAGIC; g_mailbox.disp.fb_bytes = 1000u;
    char a0[] = "shot", *av[] = {a0};
    cmdShot(1, av); pass(10, true);
    is(g_held && g_sending, "a shot holds the display while it goes out");
    g_sending = false; pass(10, true);
    is(!g_held && s_shoot == Shoot::Idle, "and lets it go at its end");

    for (uint32_t late : {501u, 502u, 503u, 600u, 1100u, 3000u}) {
        cmdShot(1, av); pass(late, false); pass(2000, true);
        printf("      answer after %u ms: ", (unsigned)late);
        is(!g_held && s_shoot == Shoot::Idle, "the display is not left frozen");
    }
    // it takes the request just before the limit and answers after it
    cmdShot(1, av); pass(499, false); g_held = true; g_seen = g_mailbox.req.seq; pass(20, false); pass(2000, true);
    is(!g_held, "taken before the limit, answered after it: not left frozen");
    // another request without an answer while the shot goes out
    cmdShot(1, av); pass(10, true); post(Mbox::kReqBl, 50u, nullptr, true); pass(600, false); g_sending = false; pass(2000, true);
    is(!g_held, "another request unanswered during a shot: let go at its end");
    printf("shothold_test: %s\n", bad ? "FAIL" : "pass");
    return bad;
}
