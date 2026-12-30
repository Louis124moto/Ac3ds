#ifndef AC3DS_INPUT_MAP_H
#define AC3DS_INPUT_MAP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Virtual XInput gamepad bitmask matching Microsoft XINPUT_GAMEPAD_* flags. */
#define AC3DS_XPAD_DPAD_UP        0x0001u
#define AC3DS_XPAD_DPAD_DOWN      0x0002u
#define AC3DS_XPAD_DPAD_LEFT      0x0004u
#define AC3DS_XPAD_DPAD_RIGHT     0x0008u
#define AC3DS_XPAD_START          0x0010u
#define AC3DS_XPAD_BACK           0x0020u
#define AC3DS_XPAD_LEFT_SHOULDER  0x0100u
#define AC3DS_XPAD_RIGHT_SHOULDER 0x0200u
#define AC3DS_XPAD_A              0x1000u
#define AC3DS_XPAD_B              0x2000u
#define AC3DS_XPAD_X              0x4000u
#define AC3DS_XPAD_Y              0x8000u

/* Platform-agnostic New 3DS input bitmask (mirrors libctru KEY_*). */
#define AC3DS_N3DS_A              (1u << 0)
#define AC3DS_N3DS_B              (1u << 1)
#define AC3DS_N3DS_SELECT         (1u << 2)
#define AC3DS_N3DS_START          (1u << 3)
#define AC3DS_N3DS_DRIGHT         (1u << 4)
#define AC3DS_N3DS_DLEFT          (1u << 5)
#define AC3DS_N3DS_DUP            (1u << 6)
#define AC3DS_N3DS_DDOWN          (1u << 7)
#define AC3DS_N3DS_R              (1u << 8)
#define AC3DS_N3DS_L              (1u << 9)
#define AC3DS_N3DS_X              (1u << 10)
#define AC3DS_N3DS_Y              (1u << 11)
#define AC3DS_N3DS_ZL             (1u << 14)
#define AC3DS_N3DS_ZR             (1u << 15)

typedef struct ac3ds_n3ds_input {
    uint32_t keys_held;
    int16_t cpad_x;   /* libctru nominal range: roughly -156..+156 */
    int16_t cpad_y;
    int16_t cstick_x; /* New 3DS C-Stick nominal range: roughly -146..+146 */
    int16_t cstick_y;
} ac3ds_n3ds_input_t;

typedef struct ac3ds_xpad_state {
    uint16_t buttons;
    uint8_t left_trigger;
    uint8_t right_trigger;
    int16_t thumb_lx;
    int16_t thumb_ly;
    int16_t thumb_rx;
    int16_t thumb_ry;
} ac3ds_xpad_state_t;

/* Maps New 3DS buttons, Circle Pad, C-Stick, and ZL/ZR triggers to virtual
 * XInput state matching AC1's documented Xbox 360 controller layout.
 * Note: face buttons map positionally (3DS B->A, A->B, Y->X, X->Y) or by
 * label — positional mapping matches Xbox bottom/right/left/top layout. */
void ac3ds_input_map_to_xpad(const ac3ds_n3ds_input_t *in, ac3ds_xpad_state_t *out);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_INPUT_MAP_H */
