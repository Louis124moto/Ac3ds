#include "../src/forge_v25.h"
#include "../src/guest_mem.h"
#include "../src/guest_vfs.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void test_guest_mem(void) {
    uint8_t img_buf[256];
    uint8_t heap_buf[512];
    uint8_t extra_buf[1024];
    memset(img_buf, 0, sizeof(img_buf));
    memset(heap_buf, 0, sizeof(heap_buf));

    ac3ds_guest_mem_t mem;
    ac3ds_guest_mem_init(&mem, 1024);

    assert(ac3ds_guest_mem_map(&mem, "image", 0x00400000u, sizeof(img_buf),
                               AC3DS_MEM_READ | AC3DS_MEM_EXEC, img_buf) == 0);
    assert(ac3ds_guest_mem_map(&mem, "heap", 0x01000000u, sizeof(heap_buf),
                               AC3DS_MEM_RW, heap_buf) == 0);

    /* Reject overlap and over-budget mappings */
    assert(ac3ds_guest_mem_map(&mem, "overlap", 0x00400080u, 64, AC3DS_MEM_RW, extra_buf) == -1);
    assert(ac3ds_guest_mem_map(&mem, "toobig", 0x02000000u, 512, AC3DS_MEM_RW, extra_buf) == -1);
    assert(ac3ds_guest_mem_map(&mem, "wrap", 0xFFFFFFF0u, 32, AC3DS_MEM_RW, extra_buf) == -1);

    /* Permission checks: image is RX (not writable) */
    assert(!ac3ds_guest_mem_write32_le(&mem, 0x00400000u, 0x12345678u));
    assert(ac3ds_guest_mem_translate(&mem, 0x00400000u, 4u, AC3DS_MEM_EXEC) != NULL);

    /* Heap RW scalar LE roundtrip */
    assert(ac3ds_guest_mem_write8(&mem, 0x01000000u, 0xABu));
    assert(ac3ds_guest_mem_write16_le(&mem, 0x01000002u, 0xCDEFu));
    assert(ac3ds_guest_mem_write32_le(&mem, 0x01000004u, 0xDEADBEEFu));
    assert(ac3ds_guest_mem_write64_le(&mem, 0x01000008u, 0x0123456789ABCDEFULL));

    uint8_t u8 = 0;
    uint16_t u16 = 0;
    uint32_t u32 = 0;
    uint64_t u64 = 0;
    assert(ac3ds_guest_mem_read8(&mem, 0x01000000u, &u8) && u8 == 0xABu);
    assert(ac3ds_guest_mem_read16_le(&mem, 0x01000002u, &u16) && u16 == 0xCDEFu);
    assert(ac3ds_guest_mem_read32_le(&mem, 0x01000004u, &u32) && u32 == 0xDEADBEEFu);
    assert(ac3ds_guest_mem_read64_le(&mem, 0x01000008u, &u64) && u64 == 0x0123456789ABCDEFULL);

    /* Reject cross-boundary access */
    assert(!ac3ds_guest_mem_write32_le(&mem, 0x010001FEu, 1u));
    assert(mem.used_bytes == sizeof(img_buf) + sizeof(heap_buf));
    assert(mem.peak_bytes == mem.used_bytes);
}

