@echo off
rem Builds Z5PixelShiftMerge.exe (GUI) and pstool_cli.exe (command line) with MSVC (Visual Studio 2022+ C tools).
setlocal
set VS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat
if not exist "%VS%" (echo vcvars64.bat not found & exit /b 1)
call "%VS%" >nul || exit /b 1
cd /d "%~dp0"
if "%1"=="" (set OUT=build) else (set OUT=%1)
if not exist "%OUT%" mkdir "%OUT%"
set CFLAGS=/nologo /O2 /W3 /utf-8 /MT /std:c17 /DUNICODE /D_UNICODE
cl %CFLAGS% /Fo"%OUT%\\" /Fe"%OUT%\pstool_cli.exe" pstool_cli.c pstool_core.c || exit /b 1
if exist pstool_gui.c (
  rc /nologo /fo"%OUT%\pstool.res" pstool.rc || exit /b 1
  cl %CFLAGS% /Fo"%OUT%\\" /Fe"%OUT%\Z5PixelShiftMerge.exe" pstool_gui.c pstool_core.c "%OUT%\pstool.res" /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib shell32.lib ole32.lib comdlg32.lib uuid.lib || exit /b 1
)
echo OK
