@echo off
rem Writes every message from and to the controller to
rem %LOCALAPPDATA%\mobimixxx\mixxx.log, to find out why a button does nothing.
start "" "%~dp0mixxx.exe" --controller-debug --log-level debug
