#include "../src/d3d9_bridge.h"
#include "../src/win32_fs.h"
#include "../src/x86_core.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_win32_fs(void) {
    ac3ds_vfs_roots_t roots = {
        "build",
        "build",
        "build"
    };
    ac3ds_win32_fs_t fs;
    ac3ds_win32_fs_init(&fs, roots);

    /* Create & write save file via Win32 path */
    ac3ds_handle_t h = ac3ds_win32_create_file(
        &fs, "C:\\AC1Data\\test_win32.bin", AC3DS_GENERIC_READ | AC3DS_GENERIC_WRITE, AC3DS_CREATE_ALWAYS);
    assert(h != AC3DS_WIN32_INVALID_HANDLE);

    const char *msg = "0123456789ABCDEF";
    uint32_t written = 0;
    assert(ac3ds_win32_write_file(&fs, h, msg, 16u, &written) && written == 16u);

    uint64_t fsize = 0;
    assert(ac3ds_win32_get_file_size(&fs, h, &fsize) && fsize == 16u);

    uint64_t pos = 0;
    assert(ac3ds_win32_seek(&fs, h, 2, AC3DS_FILE_BEGIN, &pos) && pos == 2);

    /* Overlapped-offset read must NOT disturb sequential cursor (still at 2) */
    char at_buf[5] = {0};
    uint32_t got = 0;
    assert(ac3ds_win32_read_at(&fs, h, 10, at_buf, 4, &got) && got == 4);
    assert(strcmp(at_buf, "ABCD") == 0);

    char seq_buf[5] = {0};
    assert(ac3ds_win32_read_file(&fs, h, seq_buf, 4, &got) && got == 4);
    assert(strcmp(seq_buf, "2345") == 0);

    assert(ac3ds_win32_close_handle(&fs, h));
    /* Stale handle rejected via generation counter */
    assert(!ac3ds_win32_read_file(&fs, h, seq_buf, 4, &got));

    /* Write to read-only data/ path must fail with ACCESS_DENIED */
    ac3ds_handle_t ro_fail = ac3ds_win32_create_file(
        &fs, "DataPC.forge", AC3DS_GENERIC_WRITE, AC3DS_CREATE_ALWAYS);
    assert(ro_fail == AC3DS_WIN32_INVALID_HANDLE);
    assert(fs.last_error == AC3DS_ERROR_ACCESS_DENIED);

    ac3ds_win32_fs_shutdown(&fs);
    remove("build/test_win32.bin");
}

static void test_x86_core(void) {
    uint8_t code[64];
    uint8_t stack[128];
    memset(code, 0, sizeof(code));
    memset(stack, 0, sizeof(stack));

    /* Program:
     *   00: B8 05 00 00 00   mov eax, 5
     *   05: BB 00 00 00 00   mov ebx, 0
     *   0A: 01 C3            add ebx, eax   (loop)
     *   0C: 48               dec eax
     *   0D: 75 FB            jnz -5         (back to 0A)
     *   0F: 53               push ebx
     *   10: E8 02 00 00 00   call +2        (to 17)
     *   15: 58               pop eax
     *   16: F4               hlt
     *   17: 43               inc ebx
     *   18: C3               ret
     * Computes sum(1..5) = 15, pushes 15, calls inc ebx (ebx=16), pops eax=15, halts! */
    const uint8_t prog[] = {
        0xB8, 0x05, 0x00, 0x00, 0x00,
        0xBB, 0x00, 0x00, 0x00, 0x00,
        0x01, 0xC3,
        0x48,
        0x75, 0xFB,
        0x53,
        0xE8, 0x02, 0x00, 0x00, 0x00,
        0x58,
        0xF4,
        0x43,
        0xC3
    };
    memcpy(code, prog, sizeof(prog));

    ac3ds_guest_mem_t mem;
    ac3ds_guest_mem_init(&mem, 1024);
    assert(ac3ds_guest_mem_map(&mem, "code", 0x00401000u, sizeof(code), AC3DS_MEM_READ | AC3DS_MEM_EXEC, code) == 0);
    assert(ac3ds_guest_mem_map(&mem, "stack", 0x00300000u, sizeof(stack), AC3DS_MEM_RW, stack) == 0);

    ac3ds_x86_cpu_t cpu;
    ac3ds_x86_init(&cpu, &mem, 0x00401000u, 0x00300080u);
    assert(ac3ds_x86_run(&cpu, 100u) == AC3DS_X86_HALT);
    assert(cpu.gpr[AC3DS_REG_EAX] == 15u);
    assert(cpu.gpr[AC3DS_REG_EBX] == 16u);
    assert(cpu.gpr[AC3DS_REG_ESP] == 0x00300080u);
    assert(cpu.inst_count > 10u);

    /* Non-executable stack fault test */
    ac3ds_x86_init(&cpu, &mem, 0x00300000u, 0x00300080u);
    assert(ac3ds_x86_run(&cpu, 5u) == AC3DS_X86_FAULT_MEM);
}

static void test_d3d9_bridge(void) {
    ac3ds_d3d9_device_t dev;
    /* Budget of 512 KiB */
    ac3ds_d3d9_init(&dev, 512ULL * 1024ULL);
    ac3ds_d3d9_begin_frame(&dev);

    /* 256x256 ABGR8888 = 256 KiB -> fits twice, 3rd rejected */
    uint32_t t1 = ac3ds_d3d9_create_texture(&dev, 256, 256, AC3DS_TEX_DXT1);
    uint32_t t2 = ac3ds_d3d9_create_texture(&dev, 256, 256, AC3DS_TEX_DXT5);
    uint32_t t3 = ac3ds_d3d9_create_texture(&dev, 256, 256, AC3DS_TEX_RGBA8);
    assert(t1 != 0 && t2 != 0 && t3 == 0);
    assert(dev.stats.vram_used == 512ULL * 1024ULL);

    assert(ac3ds_d3d9_bind_texture(&dev, 0, t1));
    assert(ac3ds_d3d9_bind_texture(&dev, 0, t1)); /* idempotent, no extra state change */
    assert(dev.stats.state_changes == 1u);

    ac3ds_d3d9_record_draw(&dev, 120u);
    assert(dev.stats.draw_calls == 1u && dev.stats.triangles == 120u);
    assert(ac3ds_d3d9_query_occlusion_sync(&dev, true) == 1u);
    assert(dev.stats.occlusion_queries == 1u);

    assert(ac3ds_d3d9_destroy_texture(&dev, t1));
    assert(dev.bound_tex[0] == 0u);
    assert(dev.stats.vram_used == 256ULL * 1024ULL);
    assert(dev.stats.vram_peak == 512ULL * 1024ULL);
}

int main(void) {
    test_win32_fs();
    test_x86_core();
    test_d3d9_bridge();
    printf("test_port_core: ALL PASSED\n");
    return 0;
}
