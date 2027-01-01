/*
 * net/WebUpdate.h - the web app update onto the SD card (app/docs/DEVICE-WEB.md "Update"). PORTABLE: the card is a
 * WebStore::Port. Host test: test/web_test.cpp, power cut at every block write.
 *
 *   begin   body = the new PA.VER. Staging folder UPD dropped and made again, UPD/PA.VER written, the file list kept.
 *   file    body = one file of the list: UPD/<NAME>, its SHA-256 and size answered.
 *   commit  every staged file read back from the card and checked against PA.VER (size, SHA-256); old app files not
 *           in the new list into UPD/DELETE.LST; then UPD/COMMIT.FLG: from here the swap is finished whatever happens.
 *           Swap: every file UPD -> root, the old ones deleted, PA.VER last, then UPD dropped.
 *   abort   UPD dropped.
 *   put     one clip (<NAME>.PAV), no PA.VER: written into UPD; once complete UPD/PUT.FLG (its name), then moved over
 *           the root's file, its SHA-256 and size answered. A cut move is finished by boot(). A cut or failed upload leaves the old clip; its UPD is dropped at once. Not while staging.
 *   boot()  at start and when a card comes. UPD/COMMIT.FLG on the card: the swap is run again from the start (every
 *           step can run twice). UPD/ without it: an update never committed, UPD/ deleted. PA.VER must list INDEX.HTM.
 * Never touches the output or the measurement. Only one request at a time; the web server decides who may ask.
 */
#pragma once

#include <stdint.h>

namespace WebUpdate {

enum class Kind : uint8_t { Begin, File, Commit, Abort, Put };

void begin(uint32_t (*ms)());
bool boot();                    /* at start and when a card comes; false: busy, ask again */
bool booting();                 /* the boot check or its swap still runs */
bool staging();                 /* begin done, not committed or aborted */

/** A request. name83 for File. false = refused now: answer() holds why. */
bool     start(Kind k, const char *name83, uint32_t bodyBytes);
uint32_t room();                               /* body bytes body() takes now */
uint32_t body(const uint8_t *d, uint32_t n);   /* body bytes taken; 0 while the card writes */
void     cancel();                             /* the connection went away mid-request */
void     task();
bool     answered();                           /* the answer of the request is ready */
uint16_t status();                             /* HTTP status */
const char *answer();                          /* JSON */
void     taken();

struct Stats {
    uint32_t begun, files, commits, aborts, resumed, failed;
    uint32_t cleared;   /* uncommitted UPD/ folders deleted at start or when a card came */
    uint8_t  lastErr;   /* WebStore::Res of the last card failure */
    uint32_t swaps;   /* times the files of the web app were changed in the root, from its start on: a download that began before ends */
};
const Stats &stats();

}  // namespace WebUpdate