static void test_guest_vfs(void) {
    ac3ds_vfs_roots_t roots = {
        AC3DS_DEFAULT_DATA_ROOT,
        AC3DS_DEFAULT_SAVES_ROOT,
        AC3DS_DEFAULT_CACHE_ROOT
    };
    char out[256];
    ac3ds_vfs_resolved_t info;

    assert(ac3ds_vfs_resolve(&roots, "C:\\AC1Data\\Save\\profile.sav", out, sizeof(out), &info));
    assert(strcmp(out, "sdmc:/3ds/Ac3ds/saves/Save/profile.sav") == 0);
    assert(info.target == AC3DS_VFS_SAVES && info.writable);

    assert(ac3ds_vfs_resolve(&roots, "C:\\GOG Games\\Assassin's Creed\\DataPC.forge", out, sizeof(out), &info));
    assert(strcmp(out, "sdmc:/3ds/Ac3ds/data/DataPC.forge") == 0);
    assert(info.target == AC3DS_VFS_DATA && !info.writable);

    assert(ac3ds_vfs_resolve(&roots, "c:\\AC1Cache\\shaders.bin", out, sizeof(out), &info));
    assert(strcmp(out, "sdmc:/3ds/Ac3ds/cache/shaders.bin") == 0);
    assert(info.target == AC3DS_VFS_CACHE && info.writable);

    assert(ac3ds_vfs_resolve(&roots, ".\\Resources\\font.dat", out, sizeof(out), &info));
    assert(strcmp(out, "sdmc:/3ds/Ac3ds/data/Resources/font.dat") == 0);

    /* Traversal and drive-relative paths rejected */
    assert(!ac3ds_vfs_resolve(&roots, "C:\\AC1Data\\..\\secret.bin", out, sizeof(out), &info));
    assert(!ac3ds_vfs_resolve(&roots, "C:relative.bin", out, sizeof(out), &info));
    assert(!ac3ds_vfs_resolve(&roots, "", out, sizeof(out), &info));
}

