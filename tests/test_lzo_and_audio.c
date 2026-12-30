#include "../src/dsound_mix.h"
#include "../src/lzo1x.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_lzo1x_literal_and_eos(void) {
    /* First-byte literal opcode: t = 17 + 5 = 22 -> 5 literals "HELLO", then EOS (0x11 0x00 0x00) */
    const uint8_t stream[] = {22, 'H', 'E', 'L', 'L', 'O', 0x11, 0x00, 0x00};
    uint8_t out[32];
    size_t out_len = 0;
    assert(ac3ds_lzo1x_decompress(stream, sizeof(stream), out, sizeof(out), &out_len) == AC3DS_LZO_OK);
    assert(out_len == 5 && memcmp(out, "HELLO", 5) == 0);
}

static void test_lzo1x_m2_match_and_bounds(void) {
    /* 4 literals "ABCD" (17+4=21), then M2 match: len=3 (t=0x40), dist=4 (0x03? -> b0=0x03)
     * For M2: dist = 1 + ((t >> 2) & 7) + (ip_byte << 3)
     * t = (2 << 5) | (3 << 2) | 0 = 0x4C -> match_len = 2+1 = 3, dist = 1+3 = 4
     * Then EOS: 0x11 0x00 0x00 -> decodes to "ABCDABC" */
    const uint8_t stream[] = {21, 'A', 'B', 'C', 'D', 0x4C, 0x00, 0x11, 0x00, 0x00};
    uint8_t out[32];
    size_t out_len = 0;
    assert(ac3ds_lzo1x_decompress(stream, sizeof(stream), out, sizeof(out), &out_len) == AC3DS_LZO_OK);
    assert(out_len == 7 && memcmp(out, "ABCDABC", 7) == 0);

    /* Output buffer too small must return OUTPUT_OVERRUN */
    assert(ac3ds_lzo1x_decompress(stream, sizeof(stream), out, 5, &out_len) == AC3DS_LZO_ERR_OUTPUT_OVERRUN);

    /* Truncated stream must return INPUT_OVERRUN */
    assert(ac3ds_lzo1x_decompress(stream, 6, out, sizeof(out), &out_len) == AC3DS_LZO_ERR_INPUT_OVERRUN);

    /* Lookbehind beyond op=0 must return LOOKBEHIND */
    const uint8_t bad_lb[] = {17 + 1, 'X', 0x4C, 0x00, 0x11, 0x00, 0x00};
    assert(ac3ds_lzo1x_decompress(bad_lb, sizeof(bad_lb), out, sizeof(out), &out_len) == AC3DS_LZO_ERR_LOOKBEHIND);
}

static void test_mixer(void) {
    ac3ds_mixer_t m;
    ac3ds_mixer_init(&m);

    const int16_t wave[4] = {1000, 2000, -1000, -2000};
    int v0 = ac3ds_mixer_alloc_voice(&m, wave, 4, true, 256, 128);
    assert(v0 == 0);

    int16_t out[12];
    ac3ds_mixer_render_stereo(&m, out, 6);
    assert(out[0] == 1000 && out[1] == 500);
    assert(out[2] == 2000 && out[3] == 1000);
    assert(out[4] == -1000 && out[5] == -500);
    assert(out[6] == -2000 && out[7] == -1000);
    /* Looped back to index 0 */
    assert(out[8] == 1000 && out[9] == 500);
    assert(out[10] == 2000 && out[11] == 1000);
    assert(m.frames_mixed == 6);

    /* Muted rendering must silence output WHILE still advancing cursor */
    size_t before = m.voices[v0].cursor;
    m.muted = true;
    ac3ds_mixer_render_stereo(&m, out, 2);
    assert(out[0] == 0 && out[1] == 0 && out[2] == 0 && out[3] == 0);
    assert(m.voices[v0].cursor == (before + 2) % 4);
    assert(m.frames_mixed == 8);

    /* Saturation clamp */
    m.muted = false;
    const int16_t loud[2] = {30000, -30000};
    int v1 = ac3ds_mixer_alloc_voice(&m, loud, 2, false, 256, 256);
    int v2 = ac3ds_mixer_alloc_voice(&m, loud, 2, false, 256, 256);
    assert(v1 > 0 && v2 > 0);
    ac3ds_mixer_release_voice(&m, v0);
    ac3ds_mixer_render_stereo(&m, out, 2);
    assert(out[0] == 32767 && out[1] == 32767);
    assert(out[2] == -32768 && out[3] == -32768);
    assert(!m.voices[v1].playing && !m.voices[v2].playing);
}

int main(void) {
    test_lzo1x_literal_and_eos();
    test_lzo1x_m2_match_and_bounds();
    test_mixer();
    printf("test_lzo_and_audio: ALL PASSED\n");
    return 0;
}
