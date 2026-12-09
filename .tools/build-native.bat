@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
if errorlevel 1 (
    echo VCVARS_FAILED
    exit /b 1
)
set "PATH=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "PATH=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;%PATH%"
set "WindowsSdkDir=C:\Program Files (x86)\Windows Kits\10\"
set "WindowsSDKVersion=10.0.26100.0\"
set "INCLUDE=C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\shared;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\ucrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\cppwinrt;%INCLUDE%"
set "LIB=C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\ucrt\x64;%LIB%"
set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
cd /d "C:\Users\13086\.gemini\antigravity\brain\5d830a79-c082-47c7-87e6-48737519d9b6\scratch\atrium-desktop\native"
if exist "build\win-x64\CMakeCache.txt" (
    echo CLEANING_OLD_CACHE
    rmdir /s /q "build\win-x64"
)
rem Default: release-quality build (ATRIUM_DEVELOPMENT=OFF) so the app registers
rem itself in Installed apps, creates the Start menu shortcut and syncs startup.
rem Pass "dev" as the first argument to build a development binary instead.
set "DEVFLAG=OFF"
if /i "%~1"=="dev" set "DEVFLAG=ON"
echo === CONFIGURE (ATRIUM_DEVELOPMENT=%DEVFLAG%) ===
"%CMAKE%" --preset win-x64-ninja "-DATRIUM_DEVELOPMENT=%DEVFLAG%"
if errorlevel 1 (
    echo CONFIGURE_FAILED
    exit /b 1
)
echo === BUILD ===
"%CMAKE%" --build build\win-x64
if errorlevel 1 (
    echo BUILD_FAILED
    exit /b 1
)
echo BUILD_OK
