#include "bench_suite.h"
#include "sha256.h"

#include <string.h>

uint32_t ac3ds_bench_int_alu(uint32_t iterations) {
    uint32_t x = 0x13579bdfu;
    uint32_t y = 0x2468ace0u;
    for (uint32_t i = 0; i < iterations; i++) {
        x = (x << 5) | (x >> 27);
        x ^= y + 0x9e3779b9u + i;
        y = y * 1664525u + 1013904223u;
    }
    return x ^ y;
}

float ac3ds_bench_scalar_f32(uint32_t iterations) {
    float a = 1.0f;
    float b = 0.5f;
    for (uint32_t i = 1; i <= iterations; i++) {
        float t = (float)(i & 0xFFu) * 0.001953125f;
        a = a * 0.99999f + t;
        b = b + a * 0.0001220703125f;
    }
    return a + b;
}

double ac3ds_bench_scalar_f64(uint32_t iterations) {
    double a = 1.0;
    double b = 0.5;
    for (uint32_t i = 1; i <= iterations; i++) {
        double t = (double)(i & 0xFFu) * 0.001953125;
        a = a * 0.999999 + t;
        b = b + a * 0.0001220703125;
    }
    return a + b;
}

uint32_t ac3ds_bench_sha256_128k(uint8_t *scratch, uint32_t scratch_size, uint32_t passes) {
    if (scratch == NULL || scratch_size == 0) {
        return 0;
    }
    for (uint32_t i = 0; i < scratch_size; i++) {
        scratch[i] = (uint8_t)((i * 31u + 17u) & 0xFFu);
    }

    ac3ds_sha256_ctx_t ctx;
    ac3ds_sha256_init(&ctx);
    for (uint32_t p = 0; p < passes; p++) {
        ac3ds_sha256_update(&ctx, scratch, scratch_size);
    }
    uint8_t digest[AC3DS_SHA256_DIGEST_SIZE];
    ac3ds_sha256_final(&ctx, digest);

    return ((uint32_t)digest[0] << 24) |
           ((uint32_t)digest[1] << 16) |
           ((uint32_t)digest[2] << 8)  |
           ((uint32_t)digest[3]);
}
