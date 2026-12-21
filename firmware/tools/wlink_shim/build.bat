@echo off
rem build.bat - the WCHLinkDll.dll shim (32-bit) and an OpenOCD copy that uses it, in D:\pio-build\openocd-wlink.
rem The PlatformIO package stays as it is. Run again after a PlatformIO update of tool-openocd-riscv-wch.
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
set OUT=D:\pio-build\openocd-wlink
set PKG=%USERPROFILE%\.platformio\packages\tool-openocd-riscv-wch
if not exist "%OUT%" mkdir "%OUT%"
robocopy "%PKG%" "%OUT%" /E /NFL /NDL /NJH /NJS /NP >nul
if errorlevel 8 exit /b 1
cl /nologo /O2 /W4 /LD /Fo"%OUT%\\" "%~dp0wlink_shim.c" /link /DEF:"%~dp0wlink_shim.def" /OUT:"%OUT%\bin\WCHLinkDll.dll" /IMPLIB:"%OUT%\wlink_shim.lib" kernel32.lib || exit /b 1
del "%OUT%\wlink_shim.lib" "%OUT%\wlink_shim.exp" "%OUT%\wlink_shim.obj" 2>nul
echo shim built: %OUT%\bin\WCHLinkDll.dll
