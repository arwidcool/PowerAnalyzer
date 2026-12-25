#pragma once
/* v3f/SdTest.h - SD card speed test, debug image only (PA_TEST_SCREENS): console 'fonts test'. */
namespace SdTest {
bool start();   // false = clip playing
void task();
bool running();   // the test uses the card
}  // namespace SdTest
