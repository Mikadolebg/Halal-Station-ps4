@echo off
rem Builds this copy of Halal Station through WSL (the build needs Linux).
rem Documentation: docs\building.md.
rem
rem   build.bat                  the package, in out\
rem   build.bat test             host tests
rem   build.bat render [NAME]    screens drawn on this computer, in out\renders\
rem
rem WSL distribution: Debian, or the one named in HALAL_WSL_DISTRO.

setlocal
if not defined HALAL_WSL_DISTRO set "HALAL_WSL_DISTRO=Debian"

rem Linux path of this folder ("." avoids a trailing backslash escaping the
rem closing quote).
set "BUILD_WSL="
for /f "usebackq delims=" %%P in (`wsl.exe -d %HALAL_WSL_DISTRO% -- wslpath -a "%~dp0."`) do set "BUILD_WSL=%%P"
if not defined BUILD_WSL (
    echo [build.bat] WSL distribution "%HALAL_WSL_DISTRO%" is not available.
    pause
    exit /b 1
)

wsl.exe -d %HALAL_WSL_DISTRO% -- bash "%BUILD_WSL%/build.sh" %*
if errorlevel 1 (
    echo.
    echo [build.bat] FAILED
    pause
    exit /b 1
)

echo.
echo [build.bat] OK
pause
endlocal
