@echo off
rem SagamiOS launcher for Windows (QEMU).
rem
rem Usage:
rem   run.bat                     Boot build\sagami-os.iso with legacy BIOS
rem   run.bat uefi                Boot with UEFI (OVMF/EDK2) firmware
rem   run.bat bios C:\path\to\sagami-os.iso
rem   run.bat uefi D:\isos\sagami-os.iso -m 2G   (extra args go to QEMU)
rem
rem Environment variables:
rem   QEMU            Full path to qemu-system-x86_64.exe (overrides search)
rem   OVMF_CODE       Full path to the UEFI firmware file (uefi mode)
rem   SAGAMI_MEMORY   Guest memory, default 1G (for example 2G)
rem   SAGAMI_ACCEL    QEMU accelerator, for example whpx (default: TCG)
rem   SAGAMI_NO_PAUSE Set to 1 to never pause before closing
rem
rem See docs\windows.md for how to install QEMU on Windows.

setlocal EnableExtensions

set "SCRIPT_NAME=%~nx0"
set "ROOT=%~dp0"
set "PF86=%ProgramFiles(x86)%"
set "MODE=bios"
set "ISO="
set "EXTRA="
set "RC=0"

:parse
if "%~1"=="" goto parsed
if /i "%~1"=="bios" goto arg_bios
if /i "%~1"=="uefi" goto arg_uefi
if /i "%~1"=="help" goto usage
if /i "%~1"=="--help" goto usage
if /i "%~1"=="-h" goto usage
if /i "%~1"=="/?" goto usage
if not defined ISO goto arg_iso
set "EXTRA=%EXTRA% %1"
shift
goto parse

:arg_bios
set "MODE=bios"
shift
goto parse

:arg_uefi
set "MODE=uefi"
shift
goto parse

:arg_iso
set "ISO=%~1"
shift
goto parse

:parsed
rem ---- Find the ISO -------------------------------------------------
if defined ISO goto iso_given
if exist "%ROOT%build\sagami-os.iso" set "ISO=%ROOT%build\sagami-os.iso"
if not defined ISO if exist "%ROOT%sagami-os.iso" set "ISO=%ROOT%sagami-os.iso"
if not defined ISO if exist "%CD%\sagami-os.iso" set "ISO=%CD%\sagami-os.iso"
if not defined ISO goto err_no_iso

:iso_given
if not exist "%ISO%" goto err_iso_missing

rem ---- Find QEMU ----------------------------------------------------
set "QEMU_EXE="
if defined QEMU goto qemu_from_env
for /f "delims=" %%P in ('where qemu-system-x86_64.exe 2^>nul') do if not defined QEMU_EXE set "QEMU_EXE=%%P"
call :try_qemu "%ProgramFiles%\qemu\qemu-system-x86_64.exe"
call :try_qemu "%PF86%\qemu\qemu-system-x86_64.exe"
call :try_qemu "C:\Program Files\qemu\qemu-system-x86_64.exe"
call :try_qemu "%LOCALAPPDATA%\Programs\qemu\qemu-system-x86_64.exe"
call :try_qemu "C:\msys64\ucrt64\bin\qemu-system-x86_64.exe"
call :try_qemu "C:\msys64\mingw64\bin\qemu-system-x86_64.exe"
call :try_qemu "C:\qemu\qemu-system-x86_64.exe"
call :try_qemu "%ROOT%qemu\qemu-system-x86_64.exe"
if not defined QEMU_EXE goto err_no_qemu
goto qemu_found

:qemu_from_env
if exist "%QEMU%" set "QEMU_EXE=%QEMU%"
if not defined QEMU_EXE goto err_qemu_env

:qemu_found
for %%F in ("%QEMU_EXE%") do set "QEMU_DIR=%%~dpF"

rem ---- UEFI firmware (uefi mode only) -------------------------------
set "FW_ARG="
if /i not "%MODE%"=="uefi" goto launch

set "FW="
set "FW_VARS="
if defined OVMF_CODE goto fw_from_env
call :try_fw "%QEMU_DIR%share\edk2-x86_64-code.fd"
call :try_fw "%QEMU_DIR%edk2-x86_64-code.fd"
call :try_fw "%QEMU_DIR%share\qemu\edk2-x86_64-code.fd"
call :try_fw "%QEMU_DIR%share\OVMF_CODE.fd"
call :try_fw "%QEMU_DIR%share\OVMF\OVMF_CODE.fd"
call :try_fw "%ProgramFiles%\qemu\share\edk2-x86_64-code.fd"
if not defined FW goto err_no_fw
goto fw_found

:fw_from_env
if exist "%OVMF_CODE%" set "FW=%OVMF_CODE%"
if not defined FW goto err_fw_env

:fw_found
call :try_vars "%QEMU_DIR%share\edk2-i386-vars.fd"
call :try_vars "%QEMU_DIR%share\edk2-x86_64-vars.fd"
call :try_vars "%QEMU_DIR%edk2-i386-vars.fd"
call :try_vars "%QEMU_DIR%share\OVMF_VARS.fd"
call :try_vars "%QEMU_DIR%share\OVMF\OVMF_VARS.fd"

if not defined FW_VARS goto fw_bios_fallback
set "VARS_COPY=%TEMP%\sagami-os-ovmf-vars.fd"
if exist "%VARS_COPY%" goto fw_pflash
copy /y "%FW_VARS%" "%VARS_COPY%" >nul 2>&1
if not exist "%VARS_COPY%" goto fw_bios_fallback

