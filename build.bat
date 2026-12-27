@echo off
rem Needs gcc (MSYS2 ucrt64 or any MinGW-w64). Put the train away before building.
cd /d "%~dp0"
gcc train.c -o cozy-train.exe -O2 -s -static -mwindows -Wall -Wextra -lws2_32 || exit /b 1
gcc with-train.c -o with-train.exe -O2 -s -static -Wall -Wextra || exit /b 1
echo Built cozy-train.exe and with-train.exe
