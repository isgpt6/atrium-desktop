@echo off
setlocal
call "C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Auxiliary/Build/vcvars64.bat" >nul 2>&1
set "PATH=C:/Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "PATH=C:/Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64;%PATH%"
set "WindowsSdkDir=C:/Program Files (x86)\Windows Kits\10\"
set "WindowsSDKVersion=10.0.26100.0\"
set "INCLUDE=C:/Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um;C:/Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\shared;C:/Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\ucrt;C:/Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\winrt;C:/Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\cppwinrt;%INCLUDE%"
set "LIB=C:/Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\um\x64;C:/Program Files (x86)\Windows Kits\10\Lib\10.0.26100.0\ucrt\x64;%LIB%"
set "CMAKE=C:/Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
cd /d "%~dp0..\native"
"%CMAKE%" --build build\win-x64 --target atrium_core --parallel 2
if errorlevel 1 ( echo BUILD_FAILED & exit /b 1 )
echo BUILD_OK
