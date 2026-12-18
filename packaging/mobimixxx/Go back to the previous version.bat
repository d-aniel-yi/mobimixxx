@echo off
rem Undoes the last update. Run it again to undo that.
cd /d "%TEMP%" & start "mobimixxx" powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0update-mobimixxx.ps1" -GoBack & exit /b
