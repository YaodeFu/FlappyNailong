#!/bin/sh
# Linux / macOS 交叉编译（需要 mingw-w64 与 windres）
set -e
x86_64-w64-mingw32-windres resource.rc -O coff -o res.o
x86_64-w64-mingw32-gcc -std=c99 -Wall -Wextra -Wshadow -Wconversion -O2 -mwindows \
    -o flappy.exe main.c game.c rogue.c enemy.c danmaku.c vfx.c sfx.c render.c canvas.c assets.c record.c font_tbl.c zh_font.c res.o -lgdi32 -lwinmm -lwininet -lm
echo "编译成功：flappy.exe"
