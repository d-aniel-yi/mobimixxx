@echo off
rem Opens mobimixxx when you sign in to Windows. Run the "off" file to undo it.
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut([Environment]::GetFolderPath('Startup')+'\mobimixxx.lnk'); $s.TargetPath='%~dp0Start mobimixxx.bat'; $s.WorkingDirectory='%~dp0'; $s.WindowStyle=7; $s.Save()"
if errorlevel 1 (echo Something went wrong.) else (echo mobimixxx will open when you sign in.)
pause
