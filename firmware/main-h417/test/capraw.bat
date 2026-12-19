@echo off
rem capraw.bat - builds test\capraw.cpp (the firmware's capacitor logic on raw captures). Run from firmware/main-h417.
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\PowerAnalyzer-hosttests
if not exist %OUT% mkdir %OUT%
cl /nologo /std:c++17 /EHsc /W4 /O2 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\" test\capraw.cpp /Fe:%OUT%\capraw.exe || exit /b 1
