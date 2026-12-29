#!/bin/sh
# Builds dmvi.asi. V is a checkout of github.com/letilav0/VISE. MORE is for extra options.
set -e
I=$V/sdk/include; S=${SHEET:-letter-sheet}
[ -n "$NO_RUST" ] || (cd "$S" && cargo build --release --target x86_64-pc-windows-gnu --target-dir target-win)
x86_64-w64-mingw32-g++-win32 -std=c++20 -O2 -Wall -Wextra -Wno-cast-function-type -shared -static -s $MORE -I"$I" -I"$V/core/include" \
  dmvi.cpp game_input_find.cpp "$S/target-win/x86_64-pc-windows-gnu/release/libletter_sheet.a" \
  -lws2_32 -luserenv -lntdll -lbcrypt -lsynchronization -o dmvi.asi
