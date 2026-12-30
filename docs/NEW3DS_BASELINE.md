# New 3DS Technical Baseline

**Status:** Minimal homebrew skeleton created (host-side tests pass locally; `.3dsx` / `.cia` packaging and emulator/hardware tests are **not yet verified on target hardware**).

## Target SDK and toolchain

- **Compiler / linker:** `devkitARM` (`arm-none-eabi-gcc`, `-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -std=c11`)
- **Homebrew library:** `libctru`
- **Packaging tools:**
  - `smdhtool` + `3dsxtool` for `.3dsx` (Homebrew Launcher)
  - `makerom` + `app/ac3ds.rsf` for `.cia` (optional; requires `makerom` on `PATH`)
- **CI container image:** `devkitpro/devkitarm:latest` (see `.github/workflows/ci.yml`)

> Record exact pinned versions of `devkitARM` and `libctru` once the first CI build completes and produces verified artifacts.

## Building

### Host-side unit tests (no 3DS SDK required)

```sh
gcc -Wall -Wextra -Werror -std=c11 -O2 \
  src/diag_format.c tests/test_diag_format.c -lm -o build/test_diag_format
./build/test_diag_format
```

### Nintendo 3DS `.3dsx`

Requires `DEVKITPRO` and `DEVKITARM` configured:

```sh
make
```

Outputs `build/Ac3ds.elf`, `build/Ac3ds.smdh`, and `build/Ac3ds.3dsx`.

### Nintendo 3DS `.cia`

Requires `makerom` on `PATH`:

```sh
make cia
```

Outputs `build/Ac3ds.cia` using `app/ac3ds.rsf` (New 3DS `804MHz` + L2 cache, `SystemModeExt: 124MB`).

## Runtime diagnostics included in `src/main.c`

- **Hardware:** New 3DS vs Old 3DS detection (`APT_CheckNew3DS`), requests N3DS speedup (`osSetSpeedupEnable(true)`), reports FIRM and Kernel versions.
- **Memory:** `MEMREGION_APPLICATION` used/total, `MEMREGION_SYSTEM` used/total, `linearSpaceFree()`.
- **GPU:** `vramSpaceFree()` (dedicated VRAM free bytes).
- **Storage:** `sdmc:/` used/total/free via `statvfs()`.
- **CPU / frame pacing:** per-frame duration using `svcGetSystemTick()` / `CPU_TICKS_PER_MSEC`, rolling EMA/min/max and approximate FPS.
- **Microbenchmark:** pressing `A` runs a deterministic 200k-iteration FP loop and displays elapsed milliseconds.
- **Controls:** `A` run benchmark, `SELECT` force refresh, `START` exit.

## Test procedures

### Emulator smoke test (Azahar / Citra)

1. Download `Ac3ds.3dsx` (or `.cia`) from the CI workflow artifact or build locally.
2. Launch in the emulator with New 3DS mode enabled.
3. Verify the top screen displays hardware info, RAM, VRAM, SD stats, and frame timing without crashing or freezing.
4. Press `A` and verify a non-zero CPU benchmark time is displayed.
5. Press `START` and verify clean exit.
6. Record emulator name, version, OS, and screenshot/log evidence before marking TODO items complete.

### Physical New Nintendo 3DS test

1. Copy `Ac3ds.3dsx` to `sdmc:/3ds/Ac3ds/Ac3ds.3dsx` (or install `Ac3ds.cia` via FBI on CFW).
2. Launch on a real New 3DS / New 3DS XL.
3. Record: hardware model, firmware/Luma3DS version, `APP RAM`, `SYS RAM`, `Linear fr`, `VRAM free`, `SD free`, EMA frame ms, and `200k FP ops` benchmark ms.
4. Verify `START` returns cleanly to the Homebrew Launcher / HOME Menu.
5. Emulator success alone does **not** count as hardware validation.
