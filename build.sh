#!/bin/sh
# Baut build/doom fuer den TomTom. Braucht nur clang (Xcode-Befehlszeilenwerkzeuge) und python3.
set -e
cd "$(dirname "$0")"
mkdir -p build/o
CF="--target=armv4t-none-linux-gnueabi -mcpu=arm920t -marm -mfloat-abi=soft -O2 -ffreestanding -fno-pic -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-builtin -fno-strict-aliasing -fwrapv -fno-common -fsigned-char -nostdlibinc -Isrc/include -Isrc/doom"
for f in src/doom/*.c src/*.c; do
  o=build/o/$(basename "$f" .c).o
  case $f in src/doom/*) W=-w;; *) W="-Wall -Wno-unused-parameter";; esac
  clang $CF $W -c "$f" -o "$o" &
done
wait

python3 tools/link.py build/doom build/o/*.o
mkdir -p tomtom/doom && cp build/doom tomtom/doom/doom
