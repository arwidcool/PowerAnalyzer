@echo off
rem lcdsim + model tests, MSVC. Usage: pc\build.bat   (from firmware/main-h417 or anywhere)
setlocal enabledelayedexpansion
set ROOT=%~dp0..
set OUT=D:\pio-build\PowerAnalyzer-lcdsim
if not exist "%OUT%" mkdir "%OUT%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%ROOT%"
set FLAGS=/std:c++17 /W4 /EHsc /O2 /nologo /FC /DPA_TEST_SCREENS=1 /D_CRT_SECURE_NO_WARNINGS /I include /I src /I pc /Fo"%OUT%\\"
echo == lcdtests
cl %FLAGS% /Fe"%OUT%\lcdtests.exe" pc\tests\model_tests.cpp pc\Ili9488Model.cpp pc\png_write.cpp
if errorlevel 1 exit /b 1
if not exist src\display\*.cpp (echo src\display missing: lcdsim skipped & exit /b 2)
echo == lcdsim
set SRCS=
for %%f in (src\display\*.cpp) do if /i not "%%~nxf"=="Gfx.cpp" set SRCS=!SRCS! %%f
rem Gfx.cpp is compiled inside pc\GfxLogged.cpp (text logging, F25)
cl %FLAGS% /Fe"%OUT%\lcdsim.exe" pc\*.cpp !SRCS!
if errorlevel 1 exit /b 1
echo BUILD OK
