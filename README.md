# Assassin's Creed II — Native Android Port (Switch ARM64) [Early Alpha / WIP]

An experimental, native ARM64 port of the Nintendo Switch version of **Assassin's Creed II** running directly on Android **without CPU emulation**, built entirely on-device in **Termux** over 6 months of solo development.

> **Status: Early Alpha / Work in Progress — Contributors Welcome!**
> This repository is being published openly so developers and testers with different GPUs (Adreno, PowerVR, newer Mali, etc.) can help improve compatibility, stability, and performance.

---

## Legal Disclaimer

**This repository contains NO copyrighted game files, binaries, assets, shaders, keys, or saves.**
You must own a legal copy of *Assassin's Creed II* (Nintendo Switch) and dump/extract the required files yourself to run this port.

---

## Architecture Overview

- **Native ARM64 Execution:** Directly loads and executes decompressed Switch `ELF64` little-endian binaries (`main.elf`, `sdk.elf`) on Android ARM64 hardware.
- **Custom HLE Layer (`hle.cpp`, `hle_nn_os.cpp`):** Reimplements required Nintendo Switch OS/SDK calls (`nn::os`, `nn::fs`, `nn::mem`, `nn::time`, `nn::oe`, etc.).
- **Custom NVN -> Vulkan Backend (`nvn_vk.cpp`):** Translates Nvidia NVN API calls directly to Vulkan.
- **Custom Maxwell -> SPIR-V Shader Compiler (`maxwell_spv.cpp`):** Translates Nvidia Maxwell SASS shaders at runtime into standard **SPIR-V 1.0**.
- **Texture Decoding:** Decodes `BC1`-`BC5`, `R8`, `RGBA8`, and `RGBA8_SNORM` on CPU to `RGBA8` with Tegra Block-Linear (`GOB`) un-swizzling.
- **Content-Hashed Shader & Pipeline Caching:** Keyed by shader content hash and `VkShaderModule` handles to prevent stale cross-zone shader reuse.
- **Low-Memory (`< 4 GB`) Recycled Pool:** Keeps HLE heap allocations in low 32-bit-compatible address space with a 128 MB capped recycling pool for compatibility with Scimitar's `PointerToArena` table.
- **CPU Core Pinning:** Pins critical rendering/game threads to performance cores (Cortex-A76 on Helio G99).

---

## Tested Hardware

- **Device:** Samsung Galaxy A17
- **SoC:** MediaTek Helio G99 (2x Cortex-A76 @ 2.2 GHz + 6x Cortex-A55 @ 2.0 GHz)
- **GPU:** ARM Mali-G57 MC2 (TBDR)
- **RAM:** 6 GB
- **Toolchain:** Termux on-device (`clang`, `aapt2`, `javac`, `d8`, `zipalign`, `apksigner`)

*Note on other GPUs (Adreno / PowerVR):* Because the renderer targets standard Vulkan + SPIR-V 1.0 with CPU BCn decoding, support on other GPUs should be achievable with compatibility adjustments (e.g., **Vulkan 1.1** support for drivers like PowerVR `IMG BXM-8-256` on Moto G54 that report Vulkan `1.1.170`, device limits/format checks, and driver shader-compiler validation). Logs from other GPUs are very welcome in Issues!

---

## What Works Right Now

- Boots natively with **Bink 2** video playback
- Original **Animus grid menu** at **60 FPS**
- **Abstergo** playable (~30 FPS)
- **Hideout** playable with NPCs restored and clean colors
- **Firenze (Florence)** loads & renders accurately — free roaming, climbing buildings, and swimming in water all work
- Shader compilation achieved `SHCOMP ok=0: 0` across tested scenes
- Zero `TEX-FALLBACK-3D` bindings in recent continuous tests (`run_823`)
- Low-memory recycling pool verified (`300,000+` recycle hits, capped at 128 MB)

---

## Known Issues (Help Wanted)

