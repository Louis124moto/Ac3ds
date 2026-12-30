#include "input_map.h"

#include <stddef.h>

#define CPAD_MAX_RAW    156
#define CSTICK_MAX_RAW  146
#define STICK_DEADZONE  16

static int16_t scale_axis(int16_t raw, int16_t max_raw, int16_t deadzone) {
    int32_t v = (int32_t)raw;
    if (v > -deadzone && v < deadzone) {
        return 0;
    }
    if (v > max_raw) {
        v = max_raw;
    } else if (v < -max_raw) {
        v = -max_raw;
    }
    int32_t abs_v = (v >= 0) ? v : -v;
    int32_t scaled = ((abs_v - deadzone) * 32767) / (max_raw - deadzone);
    if (scaled > 32767) {
        scaled = 32767;
    }
    return (int16_t)((v >= 0) ? scaled : -scaled);
}

void ac3ds_input_map_to_xpad(const ac3ds_n3ds_input_t *in, ac3ds_xpad_state_t *out) {
    if (out == NULL) {
        return;
    }
    out->buttons = 0;
    out->left_trigger = 0;
    out->right_trigger = 0;
    out->thumb_lx = 0;
    out->thumb_ly = 0;
    out->thumb_rx = 0;
    out->thumb_ry = 0;

    if (in == NULL) {
        return;
    }

    uint32_t k = in->keys_held;
    if (k & AC3DS_N3DS_DUP)    out->buttons |= AC3DS_XPAD_DPAD_UP;
    if (k & AC3DS_N3DS_DDOWN)  out->buttons |= AC3DS_XPAD_DPAD_DOWN;
    if (k & AC3DS_N3DS_DLEFT)  out->buttons |= AC3DS_XPAD_DPAD_LEFT;
    if (k & AC3DS_N3DS_DRIGHT) out->buttons |= AC3DS_XPAD_DPAD_RIGHT;
    if (k & AC3DS_N3DS_START)  out->buttons |= AC3DS_XPAD_START;
    if (k & AC3DS_N3DS_SELECT) out->buttons |= AC3DS_XPAD_BACK;
    if (k & AC3DS_N3DS_L)      out->buttons |= AC3DS_XPAD_LEFT_SHOULDER;
    if (k & AC3DS_N3DS_R)      out->buttons |= AC3DS_XPAD_RIGHT_SHOULDER;

    /* Positional Xbox layout: bottom=A, right=B, left=X, top=Y */
    if (k & AC3DS_N3DS_B)      out->buttons |= AC3DS_XPAD_A;
    if (k & AC3DS_N3DS_A)      out->buttons |= AC3DS_XPAD_B;
    if (k & AC3DS_N3DS_Y)      out->buttons |= AC3DS_XPAD_X;
    if (k & AC3DS_N3DS_X)      out->buttons |= AC3DS_XPAD_Y;

    if (k & AC3DS_N3DS_ZL)     out->left_trigger = 255u;
    if (k & AC3DS_N3DS_ZR)     out->right_trigger = 255u;

    out->thumb_lx = scale_axis(in->cpad_x, CPAD_MAX_RAW, STICK_DEADZONE);
    out->thumb_ly = scale_axis(in->cpad_y, CPAD_MAX_RAW, STICK_DEADZONE);
    out->thumb_rx = scale_axis(in->cstick_x, CSTICK_MAX_RAW, STICK_DEADZONE);
    out->thumb_ry = scale_axis(in->cstick_y, CSTICK_MAX_RAW, STICK_DEADZONE);
}
