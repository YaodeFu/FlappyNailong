@echo off
chcp 65001 >nul
rem 需要 MinGW-w64（64 位）并已加入 PATH。在 src 目录里双击本脚本即可。
set CC=gcc
set WINDRES=windres

if exist flappy.exe del flappy.exe
if exist res.o del res.o

%WINDRES% resource.rc -O coff -o res.o
if errorlevel 1 goto fail

%CC% -std=c99 -O2 -mwindows -o flappy.exe main.c game.c rogue.c enemy.c danmaku.c vfx.c sfx.c render.c canvas.c assets.c record.c font_tbl.c zh_font.c res.o -lgdi32 -lwinmm -lwininet -lm
if errorlevel 1 goto fail

echo.
echo 编译成功：flappy.exe
pause
exit /b 0

:fail
echo.
echo 编译失败，请检查是否装了 MinGW-w64 并把 bin 目录加进 PATH。
pause
exit /b 1
