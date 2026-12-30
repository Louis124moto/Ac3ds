#!/bin/sh
# Host tests (ASan/UBSan) and, when an ARM toolchain and qemu-arm exist, the same tests on an emulated ARM11.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
CF="-std=c11 -D_DEFAULT_SOURCE -g -Wall -Wextra -Werror"
gcc $CF tools/make_fixture.c core/ac_util.c -o build/make_fixture -llzo2 -lm
build/make_fixture build/fixture.forge
gcc $CF -fsanitize=address,undefined -fno-sanitize-recover=all -DHAVE_LZO tests/test_core.c core/*.c -o build/test_core -llzo2 -lm
build/test_core build/fixture.forge
gcc $CF -O2 tools/forgetool.c core/*.c -o build/forgetool -lm
build/forgetool verify build/fixture.forge
build/forgetool scenes build/fixture.forge
# ARMv6K / ARM11 MPCore run (system arm-none-eabi with semihosting; not the 3DS OS)
SYSGCC=/usr/bin/arm-none-eabi-gcc
if [ -x $SYSGCC ] && command -v qemu-arm >/dev/null; then
    $SYSGCC -std=c11 -D_DEFAULT_SOURCE -O2 -Wall -marm -march=armv5te+fp -mfloat-abi=hard --specs=rdimon.specs \
        tests/test_core.c core/*.c -o build/test_core_arm -lm
    qemu-arm -cpu arm11mpcore build/test_core_arm build/fixture.forge
fi
