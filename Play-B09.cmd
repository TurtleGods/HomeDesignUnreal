@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-B09.ps1" %*
if errorlevel 1 pause
