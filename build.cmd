@echo off
rem Needs a 32-bit MinGW gcc on PATH, e.g. w64devkit x86.
cd /d "%~dp0"
if not exist build mkdir build
gcc -m32 -O2 -msse2 -mstackrealign -Wall -Wextra -shared -static -s -o build\dsound.dll src\main.c src\registry.c src\game.c src\video.c src\panel.c src\intro.c src\smooth.c src\text.c src\hint.c src\dsound.def -Wl,--enable-stdcall-fixup -ladvapi32 -luser32 -lgdi32 -lwinmm
