/*
 * board/CapTake.cpp - see CapTake.h. The one file built for the FPU (tools/extra_flags.py): nothing in it runs in an interrupt.
 */
#include "board_config.h"

#if CFG_DEV_CORR
#include "board/Acq.h"
#include "board/CapList.h"
#include "board/CapModel.h"
#include "board/CapTake.h"
#include "board/Setpoints.h"
#include "board/StreamCorr.h"

static_assert(CapCurrent::kF == StreamCorr::kCount && CapCurrent::kOff == StreamCorr::Starts::kOff && CapCurrent::kNone == StreamCorr::kNone, "one frame, one meaning");
static_assert(CFG_ACQ_RING / CapCurrent::kF - 3u <= CapCurrent::kOuts, "the lists last as long as the samples can be sent");

namespace {

constexpr uint32_t kF = CapCurrent::kF;
/* A frame waits for the next one, and that for the model's step over its end. Later than this it goes without */
constexpr uint32_t kWaitMost = 2u * kF + StreamCorr::kWait;

CapCurrent::Engine s_e;
uint32_t           s_run, s_cur;
bool               s_on;
int32_t            s_capNf;

bool one()
{
    Acq::View v;
    Acq::view(v);
    const uint32_t from = (v.from + kF - 1u) & ~(kF - 1u);
    if (!v.on || !s_on || v.run != s_run || (int32_t)(s_cur - from) < 0 || (int32_t)(v.dma - s_cur) > (int32_t)(CFG_ACQ_RING - kF)) {
        s_on  = v.on;   /* a new run, or it was not here for 14 ms */
        s_run = v.run;
        s_cur = v.done - from < 2u * kF ? from : v.done & ~(kF - 1u);
        s_e.reset();
        return false;
    }
    if ((int32_t)(v.done - s_cur - kF) < 0) {
        return false;
    }
    CapCurrent::In in;
    uint8_t        marks = 0u;
    int32_t        capNf;
    const StreamCorr::Got got = CapModel::frameCorr(s_cur, v.done, in.corrNa, marks, capNf);
    if (got == StreamCorr::Got::Wait) {
        return false;
    }
    if ((s_cur / kF & 15u) == 0u || s_capNf == 0) {   /* as often as the header tells it: the law was fitted that way */
        s_capNf = capNf;
    }
    in.code    = Acq::codeRing();
    in.flag    = Acq::flagRing();
    in.mask    = CFG_ACQ_RING - 1u;
    in.first   = s_cur;
    in.capNf   = s_capNf;
    in.startAt = Setpoints::startIn(s_cur);
    in.known   = got != StreamCorr::Got::No;
    in.slope   = (marks & StreamCorr::kSloped) != 0u;
    in.move    = got == StreamCorr::Got::Move;
    in.fixed   = (v.lag & CFG_ACQ_LAG_FIXED) != 0u;
    in.timed   = true;   /* StreamCorr::kRiseTimed */
    s_e.put(in);
    s_cur += kF;
    return true;
}

}  // namespace

void CapTake::task() { (void)(one() && one()); }   /* two: a pass can be longer than a frame */

int32_t CapTake::list(uint32_t first, uint32_t done, uint8_t *b)
{
    const CapCurrent::Out *const o = s_e.find(first);
    if (o != nullptr) {
        return (int32_t)CapList::put(*o, b);
    }
    return (int32_t)(done - first) < (int32_t)kWaitMost && (int32_t)(first + kF - s_cur) >= 0 ? -1 : 0;
}
#endif
