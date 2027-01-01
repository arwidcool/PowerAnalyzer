/*
 * board/CalGuide.h - the guided calibration with any meter (CAL:GUID:...). The unit knows the points, the limits, the settling and the
 * checks; the PC shows what it asks for and passes the meter's value. The output is the unit's own meanwhile: CurCal::busy() says so.
 * What is found is a correction of the calibration in force (Cal::bend, gain, limits), in RAM until SAVE. Ended any other way: output off,
 * the stored calibration and the user's settings back. All of it runs from flash, only see() does not.
 */
#pragma once

#include <stdint.h>

namespace CalGuide {

enum Part : uint8_t { Volt, Fine, Zero, Low, Mid, High, Lim, kParts };
enum class Set : uint8_t { Few, Many, Check };
enum class St : uint8_t { Idle, Wire, Move, Set, Test, Read, Run, Done, Save };
enum class Note : uint8_t { None, Off, On, Short, LoadOn, NoLoad, Strong, Weak, Open, Moved, Applied, Saved, Restored, Aborted, Lost, TurnedOff, NotSettled, SaveFailed };

struct Now {
    St       st;
    Part     part;
    Note     note;
    bool     ua;           /* ask and i are uA, not nA */
    int32_t  k, n, out;    /* point from 1, points, left out */
    int32_t  setMv, ask, uv, i;
    int32_t  left, still;  /* s */
    int32_t  unsaved;
};
struct Point {
    bool     ua;           /* they are uA, not nA; volts: uV */
    int32_t  st, setMv, ask, m, mUv, was, is;
};

bool        busy();
bool        volts();         /* the main value is volts */
void        touch();         /* the PC is there */
/* nullptr = done, else why not */
const char *start(Part p, Set s, uint32_t milliOhm, uint32_t mW);
const char *next();
const char *take();
const char *value(int64_t m, int32_t mUv, bool haveUv, int32_t digitUv);   /* uV or nA */
const char *skip();
const char *back();
const char *apply();
const char *save(uint32_t date);
const char *dataIn(uint16_t n, const char *hex);
const char *dataEnd(bool whole, bool right);   /* as many bytes as ours, the checksum too */
void        abort();
void        now(Now &n);
bool        point(uint8_t n, Point &p);
void        task();

extern bool g_see;
void        see(int32_t na, int32_t ua);  /* every ms the output stands still in one range */
void        seeUv(int32_t uv);            /* ... the fast reading with its table */

}  // namespace CalGuide
