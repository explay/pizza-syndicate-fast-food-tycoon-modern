@echo off
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0make-polish.ps1" %*
pause
