#ifndef AC3DS_DSOUND_MIX_H
#define AC3DS_DSOUND_MIX_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bounded software PCM mixer skeleton for New 3DS NDSP output.
 * Mirrors the DirectSound 8 design note in docs/REUSE_ANALYSIS.md §3.4:
 * advances play cursors even when muted so audio-paced engine code stays in sync. */

#define AC3DS_AUDIO_MAX_VOICES 16

typedef struct ac3ds_voice {
    bool active;
    bool playing;
    bool looping;
    const int16_t *pcm;   /* mono 16-bit PCM samples */
    size_t sample_count;
    size_t cursor;
    uint16_t gain_l;      /* Q8 fixed-point: 256 = 1.0 */
    uint16_t gain_r;      /* Q8 fixed-point: 256 = 1.0 */
} ac3ds_voice_t;

typedef struct ac3ds_mixer {
    ac3ds_voice_t voices[AC3DS_AUDIO_MAX_VOICES];
    bool muted;
    uint64_t frames_mixed;
} ac3ds_mixer_t;

void ac3ds_mixer_init(ac3ds_mixer_t *m);

/* Allocates a voice slot. Returns slot index [0..MAX-1] or -1 if full. */
int ac3ds_mixer_alloc_voice(ac3ds_mixer_t *m,
                            const int16_t *pcm,
                            size_t sample_count,
                            bool looping,
                            uint16_t gain_l,
                            uint16_t gain_r);

void ac3ds_mixer_release_voice(ac3ds_mixer_t *m, int slot);

/* Mixes `frames` stereo interleaved int16 frames into `out_lr` (length = frames * 2).
 * Always advances active voice cursors even when m->muted is true. */
void ac3ds_mixer_render_stereo(ac3ds_mixer_t *m, int16_t *out_lr, size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_DSOUND_MIX_H */
