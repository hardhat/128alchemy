#!/bin/bash

export SDL2CONFIG=/usr/i686-w64-mingw32/sys-root/mingw/bin/sdl2-config 

i686-w64-mingw32-gcc -o createfont -g createfont.c `$SDL2CONFIG --cflags` `$SDL2CONFIG --libs` -lSDL2_ttf -lSDL2_image

