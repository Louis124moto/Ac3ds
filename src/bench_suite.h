#ifndef AC3DS_BENCH_SUITE_H
#define AC3DS_BENCH_SUITE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Deterministic CPU / FPU / hash micro-kernels used to measure New 3DS feasibility
 * baselines described in docs/REUSE_ANALYSIS.md:
 *   - integer ALU mix (recompiled x86 GPR/flag pressure)
 *   - scalar float VFP (SSE -> scalar VFP fallback cost without NEON)
 *   - scalar double VFP (x87 -> double fallback cost on ARM11)
 *   - streaming SHA-256 throughput (Phase 3 on-device installer cost) */

uint32_t ac3ds_bench_int_alu(uint32_t iterations);
float    ac3ds_bench_scalar_f32(uint32_t iterations);
double   ac3ds_bench_scalar_f64(uint32_t iterations);
uint32_t ac3ds_bench_sha256_128k(uint8_t *scratch, uint32_t scratch_size, uint32_t passes);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_BENCH_SUITE_H */
