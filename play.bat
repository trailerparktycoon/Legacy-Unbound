@echo off
rem Starts Legacy Unbound (the boot path, docs/boot.md) in a window.
rem Double-click it, or run it from a prompt. Everything is found relative to
rem this file: the game files extracted from your own disc in assets\disc
rem (docs/boot.md, "Build and run"), and gdlboot.exe from the Win32 build in
rem build\w32 (or build\ci-Win32, which tools\ci.py makes). Settings and saves
rem are in your user folder (docs/pc-settings.md). Set GDL_DISC_DIR or
rem GDL_EXE first to use others.
setlocal
set "ROOT=%~dp0"

if not defined GDL_DISC_DIR set "GDL_DISC_DIR=%ROOT%assets\disc"
if not exist "%GDL_DISC_DIR%\default.xbe" (
    echo No game files in "%GDL_DISC_DIR%".
    echo Extract them from your own disc image first:
    echo     python tools\scripts\extract_xiso.py --iso "your disc.iso" --out assets\disc
    goto fail
)

if not defined GDL_EXE (
    if exist "%ROOT%build\w32\boot\gdlboot.exe" (
        set "GDL_EXE=%ROOT%build\w32\boot\gdlboot.exe"
    ) else if exist "%ROOT%build\ci-Win32\boot\gdlboot.exe" (
        set "GDL_EXE=%ROOT%build\ci-Win32\boot\gdlboot.exe"
    )
)
if not defined GDL_EXE (
    echo gdlboot.exe isn't built yet. Build it first (docs/boot.md, "Build and run"^):
    echo     cmake -S . -B build\w32 -G "Visual Studio 17 2022" -A Win32 -DGDL_DATA_DIR=%%CD%%\assets\disc
    echo     cmake --build build\w32 --config RelWithDebInfo --target gdl_boot
    goto fail
)
if not exist "%GDL_EXE%" (
    echo "%GDL_EXE%" doesn't exist.
    goto fail
)

rem A player's run: windowed, real clock, until the window is closed.
set GDL_HEADLESS=
set GDL_FRAMES=
set GDL_FIXED_CLOCK=
set GDL_PAD_SCRIPT=
set GDL_SHOT=
echo Starting %GDL_EXE%
echo Alt+Enter or F11: fullscreen. Close the window to quit.
"%GDL_EXE%"
if errorlevel 1 (
    echo gdlboot.exe stopped with exit code %errorlevel%; its log is above.
    goto fail
)
exit /b 0

:fail
pause
exit /b 1
