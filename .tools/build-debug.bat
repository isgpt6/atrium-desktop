@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set "PATH=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "PATH=C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;%PATH%"
set "WindowsSdkDir=C:\Program Files (x86)\Windows Kits\10\"
set "WindowsSDKVersion=10.0.26100.0\"
set "INCLUDE=C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\shared;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\ucrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt;C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\cppwinrt;%INCLUDE%"
set "LIB=C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64;C:\Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\ucrt\x64;%LIB%"
set "CMAKE=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
set "CTEST=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe"
set "ROOT=C:\Users\13086\.gemini\antigravity\brain\5d830a79-c082-47c7-87e6-48737519d9b6\scratch\atrium-desktop"
set "GTEST=C:/Users/13086/.gemini/antigravity/brain/5d830a79-c082-47c7-87e6-48737519d9b6/scratch/atrium-desktop/native/build/gtest-cache/v1.18.0.zip"
cd /d "%ROOT%\native"

echo === CONFIGURE DEBUG ===
"%CMAKE%" --preset win-x64-ninja -B build\win-x64-debug -DCMAKE_BUILD_TYPE=Debug -DATRIUM_BUILD_TESTS=ON -DATRIUM_GTEST_URL="%GTEST%"
if errorlevel 1 (
    echo CONFIGURE_FAILED
    exit /b 1
)

echo === BUILD DEBUG ===
"%CMAKE%" --build build\win-x64-debug
if errorlevel 1 (
    echo BUILD_FAILED
    exit /b 1
)

echo === CTEST DEBUG ===
"%CTEST%" --test-dir build\win-x64-debug -j 4 --output-on-failure --timeout 60
if errorlevel 1 (
    echo TESTS_FAILED
    exit /b 1
)
echo DEBUG_TESTS_OK
