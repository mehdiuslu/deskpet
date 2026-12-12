@echo off
setlocal
REM DeskPet derleme.
REM Iki kurulumu da tanir:
REM   1) MSYS2 UCRT64  : pacman -S mingw-w64-ucrt-x86_64-raylib   (C:\msys64)
REM   2) raylib resmi  : C:\raylib (w64devkit ile)
REM raylib exe'ye statik girer. MSYS2 paketi GLFW'yi DLL olarak bekledigi icin
REM o durumda glfw3.dll exe'nin yanina kopyalanir (yalnizca Windows DLL'lerine bagimli).

set "EXTRA="
if exist C:\msys64\ucrt64\lib\libraylib.a (
    set "PATH=C:\msys64\ucrt64\bin;%PATH%"
    set "INC=-IC:\msys64\ucrt64\include"
    set "LIBS=-LC:\msys64\ucrt64\lib -l:libraylib.a -l:libglfw3.dll.a"
    set "EXTRA=C:\msys64\ucrt64\bin\glfw3.dll"
    echo raylib: MSYS2 UCRT64
) else if exist C:\raylib\raylib\src\libraylib.a (
    set "PATH=C:\raylib\w64devkit\bin;%PATH%"
    set "INC=-IC:\raylib\raylib\src"
    set "LIBS=-LC:\raylib\raylib\src -lraylib"
    echo raylib: C:\raylib
) else (
    echo raylib bulunamadi. MSYS2 UCRT64 kabugunda su komutu calistir:
    echo     pacman -S mingw-w64-ucrt-x86_64-raylib
    exit /b 1
)

gcc -O2 -Wall -std=c99 src\main.c src\platform_win.c src\net_win.c src\music.c %INC% %LIBS% ^
    -lopengl32 -lgdi32 -lwinmm -lshell32 -luser32 -lole32 -luuid -ladvapi32 ^
    -lwinhttp -lws2_32 -lcrypt32 -lbcrypt -lwindowscodecs ^
    -static-libgcc -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -mwindows -o DeskPet.exe

if not %errorlevel%==0 (echo Derleme hatasi! & exit /b 1)
if defined EXTRA copy /y "%EXTRA%" . >nul
echo Derlendi: DeskPet.exe
