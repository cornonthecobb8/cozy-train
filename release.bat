@echo off
rem Packs the files people need into dist\cozy-train.zip. Run build.bat first.
cd /d "%~dp0"
if not exist cozy-train.exe exit /b 1
if not exist dist mkdir dist
powershell -NoProfile -Command "Compress-Archive -Force -DestinationPath dist\cozy-train.zip -Path cozy-train.exe,with-train.exe,station.html,stories.txt,connect.ps1,LICENSE,README.md,'Start train.bat','Stop train.bat','Connect agents.bat','Disconnect agents.bat'"
