@echo off
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\ag-cap2-ht-e
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% /O2 test\carry_test.cpp /Fe:%OUT%\carry_test.exe || exit /b 1
%OUT%\carry_test.exe || exit /b 1
