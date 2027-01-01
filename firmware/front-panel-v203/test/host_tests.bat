@echo off
rem host_tests.bat - the panel firmware's portable code on the PC, MSVC. Run from firmware/front-panel-v203.
rem   reset_test   include/reset_rule.h, every combination of the reset flags
rem   resume_test  include/resume_rule.h: on again after a power cut by USB-C power delivery, never after another one
rem   key_test     include/key_scan.h and key_logic.h on the key matrix as a circuit, POWER key bounce
rem   enc_test     include/enc_logic.h: one step a detent, bounce, a start between two detents
rem   leds_test    KeyLeds, Matrix, Link and Power on a model of TIM1, DMA and the 24 key lights
rem   fan_test     board/Fan.cpp: the speed is there for as long as the fan turns
rem   loader_test  src/loader/Loader.cpp on a simulated flash controller (32-bit build)
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
if "%OUT%"=="" set OUT=D:\pio-build\PowerAnalyzer-front-panel-hosttests
if not exist %OUT% mkdir %OUT%
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul
set CF=/nologo /std:c++17 /EHsc /W3 /O2 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /Fo"%OUT%\\"
cl %CF% test\reset_test.cpp /Fe:%OUT%\reset_test.exe || exit /b 1
%OUT%\reset_test.exe || exit /b 1
cl %CF% test\resume_test.cpp /Fe:%OUT%\resume_test.exe || exit /b 1
%OUT%\resume_test.exe || exit /b 1
cl %CF% test\key_test.cpp /Fe:%OUT%\key_test.exe || exit /b 1
%OUT%\key_test.exe || exit /b 1
cl %CF% test\enc_test.cpp /Fe:%OUT%\enc_test.exe || exit /b 1
%OUT%\enc_test.exe || exit /b 1
cl %CF% /I test\stub /wd4312 /wd4302 /wd4311 test\loader_test.cpp /Fe:%OUT%\loader_test.exe /link /LARGEADDRESSAWARE || exit /b 1
%OUT%\loader_test.exe || exit /b 1
cl %CF% /wd4005 /wd4311 /wd4302 /wd4312 /FIleds_pre.h /I test\stub_leds /I src test\leds_test.cpp src\board\KeyLeds.cpp src\board\Matrix.cpp src\board\Link.cpp src\board\Power.cpp /Fe:%OUT%\leds_test.exe /link /LARGEADDRESSAWARE:NO || exit /b 1
%OUT%\leds_test.exe || exit /b 1
cl %CF% /wd4005 /wd4311 /wd4302 /wd4312 /FIleds_pre.h /I test\stub_leds /I src test\fan_test.cpp /Fe:%OUT%\fan_test.exe || exit /b 1
%OUT%\fan_test.exe || exit /b 1
echo HOST TESTS PASS
