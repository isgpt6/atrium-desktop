@echo off
echo ============================================================
echo  Installing VS BuildTools (MSVC + CMake + Windows SDK)
echo  Takes 15-30 minutes. Keep this window open.
echo ============================================================
echo.
"C:\Users\13086\.gemini\antigravity\brain\5d830a79-c082-47c7-87e6-48737519d9b6\scratch\atrium-desktop\.tools\vs_BuildTools.exe" --quiet --wait --norestart --nocache --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --add Microsoft.VisualStudio.Component.Windows11SDK.26100
set RC=%ERRORLEVEL%
echo.
echo ============================================================
echo  Installer finished. Exit code: %RC%
echo ============================================================
if "%RC%"=="0" (echo [OK] Installation succeeded) else (echo [FAIL] Exit code %RC% - screenshot this)
echo.
pause
