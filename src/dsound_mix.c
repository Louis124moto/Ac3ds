#include "dsound_mix.h"

#include <string.h>

void ac3ds_mixer_init(ac3ds_mixer_t *m) {
    if (m == NULL) {
        return;
    }
    memset(m, 0, sizeof(*m));
}

int ac3ds_mixer_alloc_voice(ac3ds_mixer_t *m,
                            const int16_t *pcm,
                            size_t sample_count,
                            bool looping,
                            uint16_t gain_l,
                            uint16_t gain_r) {
    if (m == NULL || pcm == NULL || sample_count == 0) {
        return -1;
    }
    for (int i = 0; i < AC3DS_AUDIO_MAX_VOICES; i++) {
        if (!m->voices[i].active) {
            ac3ds_voice_t *v = &m->voices[i];
            v->active = true;
            v->playing = true;
            v->looping = looping;
            v->pcm = pcm;
            v->sample_count = sample_count;
            v->cursor = 0;
            v->gain_l = gain_l;
            v->gain_r = gain_r;
            return i;
        }
    }
    return -1;
}

void ac3ds_mixer_release_voice(ac3ds_mixer_t *m, int slot) {
    if (m == NULL || slot < 0 || slot >= AC3DS_AUDIO_MAX_VOICES) {
        return;
    }
    memset(&m->voices[slot], 0, sizeof(m->voices[slot]));
}

static int16_t clamp_i16(int32_t v) {
    if (v > 32767) {
        return 32767;
    }
    if (v < -32768) {
        return -32768;
    }
    return (int16_t)v;
}

void ac3ds_mixer_render_stereo(ac3ds_mixer_t *m, int16_t *out_lr, size_t frames) {
    if (m == NULL || frames == 0) {
        return;
    }

    if (out_lr != NULL && m->muted) {
        memset(out_lr, 0, frames * 2u * sizeof(int16_t));
    }

    for (size_t f = 0; f < frames; f++) {
        int32_t acc_l = 0;
        int32_t acc_r = 0;

        for (int i = 0; i < AC3DS_AUDIO_MAX_VOICES; i++) {
            ac3ds_voice_t *v = &m->voices[i];
            if (!v->active || !v->playing || v->pcm == NULL || v->sample_count == 0) {
                continue;
            }
            if (v->cursor >= v->sample_count) {
                if (v->looping) {
                    v->cursor = 0;
                } else {
                    v->playing = false;
                    continue;
                }
            }

            int32_t s = (int32_t)v->pcm[v->cursor++];
            if (v->cursor >= v->sample_count) {
                if (v->looping) {
                    v->cursor = 0;
                } else {
                    v->playing = false;
                }
            }

            if (!m->muted && out_lr != NULL) {
                acc_l += (s * (int32_t)v->gain_l) >> 8;
                acc_r += (s * (int32_t)v->gain_r) >> 8;
            }
        }

        if (!m->muted && out_lr != NULL) {
            out_lr[f * 2u] = clamp_i16(acc_l);
            out_lr[f * 2u + 1u] = clamp_i16(acc_r);
        }
    }

    m->frames_mixed += (uint64_t)frames;
}
