@echo off
rem host_tests.bat - the host tests of the firmware's portable code, MSVC. Run from firmware/main-h417.
rem   pinset_test   shared/PinSet.h = the SDK's pin setup, every pin, mode, speed and function
rem   fixmath_test  every 32-bit conversion = the 64-bit expression it replaced
rem   copy_test     memcpy by words (fastcopy.h) and the short way for plain samples (board/SamplePairs.h) = the plain ones
rem   order_test    which frames read OUT+: rates, gaps, over the ring end, a range change, a single read, a restart, 2^32 (board/SlotOrder.h)
rem   fat32_test    FONTS.BIN through v3f/Fat32 and display/FontPack on FAT32 images
rem   fmt_test      system/Fmt = C snprintf for every form the firmware uses
rem   protect_test  F21 short guard and supply-drop logic, limit events
rem   keep_test     saved settings of the firmware before survive, factory reset, fault log
rem   ramp_test     setpoint ramp, shaping and short guard on a model of the output (S10.7, S11)
rem                 for the board as built (CFG_HW_NOISE_FIX=0) and with HW-26 (1, the default)
rem   softrange_test software auto-range, the way down: time, no bouncing, one range at a time
rem   fastgate_test the real board/RangeCmp with the old and the new gate resistors, and the wrong ones set (board/FastRange.h)
rem   lowlift_test  the wave on the set voltage at the change to LOW (board/LowLift.h)
rem   ccmode_test   CC mode while battery or sequence moves the set voltage (board/CcMark.h, CcTrim.h)
rem   ccdamp_test   CC mode: the term against the swing on a load that holds its voltage (board/CcDamp.h)
rem   softdiv_test division and strtoul without the divide instruction (V5F) = the PC's own
rem   panel_crc_test the panel loader's CRC32 (include/panel_crc.h) = the panel build's own
rem   trip_test     F20 which sample the trip DMA copies first, every count of the stream
rem   cal_test      S14 calibration arithmetic (board/CalMath.h)
rem   curcal_test   Calibrate current gives back what was set before it: no limit set stays no limit set
rem   calguide_test the guided calibration on the real board/Cal.cpp: the user's voltage and limit are back at its end
rem   calmeter_test the guided calibration with a meter on a unit with known errors: error before and after, every way out, every wrong value
rem   calcut_test   power lost or a write that fails while the seven records of the calibration are saved: the old one or the new one, never a mix
rem   creep_test    the capacitor's creep model in integers = in double (board/CreepLogic.h)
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
rem   carry_test    what the ADC input keeps of the channel before, taken off (board/ChannelCarry.h)
rem   clock_test    every HCLK-derived constant and its limit, at 100 and at 200 MHz (PA_HCLK_200)
rem   webguard_test HTTP request line or command line, on the raw command ports (net/WebGuard)
rem   web_test      web server: SHA-1/256, base64, HTTP and WebSocket parser, FatW on FAT32 images, the app
rem                 update with a power cut at every block write (net/Http, net/WebUpdate, v3f/FatW)
rem   sdwrite_test  uploads through v3f/SdIo and FatW: write-behind, power cuts, card errors, a clip, a time model
rem   sdio_test     when a card counts as new for the web server: once per card, not per transfer (v3f/SdIo)
rem   sdgone_test   the SD card taken out, put back, swapped, or one bad answer, at every step (v3f/SdCard)
rem   sdcard_test   SD block writes on a model of the controller: every block sent is the right buffer (v3f/SdCard)
rem   batt_test     battery emulation: charge counting, and the resistance loop on a model of the output, every load
rem   seq_test      sequence run: every step, tick by tick
rem   limit_test    at the current limit: hold, fold back, turn off, on a model of the output with and without Q13 (board/LimitLogic.h)
rem   mode_test     the real board/SourceMode and board/OutputSeq on a modelled board: protections, output off, ceilings
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\pa-m5-a
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% test\pinset_test.cpp /Fe:%OUT%\pinset_test.exe || exit /b 1
%OUT%\pinset_test.exe || exit /b 1
cl %CF% test\fixmath_test.cpp /Fe:%OUT%\fixmath_test.exe || exit /b 1
cl %CF% /O2 test\copy_test.cpp /Fe:%OUT%\copy_test.exe || exit /b 1
%OUT%\copy_test.exe || exit /b 1
cl %CF% /O2 test\order_test.cpp /Fe:%OUT%\order_test.exe || exit /b 1
%OUT%\order_test.exe || exit /b 1
cl %CF% test\fat32_test.cpp src\v3f\Fat32.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\fat32_test.exe || exit /b 1
cl %CF% test\fmt_test.cpp src\system\Fmt.cpp /Fe:%OUT%\fmt_test.exe || exit /b 1
cl %CF% /DPA_FMT_FOLDED test\fmt_test.cpp src\system\Fmt.cpp /Fe:%OUT%\fmt_fold_test.exe || exit /b 1
cl %CF% test\protect_test.cpp /Fe:%OUT%\protect_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /W1 /O2 test\selftest_test.cpp src\system\Fmt.cpp /Fe:%OUT%\selftest_test.exe || exit /b 1
%OUT%\selftest_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calguide_test.cpp src\board\OutputSeq.cpp /Fe:%OUT%\calguide_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calmeter_test.cpp src\board\OutputSeq.cpp src\board\CalGuide.cpp src\board\CurCal.cpp /Fe:%OUT%\calmeter_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calcut_test.cpp src\board\Store.cpp src\board\OutputSeq.cpp src\board\CalGuide.cpp src\board\CurCal.cpp /Fe:%OUT%\calcut_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\curcal_test.cpp src\board\OutputSeq.cpp /Fe:%OUT%\curcal_test.exe || exit /b 1
%OUT%\curcal_test.exe || exit /b 1
%OUT%\calguide_test.exe || exit /b 1
%OUT%\calmeter_test.exe || exit /b 1
%OUT%\calcut_test.exe || exit /b 1
cl %CF% test\softrange_test.cpp /Fe:%OUT%\softrange_test.exe || exit /b 1
%OUT%\softrange_test.exe || exit /b 1
cl /wd4005 /wd4068 /I test\stub\range /I test\stub /FI gnu.h %CF% /W1 /O2 test\fastgate_test.cpp /Fe:%OUT%\fastgate_test.exe || exit /b 1
%OUT%\fastgate_test.exe || exit /b 1
%OUT%\fastgate_test.exe points || exit /b 1
cl %CF% /O2 test\lowlift_test.cpp /Fe:%OUT%\lowlift_test.exe || exit /b 1
%OUT%\lowlift_test.exe || exit /b 1
cl %CF% /O2 test\ccdamp_test.cpp /Fe:%OUT%\ccdamp_test.exe || exit /b 1
%OUT%\ccdamp_test.exe || exit /b 1
cl %CF% /O2 test\ccmode_test.cpp /Fe:%OUT%\ccmode_test.exe || exit /b 1
%OUT%\ccmode_test.exe || exit /b 1
cl %CF% /O2 test\softdiv_test.cpp /Fe:%OUT%\softdiv_test.exe || exit /b 1
%OUT%\softdiv_test.exe || exit /b 1
cl %CF% test\panel_crc_test.cpp /Fe:%OUT%\panel_crc_test.exe || exit /b 1
%OUT%\panel_crc_test.exe || exit /b 1
cl %CF% test\trip_test.cpp /Fe:%OUT%\trip_test.exe || exit /b 1
%OUT%\trip_test.exe || exit /b 1
cl %CF% test\cal_test.cpp /Fe:%OUT%\cal_test.exe || exit /b 1
cl %CF% /I src\display test\gfx_test.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\gfx_test.exe || exit /b 1
%OUT%\fixmath_test.exe || exit /b 1
%OUT%\fat32_test.exe sdcard\FONTS.BIN || exit /b 1
%OUT%\fmt_test.exe || exit /b 1
%OUT%\fmt_fold_test.exe || exit /b 1
python test\fmt_pack_test.py || exit /b 1
python test\outline_test.py || exit /b 1
%OUT%\protect_test.exe || exit /b 1
%OUT%\cal_test.exe || exit /b 1
%OUT%\gfx_test.exe || exit /b 1
echo PART PASS
