#include "../src/diag_format.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_format_bytes(void) {
    char buf[64];

    assert(ac3ds_format_bytes(0, buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "0 B") == 0);

    assert(ac3ds_format_bytes(512, buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "512 B") == 0);

    assert(ac3ds_format_bytes(1024, buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "1.00 KiB") == 0);

    assert(ac3ds_format_bytes(5ULL * 1024ULL * 1024ULL, buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "5.00 MiB") == 0);

    assert(ac3ds_format_bytes(2ULL * 1024ULL * 1024ULL * 1024ULL, buf, sizeof(buf)) > 0);
    assert(strcmp(buf, "2.00 GiB") == 0);

    assert(ac3ds_format_bytes(100, NULL, sizeof(buf)) == 0);
    assert(ac3ds_format_bytes(100, buf, 0) == 0);
}

static void test_frame_stats(void) {
    ac3ds_frame_stats_t s;
    ac3ds_frame_stats_init(&s);

    assert(s.frames == 0);
    assert(ac3ds_frame_stats_fps(&s) == 0.0);

    ac3ds_frame_stats_record(&s, 16.0);
    assert(s.frames == 1);
    assert(fabs(s.ema_ms - 16.0) < 1e-6);
    assert(fabs(s.min_ms - 16.0) < 1e-6);
    assert(fabs(s.max_ms - 16.0) < 1e-6);
    assert(fabs(ac3ds_frame_stats_fps(&s) - 62.5) < 1e-3);

    ac3ds_frame_stats_record(&s, 26.0);
    assert(s.frames == 2);
    assert(fabs(s.ema_ms - 17.0) < 1e-6);
    assert(fabs(s.min_ms - 16.0) < 1e-6);
    assert(fabs(s.max_ms - 26.0) < 1e-6);

    /* Negative sample must be ignored */
    ac3ds_frame_stats_record(&s, -5.0);
    assert(s.frames == 2);
}

static void test_percent_used(void) {
    assert(ac3ds_percent_used(0, 0) == 0);
    assert(ac3ds_percent_used(50, 0) == 0);
    assert(ac3ds_percent_used(0, 100) == 0);
    assert(ac3ds_percent_used(50, 100) == 50);
    assert(ac3ds_percent_used(120, 100) == 100);
}

int main(void) {
    test_format_bytes();
    test_frame_stats();
    test_percent_used();
    printf("test_diag_format: ALL PASSED\n");
    return 0;
}
