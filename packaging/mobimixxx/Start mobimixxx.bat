@echo off
rem Keeps settings in this folder, apart from any installed Mixxx or NauticMixxx.
cd /d "%~dp0"
if not exist "settings" mkdir "settings"
start "" "%~dp0mixxx.exe" --settings-path "%~dp0settings" --controller-debug
