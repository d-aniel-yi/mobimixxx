@echo off
rem Settings live in the user profile, so they survive a new version of this
rem folder and stay apart from any installed Mixxx or NauticMixxx.
setlocal
cd /d "%~dp0"
set "MOBI_SETTINGS=%LOCALAPPDATA%\mobimixxx"
if not exist "%MOBI_SETTINGS%" mkdir "%MOBI_SETTINGS%"
if not exist "%MOBI_SETTINGS%\mixxx.cfg" copy "%~dp0mobimixxx-defaults.cfg" "%MOBI_SETTINGS%\mixxx.cfg" >nul
start "" "%~dp0mixxx.exe" --settings-path "%MOBI_SETTINGS%"