static void wr_u32_le(uint8_t *b, uint32_t v) {
    b[0] = (uint8_t)(v & 0xFFu);
    b[1] = (uint8_t)((v >> 8) & 0xFFu);
    b[2] = (uint8_t)((v >> 16) & 0xFFu);
    b[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void wr_u64_le(uint8_t *b, uint64_t v) {
    for (size_t i = 0; i < 8; i++) {
        b[i] = (uint8_t)((v >> (i * 8u)) & 0xFFu);
    }
}

typedef struct forge_capture {
    uint32_t seen;
    ac3ds_forge_entry_t first;
    ac3ds_forge_entry_t second;
} forge_capture_t;

static bool capture_entry(const ac3ds_forge_entry_t *e, void *ctx) {
    forge_capture_t *cap = (forge_capture_t *)ctx;
    if (cap->seen == 0) {
        cap->first = *e;
    } else if (cap->seen == 1) {
        cap->second = *e;
    }
    cap->seen++;
    return true;
}

static void test_forge_v25(void) {
    /* Build a tiny synthetic `.forge` v25 archive in memory-backed temp file (no game data) */
    uint8_t buf[0x400];
    memset(buf, 0, sizeof(buf));

    memcpy(buf, "scimitar\0", 9);
    wr_u32_le(buf + 9, 25u);
    wr_u64_le(buf + 0x0D, 0x40u);      /* fdh offset */
    wr_u64_le(buf + 0x40 + 0x20, 0x80u); /* first block offset */

    /* Block header at 0x80: 2 entries */
    wr_u32_le(buf + 0x80 + 0x00, 2u);
    wr_u64_le(buf + 0x80 + 0x08, 0xC0u);  /* index table */
    wr_u64_le(buf + 0x80 + 0x10, 0u);     /* next = none */
    wr_u64_le(buf + 0x80 + 0x20, 0x100u); /* names table */

    /* Entry 0 index & name */
    wr_u64_le(buf + 0xC0, 0x300u);
    wr_u32_le(buf + 0xC0 + 8, 0x11223344u);
    wr_u32_le(buf + 0xC0 + 12, 128u);
    memcpy(buf + 0x100 + 0x2C, "Synthetic_Mesh_0", 16);

    /* Entry 1 index & name */
    wr_u64_le(buf + 0xD0, 0x380u);
    wr_u32_le(buf + 0xD0 + 8, 0x55667788u);
    wr_u32_le(buf + 0xD0 + 12, 64u);
    memcpy(buf + 0x100 + 0xBC + 0x2C, "Synthetic_Tex_1", 15);

    const char *path = "build/test_synthetic.forge";
    FILE *fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(buf, 1, sizeof(buf), fp) == sizeof(buf));
    fclose(fp);

    fp = fopen(path, "rb");
    assert(fp != NULL);
    forge_capture_t cap;
    memset(&cap, 0, sizeof(cap));
    uint32_t count = 0;
    assert(ac3ds_forge_v25_iterate(fp, capture_entry, &cap, &count) == AC3DS_FORGE_OK);
    fclose(fp);

    assert(count == 2 && cap.seen == 2);
    assert(cap.first.offset == 0x300u && cap.first.file_id == 0x11223344u && cap.first.size == 128u);
    assert(strcmp(cap.first.name, "Synthetic_Mesh_0") == 0);
    assert(cap.second.offset == 0x380u && cap.second.file_id == 0x55667788u && cap.second.size == 64u);
    assert(strcmp(cap.second.name, "Synthetic_Tex_1") == 0);

    /* Reject bad version */
    wr_u32_le(buf + 9, 27u);
    fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(buf, 1, sizeof(buf), fp) == sizeof(buf));
    fclose(fp);

    fp = fopen(path, "rb");
    assert(fp != NULL);
    assert(ac3ds_forge_v25_iterate(fp, NULL, NULL, NULL) == AC3DS_FORGE_ERR_VERSION);
    fclose(fp);

    /* Compressed container test: 2 chunks (chunk 0 raw "TEST", chunk 1 LZO1X "ABCDABC") */
    uint8_t cbuf[128];
    memset(cbuf, 0, sizeof(cbuf));
    uint64_t magic = AC3DS_FORGE_V25_COMPRESSED_MAGIC;
    for (int i = 0; i < 8; i++) {
        cbuf[i] = (uint8_t)((magic >> (i * 8)) & 0xFFu);
    }
    cbuf[10] = 1u; /* codec */
    cbuf[15] = 2u; /* 2 chunks */
    cbuf[16] = 0u;

    const uint8_t ch0[4] = {'T', 'E', 'S', 'T'};
    const uint8_t ch1[10] = {21, 'A', 'B', 'C', 'D', 0x4C, 0x00, 0x11, 0x00, 0x00};

    /* Table at offset 17: (raw=4, packed=4), (raw=7, packed=10) */
    cbuf[17] = 4; cbuf[18] = 0; cbuf[19] = 4; cbuf[20] = 0;
    cbuf[21] = 7; cbuf[22] = 0; cbuf[23] = 10; cbuf[24] = 0;

    /* Body at offset 25 */
    wr_u32_le(cbuf + 25, ac3ds_adler32_init0(ch0, sizeof(ch0)));
    memcpy(cbuf + 29, ch0, sizeof(ch0));
    wr_u32_le(cbuf + 33, ac3ds_adler32_init0(ch1, sizeof(ch1)));
    memcpy(cbuf + 37, ch1, sizeof(ch1));

    fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(cbuf, 1, 47, fp) == 47);
    fclose(fp);

    uint8_t scratch[64];
    uint8_t decoded[64];
    size_t decoded_len = 0;
    uint64_t end_off = 0;

    fp = fopen(path, "rb");
    assert(fp != NULL);
    assert(ac3ds_forge_v25_read_container(fp, 0, scratch, sizeof(scratch),
                                          decoded, sizeof(decoded),
                                          &decoded_len, &end_off) == AC3DS_FORGE_OK);
    fclose(fp);
    assert(decoded_len == 11 && end_off == 47);
    assert(memcmp(decoded, "TESTABCDABC", 11) == 0);

    /* Corrupt checksum must return ERR_CHECKSUM */
    cbuf[25] ^= 0xFFu;
    fp = fopen(path, "wb");
    assert(fp != NULL);
    assert(fwrite(cbuf, 1, 47, fp) == 47);
    fclose(fp);
    fp = fopen(path, "rb");
    assert(fp != NULL);
    assert(ac3ds_forge_v25_read_container(fp, 0, scratch, sizeof(scratch),
                                          decoded, sizeof(decoded),
                                          &decoded_len, &end_off) == AC3DS_FORGE_ERR_CHECKSUM);
    fclose(fp);

    remove(path);
}

int main(void) {
    test_guest_mem();
    test_guest_vfs();
    test_forge_v25();
    printf("test_runtime_core: ALL PASSED\n");
    return 0;
}
