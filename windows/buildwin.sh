#!/bin/bash
set -e
export ZIG_GLOBAL_CACHE_DIR="$PWD/../../zig-cache"
"${ZIG:-zig}" c++ -target x86_64-windows-gnu -O3 -fno-exceptions -fno-rtti -nostdlib++ -s -municode -Wl,--subsystem,windows -Wall win.cpp -lws2_32 -lbcrypt -lmfplat -lole32 -lshell32 -luser32 -lgdi32 -lstrmiids -ld3d11 -ldxgi -ldcomp -ldxguid -liphlpapi -o ScreenLinkAuto.exe
