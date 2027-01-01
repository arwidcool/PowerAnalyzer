@echo off
rem host_tests.bat - the host tests of the firmware's portable code, MSVC. Run from firmware/main-h417.
rem   pinset_test   shared/PinSet.h = the SDK's pin setup, every pin, mode, speed and function
rem   fixmath_test  every 32-bit conversion = the 64-bit expression it replaced
rem   copy_test     memcpy by words (fastcopy.h) and the short way for plain samples (board/SamplePairs.h) = the plain ones
rem   fat32_test    FONTS.BIN through v3f/Fat32 and display/FontPack on FAT32 images
rem   fmt_test      system/Fmt = C snprintf for every form the firmware uses
rem   watch_test    the watchdog: held loop, dead interrupt, readings gone, at every LSI speed, and the reset flags (board/WatchLogic.h)
rem   protect_test  F21 short guard and supply-drop logic, limit events
rem   keep_test     saved settings of the firmware before survive, factory reset, fault log
rem   ramp_test     setpoint ramp, shaping and short guard on a model of the output (S10.7, S11)
rem                 for the board as built (CFG_HW_NOISE_FIX=0) and with HW-26 (1, the default)
rem   softrange_test software auto-range, the way down: time, no bouncing, one range at a time
rem   ccmode_test   CC mode while battery or sequence moves the set voltage (board/CcMark.h, CcTrim.h)
rem   ccdamp_test   CC mode: the term against the swing on a load that holds its voltage (board/CcDamp.h)
rem   softdiv_test division and strtoul without the divide instruction (V5F) = the PC's own
rem   panel_crc_test the panel loader's CRC32 (include/panel_crc.h) = the panel build's own
rem   trip_test     F20 which sample the trip DMA copies first, every count of the stream
rem   cal_test      S14 calibration arithmetic (board/CalMath.h)
rem   creep_test    the capacitor's creep model in integers = in double (board/CreepLogic.h)
rem   overrange_test a fixed range over its end: which amplifier is read (board/OverRange.h)
rem   movewait_test when a move that starts in LOW takes MID (board/MoveWait.h)
rem   zeroline_test the level and slope fit of the start-up zero sweep (board/ZeroLine.h)
rem   disturb_test  the disturbed state of the board found, steps and moving loads not (board/DisturbLogic.h). On raw records:
rem                 test\disturbraw.cpp
rem   window_test   the front panel's 100 ms readings: the real CapModel.cpp on made-up samples, against MEAS
rem   capread_test  a reading is its own raw samples less the capacitor: no lag, no hold (board/CapRead.h)
rem   streamcorr_test the correction beside the raw codes in a stream frame (board/StreamCorr.h)
rem   logictap_test the logic lines beside the samples: every byte its own frame's, or none (board/LogicTap.h)
rem   driftfit_test the set voltage's correction carried to the next voltage (board/DriftFit.h)
rem   volttrim_test the fast ADC's drift against the slow one, for MEAS, panel and stream (board/VoltTrim.h)
rem   gfx_test      display/Gfx blend without a divide, band canvas = frame buffer
rem   play_test     SD clips: card to panel at 30 fps on a timed model (v3f/Play)
rem   frame_test    display/Frame on a timed bus and panel scan: no refresh shows half a write, frames a second of the screens
rem   panel_test    front panel screens (display/PanelScreen) with a pretend main core: numbers, key flow, a partial redraw
rem                 = a full one, random keys. panel_test FONTS.BIN shots DIR writes the 25 screens as PNG
rem   knob_test     the same screens by the knob alone: everything reached, changed and left, the output rules, 200,000 random inputs
rem   carry_test    what the ADC input keeps of the channel before, taken off (board/ChannelCarry.h)
rem   clock_test    every HCLK-derived constant and its limit, at 100 and at 200 MHz (PA_HCLK_200)
rem   webguard_test HTTP request line or command line, on the raw command ports (net/WebGuard)
rem   web_test      web server: SHA-1/256, base64, HTTP and WebSocket parser, FatW on FAT32 images, the app
rem                 update with a power cut at every block write (net/Http, net/WebUpdate, v3f/FatW)
rem   sdwrite_test  uploads through v3f/SdIo and FatW: write-behind, power cuts, card errors, a clip, a time model
rem   sdio_test     when a card counts as new for the web server: once per card, not per transfer (v3f/SdIo)
rem   sdgone_test   the SD card taken out, put back, swapped, or one bad answer, at every step (v3f/SdCard)
rem   spillfile_test a file or a clip asked for while the stream waits on the card: neither holds the other up (v3f/SdFile, SdSpill)
rem   sdcard_test   SD block writes on a model of the controller: every block sent is the right buffer (v3f/SdCard)
rem   batt_test     battery emulation: charge counting, and the resistance loop on a model of the output, every load
rem   seq_test      sequence run: every step, tick by tick
rem   overcurr_test the over-current trip on the real board/Protect.cpp: our own capacitor is no load, a device is
rem   mode_test     the real board/SourceMode and board/OutputSeq on a modelled board: protections, output off, ceilings
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\pa-m5-c
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% /O2 test\web_test.cpp src\net\Hash.cpp src\net\WebStore.cpp src\net\WebUpdate.cpp src\net\CardOps.cpp src\net\FwUpdate.cpp src\net\HttpParse.cpp src\v3f\FatW.cpp src\v3f\Fat32.cpp src\system\Fmt.cpp /Fe:%OUT%\web_test.exe || exit /b 1
cl %CF% /O2 /I pc /I src\display test\updscreen_test.cpp src\display\UpdateScreen.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\updscreen_test.exe || exit /b 1
%OUT%\updscreen_test.exe sdcard\FONTS.BIN %OUT% || exit /b 1
cl %CF% /O2 test\fwupdate_test.cpp src\net\FwUpdate.cpp src\net\Hash.cpp src\net\WebStore.cpp src\system\Fmt.cpp /Fe:%OUT%\fwupdate_test.exe || exit /b 1
rem fwupdate_test needs a real update file: tools\loader_test.sh makes one and runs it
%OUT%\web_test.exe || exit /b 1
cl %CF% /O2 test\webguard_test.cpp /Fe:%OUT%\webguard_test.exe || exit /b 1
%OUT%\webguard_test.exe || exit /b 1
cl /I test\stub\sdio %CF% test\sdio_test.cpp /Fe:%OUT%\sdio_test.exe || exit /b 1
%OUT%\sdio_test.exe || exit /b 1
cl /I test\stub\sdio %CF% /O2 test\sdwrite_test.cpp src\net\Hash.cpp src\net\WebStore.cpp src\net\WebUpdate.cpp src\net\FwUpdate.cpp src\net\HttpParse.cpp src\v3f\FatW.cpp src\v3f\Fat32.cpp src\system\Fmt.cpp /Fe:%OUT%\sdwrite_test.exe || exit /b 1
%OUT%\sdwrite_test.exe || exit /b 1
cl /I test\stub\sdmmc %CF% test\sdcard_test.cpp /Fe:%OUT%\sdcard_test.exe || exit /b 1
%OUT%\sdcard_test.exe || exit /b 1
cl /I test\stub\sdmmc %CF% test\sdgone_test.cpp /Fe:%OUT%\sdgone_test.exe || exit /b 1
%OUT%\sdgone_test.exe || exit /b 1
cl /I test\stub\spill /DCH32H417 /DCore_V3F %CF% test\spillfile_test.cpp src\v3f\SdFile.cpp /Fe:%OUT%\spillfile_test.exe || exit /b 1
%OUT%\spillfile_test.exe || exit /b 1
cl %CF% /O2 /I src\display test\panel_test.cpp src\display\PanelScreen.cpp src\display\PanelData.cpp src\display\PanelText.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\panel_test.exe || exit /b 1
%OUT%\panel_test.exe sdcard\FONTS.BIN || exit /b 1
cl %CF% /O2 /I src\display test\knob_test.cpp src\display\PanelScreen.cpp src\display\PanelData.cpp src\display\PanelText.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\knob_test.exe || exit /b 1
%OUT%\knob_test.exe sdcard\FONTS.BIN || exit /b 1
cl %CF% /O2 test\batt_test.cpp /Fe:%OUT%\batt_test.exe || exit /b 1
%OUT%\batt_test.exe || exit /b 1
cl %CF% /O2 test\seq_test.cpp /Fe:%OUT%\seq_test.exe || exit /b 1
%OUT%\seq_test.exe || exit /b 1
cl %CF% /O2 test\movewait_test.cpp /Fe:%OUT%\movewait_test.exe || exit /b 1
%OUT%\movewait_test.exe || exit /b 1
cl %CF% /O2 test\letdown_test.cpp /Fe:%OUT%\letdown_test.exe || exit /b 1
%OUT%\letdown_test.exe || exit /b 1
cl %CF% /O2 test\overrange_test.cpp /Fe:%OUT%\overrange_test.exe || exit /b 1
%OUT%\overrange_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\overcurr_test.cpp /Fe:%OUT%\overcurr_test.exe || exit /b 1
%OUT%\overcurr_test.exe || exit /b 1
cl /I test\stub %CF% /O2 test\mode_test.cpp /Fe:%OUT%\mode_test.exe || exit /b 1
%OUT%\mode_test.exe || exit /b 1
cl %CF% /I test\stub /FI gnu.h test\keep_test.cpp src\board\Settings.cpp src\board\Store.cpp src\system\Fault.cpp /Fe:%OUT%\keep_test.exe || exit /b 1
%OUT%\keep_test.exe || exit /b 1
cl %CF% /O2 test\slot_test.cpp /Fe:%OUT%\slot_test.exe || exit /b 1
%OUT%\slot_test.exe || exit /b 1
cl %CF% /O2 test\slotstart_test.cpp /Fe:%OUT%\slotstart_test.exe || exit /b 1
%OUT%\slotstart_test.exe || exit /b 1
cl %CF% /O2 test\slotbus_test.cpp /Fe:%OUT%\slotbus_test.exe || exit /b 1
%OUT%\slotbus_test.exe || exit /b 1
cl %CF% /O2 test\frameturn_test.cpp /Fe:%OUT%\frameturn_test.exe || exit /b 1
%OUT%\frameturn_test.exe || exit /b 1
cl %CF% /O2 test\rxring_test.cpp /Fe:%OUT%\rxring_test.exe || exit /b 1
%OUT%\rxring_test.exe || exit /b 1
cl %CF% /O2 test\watch_test.cpp /Fe:%OUT%\watch_test.exe || exit /b 1
%OUT%\watch_test.exe || exit /b 1
echo PART PASS
