@echo off
rem Builds the mod and packs it: release.cmd 1.0.0
setlocal
cd /d "%~dp0"
if "%~1"=="" echo Usage: release.cmd VERSION & exit /b 1
call "%~dp0build.cmd" || exit /b 1
set "ZIP=build\pizza-syndicate-fast-food-tycoon-modern-%~1.zip"
powershell -NoProfile -Command "Compress-Archive -Force -DestinationPath '%ZIP%' -Path build\dsound.dll,config\ddraw.ini,config\pizza-modern.ini,README.md,CHANGELOG.md,LICENSE,licenses\COPYING.MinGW-w64-runtime.txt" || exit /b 1
echo %ZIP%
set "ZIP=build\mission-cd-polish-%~1.zip"
powershell -NoProfile -Command "Compress-Archive -Force -DestinationPath '%ZIP%' -Path polish-mission\README.md,polish-mission\make-polish.cmd,polish-mission\make-polish.ps1,polish-mission\texts.txt,LICENSE" || exit /b 1
echo %ZIP%
