@echo off
setlocal
REM Build first: pio run -e mask_emulator
if not defined MSYS2_MINGW_PREFIX set "MSYS2_MINGW_PREFIX=C:\msys64\mingw64"
set "PATH=%MSYS2_MINGW_PREFIX%\bin;%PATH%"
set "SIM_EXE=%~dp0.pio\build\mask_emulator\program.exe"
if not exist "%SIM_EXE%" (
    echo Simulator not found. Build it first: pio run -e mask_emulator
    exit /b 1
)
"%SIM_EXE%"
exit /b %ERRORLEVEL%
