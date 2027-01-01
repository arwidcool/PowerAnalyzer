@echo off
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\pa-m5-d
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% /DCFG_HW_NOISE_FIX=0 test\ramp_test.cpp /Fe:%OUT%\ramp_test.exe || exit /b 1
%OUT%\ramp_test.exe || exit /b 1
cl %CF% /DCFG_HW_NOISE_FIX=1 test\ramp_test.cpp /Fe:%OUT%\ramp_test_hw26.exe || exit /b 1
%OUT%\ramp_test_hw26.exe || exit /b 1
cl %CF% /O2 test\digio_test.cpp /Fe:%OUT%\digio_test.exe || exit /b 1
%OUT%\digio_test.exe || exit /b 1
cl %CF% /O2 test\pd_test.cpp /Fe:%OUT%\pd_test.exe || exit /b 1
%OUT%\pd_test.exe || exit /b 1
cl %CF% /O2 test\pdrx_test.cpp /Fe:%OUT%\pdrx_test.exe || exit /b 1
%OUT%\pdrx_test.exe || exit /b 1
cl /I test\stub\battcard %CF% test\battcard_test.cpp /Fe:%OUT%\battcard_test.exe || exit /b 1
%OUT%\battcard_test.exe || exit /b 1
echo PART PASS
