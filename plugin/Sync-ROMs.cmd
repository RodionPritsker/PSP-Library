@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -File "%~dp0Sync-ROMs.ps1" -NoPause
if errorlevel 1 echo Sync failed. Check the message above.
pause
