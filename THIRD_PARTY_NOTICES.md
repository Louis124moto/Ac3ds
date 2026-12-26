# AC1-NX third-party notices

This inventory covers the tracked source distribution at `bc8787087c79a6d49263c27efaefac02a341b7ca`. It records upstream terms and does not grant a license to AC1-NX or change any third-party license. Keep the notices, license texts and original file headers with redistributed material. Matching files establish a reproducible source reference, not the date or route by which they were obtained.

## ReXGlue SDK NX and Xenia

[ReXGlue SDK NX at 678f3ff20ef4229b2653410da7e8328973b2f081](https://github.com/nx-mod/rexglue-sdk-nx/tree/678f3ff20ef4229b2653410da7e8328973b2f081) is the base in `patches/sdk-revision.txt`. The preimage Git IDs for existing files in `patches/sdk-current.patch` and `patches/sdk-runtime-2026-12-27.patch` match this tree. These patches include changes to discovery, memory, graphics, dispatch, threading and profiling. They overlap. The SDK sources remain subject to their original notices.

- [Full SDK BSD-3-Clause notice and disclaimer](LICENSES/ReXGlue-SDK-NX.txt) copied from [the pinned LICENSE](https://github.com/nx-mod/rexglue-sdk-nx/blob/678f3ff20ef4229b2653410da7e8328973b2f081/LICENSE). It credits Tom Clay and identifies portions derived from Ben Vanik and Xenia project contributors.
- Preserve the following additional file notices from that SDK. Its headers also identify Tom Clay's ReXGlue adaptations.

| SDK files | Original notice |
| --- | --- |
| `src/system/kernel_state.cpp` | Copyright 2020 Ben Vanik. All rights reserved. |
| `src/system/xobject.cpp`, `src/system/xthread.cpp`, `src/kernel/xboxkrnl/xboxkrnl_rtl.cpp` | Copyright 2022 Ben Vanik. All rights reserved. |

[Full Xenia BSD-3-Clause notice and disclaimer](LICENSES/Xenia.txt) copied from [xenia-project/xenia at 95a5c3ee250f80c3b9d139658649d9ffb6db3eec](https://github.com/xenia-project/xenia/blob/95a5c3ee250f80c3b9d139658649d9ffb6db3eec/LICENSE). This is a license reference. The SDK does not establish which historical Xenia commit supplied each adapted file. Retain both sets of notices.

## Xbox360-NX and XenosRecomp

The matching [nx-mod/xbox360-nx source revision](https://github.com/nx-mod/xbox360-nx/tree/5cb6e8ed03eb2a09d038c14edb02761fcf9c3aaa) is `5cb6e8ed03eb2a09d038c14edb02761fcf9c3aaa`. Its [README](https://github.com/nx-mod/xbox360-nx/blob/5cb6e8ed03eb2a09d038c14edb02761fcf9c3aaa/README.md) describes GPL-3.0 for project source, BSD-3-Clause for SDK changes and MIT for shader translator and Mesa changes. The [local GPLv3 text](src/gpu/translator/LICENSE) matches its root LICENSE. The [local MIT notice](thirdparty/xenos-translator/LICENSE.md) matches its shaders/LICENSE.md and [hedge-dev/XenosRecomp at 70a084c2392378818a4da4086e8e3420b4c3ea8d](https://github.com/hedge-dev/XenosRecomp/blob/70a084c2392378818a4da4086e8e3420b4c3ea8d/LICENSE.md).

**MIT notice for the shader translator**

Copyright (c) 2025 hedge-dev and contributors

Retain the [complete MIT permission notice and disclaimer](thirdparty/xenos-translator/LICENSE.md), including when distributing the wrapped GLSL source.

| Tracked material | Provenance and license boundary |
| --- | --- |
| `thirdparty/xenos-translator/XenosRecomp/` | All 13 tracked files match [shaders/XenosRecomp](https://github.com/nx-mod/xbox360-nx/tree/5cb6e8ed03eb2a09d038c14edb02761fcf9c3aaa/shaders/XenosRecomp) byte for byte. The MIT notice applies to this subtree. The recompiler includes fork changes. Do not identify all files as unchanged hedge-dev originals. |
| `thirdparty/xenos-translator/pch_min.h` | Identical duplicate of the MIT subtree's `XenosRecomp/pch_min.h`. |
| `src/gpu/translator/ac1_prelude_glsl.h` | Embeds all bytes of the MIT subtree's `shader_common.glsl` inside a C++ wrapper. The embedded source retains its MIT notice. |
| `CMakePresets.json` | Exact match to upstream `halo3/CMakePresets.json`. Retain the project GPLv3 notice. |
| `src/gpu/translator/halo3_contenedor.h` and `halo3_traductor_nucleo.h` | Exact matches under [halo3/src](https://github.com/nx-mod/xbox360-nx/tree/5cb6e8ed03eb2a09d038c14edb02761fcf9c3aaa/halo3/src). They implement translator support outside the explicit MIT subtree. Preserve both notices and use the broader GPLv3 distribution conditions unless the scope of the MIT exception is confirmed. |
| `src/gpu/translator/ac1_translator.cpp` and `ac1_translator.h` | The implementation identifies a Halo 3 translator adaptation. AC1-NX recorded the wrapper and interface on 2026-12-26. They differ from the upstream translator pair. No separate MIT grant for this integration was verified. |

The GPL text in the translator directory does not replace the MIT notice. The MIT grant for the shader library does not establish MIT permission for the whole integration.

## FFmpeg

The [SDK submodule declaration](https://github.com/nx-mod/rexglue-sdk-nx/blob/678f3ff20ef4229b2653410da7e8328973b2f081/.gitmodules) and Git link identify [wmarti/FFmpeg at 0604b464c7cb4ebc94940cf1f324a3b26b87717c](https://github.com/wmarti/FFmpeg/tree/0604b464c7cb4ebc94940cf1f324a3b26b87717c). See the [fork's licensing overview](LICENSES/FFmpeg.md) and [LGPL 2.1 text](LICENSES/FFmpeg-LGPL-2.1.txt). The overview describes LGPL-2.1-or-later as the default combination, with exceptions and optional components.

- `patches/ffmpeg-switch.patch` records a Switch header selection in `config.h` on 2026-12-26. The preimage is Git blob `b6a504a887f5c933eddfb68d88c906e9f41de323`. The patch matches the local fork diff byte for byte. The original header has no separate license statement. Preserve the fork's terms for its source context. No independent license for locally added lines is inferred.
- `patches/config_switch_aarch64.h` starts with the exact 16 lines of the [SDK Switch overlay](https://github.com/nx-mod/rexglue-sdk-nx/blob/678f3ff20ef4229b2653410da7e8328973b2f081/switch/overlay/FFmpeg/config_switch_aarch64.h). Preserve the SDK notice for that material. Lines 17–35 require further verification below.
- The included fork header `config_linux_aarch64.h` declares LGPL version 2.1 or later and sets CONFIG_GPL, CONFIG_VERSION3 and CONFIG_NONFREE to zero. The Switch header leaves those settings unchanged. This is source configuration evidence only. Before shipping any linked binary, check the actual object list, external libraries, source availability and applicable relinking requirements against the [FFmpeg guidance](https://ffmpeg.org/legal.html) and license texts.

## Unresolved distribution questions

1. **Switch codec overrides** — `patches/config_switch_aarch64.h:17–35` refers to hexic2-nx and pgr3-nx. The referenced WMA/MP3 additions are absent from the verified SDK overlay. Obtain the exact source revision and terms or evidence of independent authorship before redistributing these additions.
2. **Switch toolchain** — `tools/switch/cmake/switch-devkitA64.cmake` identifies skate3recomp-nx as its basis. It differs from both the Xbox360-NX file at the revision above and [this public predecessor](https://github.com/ChanseyIsTheBest/skate3recomp-nx/blob/56bb525cb26f9c697e337326723f424fa4b294c2/toolchains/switch-devkitA64.cmake). The precise source revision and permission chain remain unverified. Obtain the original grant or permission.
3. **Integration scope** — Confirm the exception boundary for the two Halo headers and the source of the wrapper changes before offering those files separately under MIT. The verified upstream GPLv3 terms provide the conservative basis for the upstream portions. Confirm rights to local contributions before adopting a project license.
4. **Build-only dependencies** — `patches/spirv-cross-revision.txt` identifies [KhronosGroup/SPIRV-Cross at 41c2648c7d1d45b9c97922af2f6ad75e26802c29](https://github.com/KhronosGroup/SPIRV-Cross/tree/41c2648c7d1d45b9c97922af2f6ad75e26802c29). The UAM identifier in `tools/pack_shader_cache.py` is a cache label. Neither dependency's full source is included in this tracked tree. Verify the actual compiler, Mesa portions and applicable per-file notices separately if distributing build tools or binaries.
