#ifndef AC3DS_DIAG_FORMAT_H
#define AC3DS_DIAG_FORMAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ac3ds_frame_stats {
    uint64_t frames;
    double last_ms;
    double ema_ms;
    double min_ms;
    double max_ms;
} ac3ds_frame_stats_t;

/* Formats a byte count into a human-readable string (B, KiB, MiB, GiB).
 * Returns the number of characters written (excluding NUL), or 0 on invalid input. */
size_t ac3ds_format_bytes(uint64_t bytes, char *out, size_t out_size);

/* Initializes frame timing statistics. */
void ac3ds_frame_stats_init(ac3ds_frame_stats_t *stats);

/* Records one frame duration in milliseconds and updates rolling EMA/min/max. */
void ac3ds_frame_stats_record(ac3ds_frame_stats_t *stats, double frame_ms);

/* Returns approximate FPS from the EMA frame time, or 0.0 if no frames recorded. */
double ac3ds_frame_stats_fps(const ac3ds_frame_stats_t *stats);

/* Computes integer percentage used (0..100). Returns 0 if total == 0. */
unsigned ac3ds_percent_used(uint64_t used, uint64_t total);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_DIAG_FORMAT_H */
