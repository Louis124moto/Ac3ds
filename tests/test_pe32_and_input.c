#include "../src/input_map.h"
#include "../src/pe32_parser.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void wr_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void wr_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void test_pe32_parser_and_loader(void) {
    uint8_t pe[0x300];
    memset(pe, 0, sizeof(pe));

    /* DOS header */
    pe[0] = 'M';
    pe[1] = 'Z';
    wr_u32_le(pe + 0x3C, 0x80u); /* e_lfanew */

    /* PE signature + COFF header */
    uint8_t *hdr = pe + 0x80u;
    hdr[0] = 'P';
    hdr[1] = 'E';
    wr_u16_le(hdr + 4, AC3DS_PE32_MACHINE_I386);
    wr_u16_le(hdr + 6, 2u);     /* 2 sections */
    wr_u16_le(hdr + 20, 0xE0u); /* PE32 optional header size */

    /* Optional header */
    uint8_t *opt = hdr + 24;
    wr_u16_le(opt + 0, 0x010Bu);
    wr_u32_le(opt + 16, 0x1000u);     /* entry RVA */
    wr_u32_le(opt + 28, 0x00400000u); /* image base */
    wr_u32_le(opt + 56, 0x3000u);     /* size of image */
    wr_u32_le(opt + 60, 0x200u);      /* size of headers */

    /* Section 0: .text (RX) */
    uint8_t *s0 = opt + 0xE0u;
    memcpy(s0, ".text", 5);
    wr_u32_le(s0 + 8, 16u);
    wr_u32_le(s0 + 12, 0x1000u);
    wr_u32_le(s0 + 16, 8u);
    wr_u32_le(s0 + 20, 0x200u);
    wr_u32_le(s0 + 36, 0x60000020u); /* READ | EXEC */

    /* Section 1: .data (RW) */
    uint8_t *s1 = s0 + 40;
    memcpy(s1, ".data", 5);
    wr_u32_le(s1 + 8, 32u);
    wr_u32_le(s1 + 12, 0x2000u);
    wr_u32_le(s1 + 16, 4u);
    wr_u32_le(s1 + 20, 0x210u);
    wr_u32_le(s1 + 36, 0xC0000040u); /* READ | WRITE */

    /* Raw bytes */
    pe[0x200] = 0x90u;
    pe[0x201] = 0xC3u;
    wr_u32_le(pe + 0x210, 0xCAFEBABEu);

    ac3ds_pe32_info_t info;
    assert(ac3ds_pe32_parse(pe, sizeof(pe), &info) == AC3DS_PE32_OK);
    assert(info.image_base == 0x00400000u);
    assert(info.entry_rva == 0x1000u);
    assert(info.num_sections == 2u);
    assert(strcmp(info.sections[0].name, ".text") == 0);
    assert(info.sections[0].guest_perms == (AC3DS_MEM_READ | AC3DS_MEM_EXEC));
    assert(info.sections[1].guest_perms == AC3DS_MEM_RW);

    /* Load section 1 into guest memory & verify trailing zero-fill */
    uint8_t data_host[64];
    memset(data_host, 0xAA, sizeof(data_host));
    ac3ds_guest_mem_t mem;
    ac3ds_guest_mem_init(&mem, 1024);
    assert(ac3ds_guest_mem_map(&mem, ".data", 0x00402000u, 32u, AC3DS_MEM_RW, data_host) == 0);
    assert(ac3ds_pe32_load_section(pe, sizeof(pe), &info, 1u, &mem));

    uint32_t magic = 0;
    assert(ac3ds_guest_mem_read32_le(&mem, 0x00402000u, &magic) && magic == 0xCAFEBABEu);
    uint8_t tail = 0xFF;
    assert(ac3ds_guest_mem_read8(&mem, 0x00402004u, &tail) && tail == 0u);

    /* Reject bad magic and bad machine */
    pe[0] = 'X';
    assert(ac3ds_pe32_parse(pe, sizeof(pe), &info) == AC3DS_PE32_ERR_MAGIC);
    pe[0] = 'M';
    wr_u16_le(hdr + 4, 0x8664u); /* AMD64 must be rejected */
    assert(ac3ds_pe32_parse(pe, sizeof(pe), &info) == AC3DS_PE32_ERR_MACHINE);
}

static void test_input_map(void) {
    ac3ds_n3ds_input_t in;
    ac3ds_xpad_state_t out;

    /* Neutral + inside deadzone */
    in.keys_held = 0;
    in.cpad_x = 10;
    in.cpad_y = -12;
    in.cstick_x = 5;
    in.cstick_y = -5;
    ac3ds_input_map_to_xpad(&in, &out);
    assert(out.buttons == 0 && out.left_trigger == 0 && out.right_trigger == 0);
    assert(out.thumb_lx == 0 && out.thumb_ly == 0 && out.thumb_rx == 0 && out.thumb_ry == 0);

    /* Full deflection + positional face buttons + ZL/ZR triggers */
    in.keys_held = AC3DS_N3DS_B | AC3DS_N3DS_A | AC3DS_N3DS_Y | AC3DS_N3DS_X |
                   AC3DS_N3DS_L | AC3DS_N3DS_R | AC3DS_N3DS_ZL | AC3DS_N3DS_ZR |
                   AC3DS_N3DS_START | AC3DS_N3DS_SELECT;
    in.cpad_x = 156;
    in.cpad_y = -200; /* clamped */
    in.cstick_x = -146;
    in.cstick_y = 81;
    ac3ds_input_map_to_xpad(&in, &out);

    assert(out.buttons & AC3DS_XPAD_A);
    assert(out.buttons & AC3DS_XPAD_B);
    assert(out.buttons & AC3DS_XPAD_X);
    assert(out.buttons & AC3DS_XPAD_Y);
    assert(out.buttons & AC3DS_XPAD_LEFT_SHOULDER);
    assert(out.buttons & AC3DS_XPAD_RIGHT_SHOULDER);
    assert(out.buttons & AC3DS_XPAD_START);
    assert(out.buttons & AC3DS_XPAD_BACK);
    assert(out.left_trigger == 255u && out.right_trigger == 255u);
    assert(out.thumb_lx == 32767 && out.thumb_ly == -32767);
    assert(out.thumb_rx == -32767 && out.thumb_ry > 15000 && out.thumb_ry < 17000);
}

int main(void) {
    test_pe32_parser_and_loader();
    test_input_map();
    printf("test_pe32_and_input: ALL PASSED\n");
    return 0;
}
