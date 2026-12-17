# Local native build: sets the MSVC x64 + Windows SDK toolchain by hand (all
# paths are known from build-native.bat), then configures and builds the Ninja
# preset. Avoids shelling out to cmd.exe / vcvars64.bat entirely.
$ErrorActionPreference = "Stop"

$bt = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
$msvc = "$bt\VC\Tools\MSVC\14.44.35207"
$sdk  = "C:\Program Files (x86)\Windows Kits\10"
$sdkVer = "10.0.26100.0"

# PATH
$env:PATH = "$msvc\bin\Hostx64\x64;$bt\VC\Tools\MSVC\14.44.35207\bin\Hostx64\x64;$bt\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$sdk\bin\$sdkVer\x64;$sdk\bin\x64;$env:PATH"

# INCLUDE
$env:INCLUDE = "$msvc\include;$sdk\Include\$sdkVer\ucrt;$sdk\Include\$sdkVer\um;$sdk\Include\$sdkVer\shared;$sdk\Include\$sdkVer\winrt;$sdk\Include\$sdkVer\cppwinrt"

# LIB
$env:LIB = "$msvc\lib\x64;$sdk\Lib\$sdkVer\ucrt\x64;$sdk\Lib\$sdkVer\um\x64"

$env:WindowsSdkDir = "$sdk\"
$env:WindowsSDKVersion = "$sdkVer\"

$cmake = "$bt\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
$native = Join-Path $PSScriptRoot "..\native"
Set-Location $native

$devFlag = if ($args -contains 'dev') { 'ON' } else { 'OFF' }
Write-Host "=== CONFIGURE (ATRIUM_DEVELOPMENT=$devFlag) ==="
& $cmake --preset win-x64-ninja "-DATRIUM_DEVELOPMENT=$devFlag"
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

Write-Host "=== BUILD ==="
& $cmake --build build\win-x64
if ($LASTEXITCODE -ne 0) { throw "native build failed" }

Write-Host "BUILD_OK"
