#pragma once
/* v3f/SdTest.h - when does the SD card pause in a write? Eight ways to write the same 4 MB, about 15 s: console 'fonts test', then 'fonts'. */
namespace SdTest {
bool start();     // false = a clip, a file or the stream's waiting line has the card
void task();
bool running();   // the test uses the card
}  // namespace SdTest
