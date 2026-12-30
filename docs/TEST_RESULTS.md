# Test Results

This document records **actual measured runs** of Ac3ds builds. Emulator results and physical New Nintendo 3DS results are tracked separately; emulator success does not count as hardware validation.

## Emulator — Azahar (2026-12-31)

- **Build:** `Ac3ds [67326e6]` (`ci-latest` prerelease, `.3dsx`)
- **Platform:** Azahar emulator (New 3DS mode)
- **Result:** Booted cleanly, switched tabs, ran 4-kernel micro-benchmark (`ck D0548BFC`)

| Metric | Measured value | Notes |
|---|---|---|
| Hardware reported | `New 3DS` | `FIRM/KERN: 2.58.0 / 2.58.0` |
| `APP RAM` | `0 B / 96.00 MiB (0%)` | Emulator caveat: `osGetMemRegionFree` reports full region free |
| `SYS RAM` | `3.20 MiB / 100.00 MiB (3%)` | |
| `Linear fr` | `30.46 MiB` | Default 32 MiB linear heap minus framebuffers |
| `VRAM` | `0 B` | Emulator caveat: `vramSpaceFree()` reported `0 B` without explicit citro3d/VRAM init (real New 3DS value still to measure) |
| `SD free` | `8.00 GiB` | Virtual SD card |
| Frame pacing | `59.8 FPS` (390 frames) | `last 16.71 ms`, `ema 16.71 ms`, `min 10.97 ms`, `max 250.71 ms` (max reflects bench execution frame) |
| `INT 500k` | `14.92 ms` | Integer ALU mix |
| `F32 250k` | `10.32 ms` | Scalar VFP single-precision |
| `F64 250k` | `14.98 ms` | Scalar VFP double-precision (~1.45× `F32` on Azahar) |
| `SHA256 1M` | `199.75 ms` (`5.01 MiB/s`) | **Engineering takeaway:** full SHA-256 of ~6.5 GiB would take >20 min at this rate; use SHA-256 strictly for canonical exe/critical files and fast size/checksum options for secondary assets |

### UI issues caught during Azahar test
- Bottom-screen help line `"A      - Run bench (DIAG) / Verify (INST)"` exceeded the 40-column bottom-screen console width and wrapped/clipped. Fixed in the follow-up commit to stay strictly ≤ 39 columns per line.

## Physical New Nintendo 3DS / New 3DS XL

- **Status:** Pending user run on real hardware.
- **Metrics to record:** build SHA, model, Luma3DS/firmware version, `APP RAM`, `SYS RAM`, `Linear fr`, `VRAM`, `SD free`, EMA frame ms, `INT 500k`, `F32 250k`, `F64 250k`, `SHA256 1M` (`MiB/s`).
