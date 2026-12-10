@echo off
rem Builds tvlauncher.exe with the shared FASM in d:\data\ai\projects\.tools\fasm
setlocal
set FASM=%~dp0..\..\.tools\fasm
set INCLUDE=%FASM%\INCLUDE
"%FASM%\FASM.EXE" "%~dp0src\tvlauncher.asm" "%~dp0tvlauncher.exe" || exit /b 1
