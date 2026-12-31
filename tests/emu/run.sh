#!/bin/sh
# Emulator smoke tests. AZAHAR_CORE=path/to/azahar_libretro.so LIBRETRO_INC=dir-with-libretro.h
set -e
cd "$(dirname "$0")/../.."
: "${AZAHAR_CORE:?}" "${LIBRETRO_INC:?}"
gcc -O2 -Wall -I"$LIBRETRO_INC" tests/emu/harness.c -o build/harness -Wl,--no-as-needed -latomic -ldl
rm -rf build/emu
mkdir -p build/emu/Azahar/sdmc/3ds/ac3ds
for s in smoke sdcard; do
    if [ $s = sdcard ]; then
        build/make_fixture build/emu/Azahar/sdmc/3ds/ac3ds/large.forge 1500
        head -c 300 build/romfs/demo.forge > build/emu/Azahar/sdmc/3ds/ac3ds/truncated.forge
    fi
    build/harness "$AZAHAR_CORE" build/out/ac3ds.3dsx tests/emu/$s.txt "$PWD/build/emu" > build/emu/$s.log 2>&1
    grep '^shot' build/emu/$s.log
done
