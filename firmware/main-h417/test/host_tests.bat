@echo off
rem host_tests.bat - the host tests of the firmware's portable code, MSVC. Run from firmware/main-h417.
rem   fixmath_test  every 32-bit conversion = the 64-bit expression it replaced
rem   fat32_test    FONTS.BIN through v3f/Fat32 and display/FontPack on FAT32 images
rem   fmt_test      system/Fmt = C snprintf for every form the firmware uses
rem   protect_test  F21 short guard and supply-drop logic
rem   ramp_test     setpoint ramp, shaping and short guard on a model of the output (S10.7, S11)
rem                 for the board as built (CFG_HW_NOISE_FIX=0) and with HW-26 (1, the default)
rem   softrange_test software auto-range, the way down: time, no bouncing, one range at a time
rem   softdiv_test division and strtoul without the divide instruction (V5F) = the PC's own
rem   panel_crc_test the panel loader's CRC32 (include/panel_crc.h) = the panel build's own
rem   trip_test     F20 which sample the trip DMA copies first, every count of the stream
rem   cal_test      S14 calibration arithmetic (board/CalMath.h)
rem   gfx_test      display/Gfx blend without a divide, band canvas = frame buffer
rem   play_test     SD clips: card to panel at 30 fps on a timed model (v3f/Play)
rem   clock_test    every HCLK-derived constant and its limit, at 100 and at 200 MHz (PA_HCLK_200)
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\PowerAnalyzer-hosttests
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% test\fixmath_test.cpp /Fe:%OUT%\fixmath_test.exe || exit /b 1
cl %CF% test\fat32_test.cpp src\v3f\Fat32.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\fat32_test.exe || exit /b 1
cl %CF% test\fmt_test.cpp src\system\Fmt.cpp /Fe:%OUT%\fmt_test.exe || exit /b 1
cl %CF% test\protect_test.cpp /Fe:%OUT%\protect_test.exe || exit /b 1
cl %CF% /DCFG_HW_NOISE_FIX=0 test\ramp_test.cpp /Fe:%OUT%\ramp_test.exe || exit /b 1
cl %CF% test\softrange_test.cpp /Fe:%OUT%\softrange_test.exe || exit /b 1
%OUT%\softrange_test.exe || exit /b 1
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
%OUT%\protect_test.exe || exit /b 1
%OUT%\ramp_test.exe || exit /b 1
cl %CF% /DCFG_HW_NOISE_FIX=1 test\ramp_test.cpp /Fe:%OUT%\ramp_test_hw26.exe || exit /b 1
%OUT%\ramp_test_hw26.exe || exit /b 1
%OUT%\cal_test.exe || exit /b 1
cl %CF% /O2 /I src\display test\play_test.cpp src\v3f\Play.cpp src\v3f\Fat32.cpp src\display\Ili9488.cpp /Fe:%OUT%\play_test.exe || exit /b 1
%OUT%\play_test.exe || exit /b 1
cl %CF% test\clock_test.cpp /Fe:%OUT%\clock_test.exe || exit /b 1
cl %CF% /DPA_HCLK_200=0 test\clock_test.cpp /Fe:%OUT%\clock_test_100.exe || exit /b 1
%OUT%\gfx_test.exe || exit /b 1
%OUT%\clock_test.exe || exit /b 1
%OUT%\clock_test_100.exe || exit /b 1
echo HOST TESTS PASS
