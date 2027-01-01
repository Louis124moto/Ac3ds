# Porting notes

## What exists

A native New 3DS application (ARMv6K, libctru + citro3d) that reads the user's own AC1 `.forge`
archives from `sdmc:/3ds/ac3ds/`, checks them, and draws the static meshes of a map cell with their
diffuse textures, with a free camera or a first-person walking mode that collides with the cell's
collision shapes. **It is not the game**: no character model, animation, free-running, AI, audio, video or
missions.

In the viewer, START switches between free camera and walking: circle pad to walk or jog, R to run,
R+ZR to sprint, B to jump or climb the ledge in front (hold B in the air to catch one), START to leave.

Each run writes `sdmc:/3ds/ac3ds/report.txt`: what was loaded, every kind of failure with its count,
memory and worst frame times. Send that file when reporting a problem.

| Part | Code | Tested |
|---|---|---|
| `.forge` v25 index, chunked LZO1X containers, checksums | `core/ac_forge.c`, `core/ac_util.c` | synthetic archive; LZO1X against liblzo2 |
| Static mesh, TextureMap (BC1/BC3 → RGB565/RGBA4), material chain, entity placement, LOD | `core/ac_assets.c` | synthetic archive only |
| Skinned meshes (drawn in bind pose) and meshes over 65535 vertices (cut into u16 batches) | `core/ac_assets.c` | synthetic archive and units; emulator |
| Collision shapes (mesh, box, hull, capsule, list), grid, walking character | `core/ac_collide.c` | unit worlds and synthetic archive; emulator walk |
| Objects stored in other entries of the same archive, found by id (index of every table of contents, built on first need) | `core/ac_forge.c` | synthetic two-entry archive; emulator |
| Browser, verification, viewer | `3ds/source/` | Azahar emulator (software renderer) |

**Never tested: real game data, real hardware, CIA installation.** The format layouts come from the
MIT reference `Banned445/AC1-Movement-Rewritten`; the synthetic fixture is written by this project
from the same understanding, so it cannot reveal a misreading of the real format.

## Walking: what is faithful and what is not

Taken from the reference: capsule size (0.4 m x 1.8 m), 0.37 m step, 0.58 m ground snap, 53 degree
slope limit, walk/jog/run/sprint speeds, gravity 9.8 m/s², the collision layers the player touches and
inactive components having no collision, the 3 m reach of the standing jump and the 0.5 m the pull-up ends inside a ledge. **Not** the game's: the solver (a few spheres pushed out of
triangles instead of Havok's character proxy), instant acceleration, a plain 1 m hop instead of targeted jumps, and ledges found from the collision
shapes rather than the game's guidance edges (no hanging, shimmying or wall climbing).

## Decision: native reimplementation, not static recompilation

The reference recompilers target 64-bit hosts. Their own published figures (see
[REUSE_ANALYSIS.md](REUSE_ANALYSIS.md), not re-measured here) give AC1 about 151,000 functions and
75.5 MB of ARM64 code. A New 3DS has 256 MB of RAM, of which an application gets at most about 124 MB.
ARM32 code size has not been measured, but code of that order would leave too little for game data,
and the engine also expects SSE, Direct3D 9 and a desktop memory layout. So Ac3ds loads the original
data and reimplements systems natively.

## Reuse

Only `Banned445/AC1-Movement-Rewritten` (MIT) code is ported into `core/`
(see [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md)). Unlicensed and GPL references were not copied.

## Build

With devkitPro (`3ds-dev` group) and host `gcc` + `liblzo2-dev`:

    make          # build/out/ac3ds.3dsx
    make cia      # also needs makerom and bannertool
    make test     # host tests under ASan/UBSan, ARM11 tests under qemu-arm when available
    AZAHAR_CORE=... LIBRETRO_INC=... tests/emu/run.sh

`forgetool` (built by `make test`) checks your archives on a PC:

    build/forgetool verify DataPC_Masyaf.forge
    build/forgetool scenes DataPC_Masyaf.forge

## Toolchain used for the first build

devkitPro's package server was unreachable, so devkitARM was built from source: GCC 16.1.0 +
`devkitPro/buildscripts` patch, `devkitPro/newlib` (branch devkitPro), system binutils 2.42 instead of
devkitPro's 2.46, libctru `b6a1487`, citro3d `9f21cf7`. With a stage-1 GCC built before newlib,
`include/limits.h` had to be regenerated (`limitx.h + glimits.h + limity.h`).

The ELF carries an ARMv7 attribute merged from one libgcc member (`_sync_dmb.o`) whose code is removed
by `--gc-sections`; the disassembly contains no ARMv7-only instruction.

## Emulator evidence

![synthetic scene](img/synthetic-scene-emulator.png)

Menus, SD card listing and reading, rejection of a truncated archive, verification, scene loading,
camera controls, walking (start on open ground, 3.54 m/s jog, falling off a ledge) and a 1,501-object
scene with 18,012 collision triangles pass. Emulator timings say nothing about real hardware.
A one-pixel line of scene colour can appear at the top edge of the top screen in the software
renderer; it is unexplained and needs checking on hardware.
