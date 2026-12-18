@echo off
rem Installs the latest version. UTILITY, CHECK FOR UPDATE does the same.
cd /d "%TEMP%" & start "mobimixxx" powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0update-mobimixxx.ps1" & exit /b
