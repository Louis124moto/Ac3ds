#include "diag_format.h"

#include <stdio.h>

static const double AC3DS_EMA_ALPHA = 0.1;

size_t ac3ds_format_bytes(uint64_t bytes, char *out, size_t out_size) {
    if (out == NULL || out_size == 0) {
        return 0;
    }

    static const char *const units[] = {"B", "KiB", "MiB", "GiB", "TiB"};
    const size_t unit_count = sizeof(units) / sizeof(units[0]);

    double value = (double)bytes;
    size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < unit_count) {
        value /= 1024.0;
        unit++;
    }

    int n;
    if (unit == 0) {
        n = snprintf(out, out_size, "%llu %s", (unsigned long long)bytes, units[unit]);
    } else {
        n = snprintf(out, out_size, "%.2f %s", value, units[unit]);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    if ((size_t)n >= out_size) {
        return out_size - 1;
    }
    return (size_t)n;
}

void ac3ds_frame_stats_init(ac3ds_frame_stats_t *stats) {
    if (stats == NULL) {
        return;
    }
    stats->frames = 0;
    stats->last_ms = 0.0;
    stats->ema_ms = 0.0;
    stats->min_ms = 0.0;
    stats->max_ms = 0.0;
}

void ac3ds_frame_stats_record(ac3ds_frame_stats_t *stats, double frame_ms) {
    if (stats == NULL || frame_ms < 0.0) {
        return;
    }
    stats->last_ms = frame_ms;
    if (stats->frames == 0) {
        stats->ema_ms = frame_ms;
        stats->min_ms = frame_ms;
        stats->max_ms = frame_ms;
    } else {
        stats->ema_ms = (AC3DS_EMA_ALPHA * frame_ms) + ((1.0 - AC3DS_EMA_ALPHA) * stats->ema_ms);
        if (frame_ms < stats->min_ms) {
            stats->min_ms = frame_ms;
        }
        if (frame_ms > stats->max_ms) {
            stats->max_ms = frame_ms;
        }
    }
    stats->frames++;
}

double ac3ds_frame_stats_fps(const ac3ds_frame_stats_t *stats) {
    if (stats == NULL || stats->frames == 0 || stats->ema_ms <= 0.0) {
        return 0.0;
    }
    return 1000.0 / stats->ema_ms;
}

unsigned ac3ds_percent_used(uint64_t used, uint64_t total) {
    if (total == 0) {
        return 0;
    }
    if (used >= total) {
        return 100;
    }
    return (unsigned)((used * 100ULL) / total);
}
