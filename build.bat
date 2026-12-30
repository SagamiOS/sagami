@echo off
rem SagamiOS build helper for Windows.
rem
rem The SagamiOS build itself needs a Linux toolchain (gcc, GRUB,
rem xorriso, FreeType), so on Windows it runs inside WSL2. This script
rem checks that WSL and the build tools are present, then runs make
rem in the distribution. The ISO is written to build\sagami-os.iso,
rem ready for run.bat or for writing to a USB stick.
rem
rem Usage:
rem   build.bat              Build build\sagami-os.iso (make iso)
rem   build.bat check        Only check WSL and the build tools
rem   build.bat clean        Remove build products (make clean)
rem   build.bat iso BOOT_WIDTH=1280 BOOT_HEIGHT=720
rem                          Extra arguments are passed to make
rem
rem See docs\windows.md for the one-time WSL setup.

setlocal EnableExtensions

set "SCRIPT_NAME=%~nx0"
set "ROOT=%~dp0"
set "TARGET=iso"
set "MAKE_ARGS="
set "RC=0"

if "%~1"=="" goto target_done
if /i "%~1"=="iso" goto arg_iso
if /i "%~1"=="check" goto arg_check
if /i "%~1"=="clean" goto arg_clean
if /i "%~1"=="help" goto usage
if /i "%~1"=="--help" goto usage
if /i "%~1"=="-h" goto usage
if /i "%~1"=="/?" goto usage
rem Anything else is treated as a make argument for the iso target.
goto collect_args

:arg_iso
set "TARGET=iso"
shift
goto collect_args

:arg_check
set "TARGET=check"
shift
goto collect_args

:arg_clean
set "TARGET=clean"
shift
goto collect_args

:collect_args
if "%~1"=="" goto target_done
set "MAKE_ARGS=%MAKE_ARGS% %1"
shift
goto collect_args

:target_done
rem ---- WSL present? -------------------------------------------------
where wsl.exe >nul 2>&1
if errorlevel 1 goto err_no_wsl

wsl.exe -e sh -c "true" >nul 2>&1
if errorlevel 1 goto err_no_distro

rem ---- Translate this folder to a WSL path --------------------------
set "WSLROOT="
for /f "delims=" %%P in ('wsl.exe wslpath -a "%ROOT%." 2^>nul') do set "WSLROOT=%%P"
if defined WSLROOT goto have_root
rem Fallback: wsl.exe starts in the current Windows folder, translated.
cd /d "%ROOT%"
set "WSLROOT=."

:have_root
echo Building SagamiOS in WSL ^(%WSLROOT%^) ...

if /i "%TARGET%"=="check" goto do_check
if /i "%TARGET%"=="clean" goto do_clean

wsl.exe -e bash -lc "cd '%WSLROOT%' && sh scripts/check-build-deps.sh && make iso%MAKE_ARGS%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" goto err_build
if not exist "%ROOT%build\sagami-os.iso" goto err_no_iso_out
echo.
echo Done: %ROOT%build\sagami-os.iso
echo Run it with:  run.bat        ^(or: run.bat uefi^)
echo Write it to a USB stick for a real PC: see docs\windows.md
goto finish

:do_check
wsl.exe -e bash -lc "cd '%WSLROOT%' && sh scripts/check-build-deps.sh"
set "RC=%ERRORLEVEL%"
if "%RC%"=="0" echo All build tools are present. Run build.bat to build the ISO.
goto finish

:do_clean
wsl.exe -e bash -lc "cd '%WSLROOT%' && make clean"
set "RC=%ERRORLEVEL%"
goto finish

rem ---- Errors -------------------------------------------------------
:err_no_wsl
echo ERROR: wsl.exe was not found.
echo.
echo Building SagamiOS on Windows needs WSL2 with Ubuntu. Install it
echo from an administrator PowerShell or Command Prompt:
echo   wsl --install -d Ubuntu
echo then restart Windows if asked, open Ubuntu once to create your
echo Linux user, and run build.bat again.
echo.
echo If you only want to try SagamiOS, you do not need to build it:
echo get a prebuilt sagami-os.iso and start it with run.bat.
echo See docs\windows.md.
set "RC=1"
goto finish

:err_no_distro
echo ERROR: WSL is installed but no Linux distribution answered.
echo.
echo Install Ubuntu and start it once to finish its first-run setup:
echo   wsl --install -d Ubuntu
echo   wsl -l -v
echo then run build.bat again. See docs\windows.md.
set "RC=1"
goto finish

:err_build
echo.
echo ERROR: The build failed inside WSL ^(exit code %RC%^).
echo If the message above lists missing tools, install them in Ubuntu:
echo   sudo apt update
echo   sudo apt install -y build-essential grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86 libfreetype-dev pkg-config
echo then run build.bat again.
goto finish

:err_no_iso_out
echo ERROR: make finished but build\sagami-os.iso was not created.
echo Check the build output above.
set "RC=1"
goto finish

:usage
echo Usage: build.bat [iso^|check^|clean] [extra make args...]
echo.
echo   build.bat              Build build\sagami-os.iso via WSL
echo   build.bat check        Check WSL and the build tools only
echo   build.bat clean        Remove build products
echo   build.bat iso BOOT_WIDTH=1280 BOOT_HEIGHT=720
echo.
echo Full guide: docs\windows.md
set "RC=0"
goto finish

:finish
call :maybe_pause
exit /b %RC%

:maybe_pause
rem Pause only when double-clicked, so the message stays readable.
if defined SAGAMI_NO_PAUSE goto :eof
echo %CMDCMDLINE% | find /i "%SCRIPT_NAME%" >nul
if errorlevel 1 goto :eof
echo.
pause
goto :eof