:fw_pflash
set FW_ARG=-drive "if=pflash,format=raw,readonly=on,file=%FW%" -drive "if=pflash,format=raw,file=%VARS_COPY%"
goto launch

:fw_bios_fallback
rem No writable variable store template was found. Loading the firmware
rem with -bios still boots, but UEFI variables are not saved.
set FW_ARG=-bios "%FW%"

rem ---- Launch -------------------------------------------------------
:launch
if not defined SAGAMI_MEMORY set "SAGAMI_MEMORY=1G"
set "ACCEL_ARG="
if defined SAGAMI_ACCEL set "ACCEL_ARG=-accel %SAGAMI_ACCEL%"

echo SagamiOS on QEMU for Windows
echo   Mode : %MODE%
echo   ISO  : %ISO%
echo   QEMU : %QEMU_EXE%
if /i "%MODE%"=="uefi" echo   UEFI : %FW%
echo.
echo Close the QEMU window to stop SagamiOS.
echo.

"%QEMU_EXE%" %FW_ARG% %ACCEL_ARG% -machine pc -m %SAGAMI_MEMORY% -rtc base=localtime -boot order=d,menu=on -cdrom "%ISO%" -netdev user,id=net0 -device e1000,netdev=net0 -serial stdio %EXTRA%
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" echo.
if not "%RC%"=="0" echo QEMU exited with error code %RC%.
if not "%RC%"=="0" echo If this mentions acceleration, remove SAGAMI_ACCEL or enable
if not "%RC%"=="0" echo the Windows Hypervisor Platform feature. See docs\windows.md.
goto finish

rem ---- Errors -------------------------------------------------------
:err_no_iso
echo ERROR: sagami-os.iso was not found.
echo.
echo Looked in:
echo   %ROOT%build\sagami-os.iso
echo   %ROOT%sagami-os.iso
echo   %CD%\sagami-os.iso
echo.
echo Either build it first ^(Windows: build.bat, using WSL^), or pass
echo the path of a downloaded ISO:
echo   run.bat bios C:\path\to\sagami-os.iso
echo   run.bat uefi C:\path\to\sagami-os.iso
echo.
echo See docs\windows.md for the full Windows guide.
set "RC=1"
goto finish

:err_iso_missing
echo ERROR: ISO file not found: %ISO%
echo Check the path and try again, for example:
echo   run.bat bios C:\path\to\sagami-os.iso
set "RC=1"
goto finish

:err_no_qemu
echo ERROR: qemu-system-x86_64.exe was not found.
echo.
echo Install QEMU for Windows, for example with winget:
echo   winget install --id SoftwareFreedomConservancy.QEMU -e
echo or download the 64-bit installer linked from
echo   https://www.qemu.org/download/#windows
echo ^(it points to https://qemu.weilnetz.de/w64/^).
echo.
echo The default install folder is C:\Program Files\qemu and this
echo script finds it automatically. If you installed QEMU somewhere
echo else, either add that folder to PATH or set QEMU, for example:
echo   set QEMU=D:\tools\qemu\qemu-system-x86_64.exe
echo   run.bat
echo.
echo See docs\windows.md for details.
set "RC=1"
goto finish

:err_qemu_env
echo ERROR: The QEMU environment variable points to a missing file:
echo   %QEMU%
echo Set it to the full path of qemu-system-x86_64.exe, or clear it
echo with:  set QEMU=
set "RC=1"
goto finish

:err_no_fw
echo ERROR: UEFI firmware was not found next to QEMU.
echo.
echo Looked for edk2-x86_64-code.fd / OVMF_CODE.fd under:
echo   %QEMU_DIR%share\
echo   %QEMU_DIR%
echo.
echo The standard QEMU for Windows installer ships
echo share\edk2-x86_64-code.fd. Reinstall QEMU with the default
echo components, point OVMF_CODE at a firmware file, or use BIOS
echo mode instead, which needs no extra firmware:
echo   run.bat bios
set "RC=1"
goto finish

:err_fw_env
echo ERROR: The OVMF_CODE environment variable points to a missing file:
echo   %OVMF_CODE%
echo Set it to the full path of edk2-x86_64-code.fd or OVMF_CODE.fd,
echo or clear it with:  set OVMF_CODE=
set "RC=1"
goto finish

:usage
echo Usage: run.bat [bios^|uefi] [path-to-iso] [extra QEMU args...]
echo.
echo   run.bat                Boot build\sagami-os.iso (legacy BIOS)
echo   run.bat uefi           Boot with UEFI firmware
echo   run.bat bios D:\sagami-os.iso
echo.
echo Environment: QEMU, OVMF_CODE, SAGAMI_MEMORY, SAGAMI_ACCEL.
echo Full guide: docs\windows.md
set "RC=0"
goto finish

rem ---- Subroutines --------------------------------------------------
:try_qemu
if defined QEMU_EXE goto :eof
if exist "%~1" set "QEMU_EXE=%~1"
goto :eof

:try_fw
if defined FW goto :eof
if exist "%~1" set "FW=%~1"
goto :eof

:try_vars
if defined FW_VARS goto :eof
if exist "%~1" set "FW_VARS=%~1"
goto :eof

:finish
call :maybe_pause
exit /b %RC%

:maybe_pause
rem Pause only when double-clicked, so the message stays readable.
rem From an open terminal the window stays open anyway.
if defined SAGAMI_NO_PAUSE goto :eof
echo %CMDCMDLINE% | find /i "%SCRIPT_NAME%" >nul
if errorlevel 1 goto :eof
echo.
pause
goto :eof