1. **Multi-GPU Support (Adreno / PowerVR / Vulkan 1.1):** Currently only tested on Mali-G57 MC2. Need Vulkan 1.1 fallback/feature checks, format capability probing, and SPIR-V validation across stricter drivers.
2. **Animus Transition Overlay Persistence (Sequence 1):** In continuous play from Sequence 1, the Animus transition overlay (white screen with diamond '!') can remain rendered on top of the world while Florence is fully active and rendering underneath (entering and exiting the Pause menu or loading a free-roam save clears it).
3. **Firenze Opening Sequence & Random `Signal 11` Crashes:**
   - Transitioning into Firenze from an existing save can drop directly into free-roam without replaying Sequence 1.
   - An intermittent `Signal 11` was observed in Firenze (`main.elf + 0xc5aa9c`, corrupted pointer) after extended roaming/swimming.
   - Audio (Wwise) is currently stubbed.
4. **Minor Visual Artifacts:** Some specific surfaces still render flat white.
5. **Performance (Firenze):** TBDR optimizations (RenderPass merging, async occlusion query readback) are still on the roadmap.
6. **Code Cleanup:** Legacy `dlmalloc` / HLE hooks in `main.cpp` and `hle.cpp` need auditing and cleanup.

---

## Required Game Files (Bring Your Own Dump)

After installing the APK, extract your own legally dumped Switch copy and place the files **in these exact paths** on your device storage:

```text
/sdcard/ac2/
├── main.elf          # Decompressed Switch main NSO converted to ELF64 (Little-Endian)
├── sdk.elf           # Decompressed Switch sdk NSO converted to ELF64 (Little-Endian)
├── romfs/            # Extracted RomFS contents (e.g. romfs/AC2/DataNX*.forge, romfs/AC2/videos/...)
└── save/             # Writable save folder (create empty folder if not present)
```

> **Note:** Make sure the app is granted **All Files Access / Storage Permission** in Android settings so it can read `/sdcard/ac2` and write logs to `/sdcard/Download/ac2_apk_logs/`.

---

## How to Build (Termux on Android)

### 1. Required Packages in Termux
- `clang`, `openjdk-17` (or compatible JDK), `aapt2`, `d8`, `zip`, `zipalign`, `apksigner`, `git`

### 2. Provide `android-34.jar`
Place a copy of Android SDK platform `android-34.jar` at:
```text
~/ac2port_apk/android-34.jar
```
*(This file is excluded from Git.)*

### 3. Build & Sign
```bash
cd ~/ac2port_apk
chmod +x build_apk.sh
./build_apk.sh
```
- `build_apk.sh` automatically generates a local `debug.keystore` if one does not exist.
- Output APK: `/sdcard/Download/AC2_Native.apk`

---

## Reporting Bugs / Submitting Logs

Runtime logs are automatically written to:
```text
/sdcard/Download/ac2_apk_logs/run_XXX.txt
```
When opening a GitHub Issue, please include:
1. Phone model, SoC, GPU, Android version, and Vulkan driver version.
2. What happened (boot / menu / Abstergo / Hideout / Firenze).
3. The relevant tail/crash lines from your latest `run_XXX.txt` (avoid posting any personal data).

---


### Progress Milestone (v0.2-alpha):
- **Florence World Exploration Active**: Ezio can fully explore the rooftops of Florence, swim, climb, and fight with stable rendering and 0 crashes over long sessions (27+ minutes continuous execution).
- **Major Memory Stability Fixes**:
  - Corrected full 8-register ABI forwarding in Scimitar's `thunk_9f123c` (`Reallocate`) eliminating heap memory corruption.
  - Synchronized Scimitar's `thunk_9f11f8` counter with atomic ops.
  - Made `s_low_mem_hint` advancement race-free via atomic CAS loop.
  - Eliminated `Signal 11` memory fault crashes (`0xc5aa9c` and `0x1595afc`).

## License

This project's original source code is released under the **MIT License** — see [LICENSE](LICENSE).
*Assassin's Creed* and related names are trademarks of Ubisoft. This project is an independent, unofficial technical experiment.
