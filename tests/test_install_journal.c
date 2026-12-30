#include "../src/bench_suite.h"
#include "../src/file_copy.h"
#include "../src/install_journal.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool cancel_after_64(uint64_t bytes_done, void *user_ctx) {
    (void)user_ctx;
    return bytes_done < 64u;
}

static bool count_progress(uint64_t bytes_done, void *user_ctx) {
    uint64_t *last = (uint64_t *)user_ctx;
    assert(bytes_done >= *last);
    *last = bytes_done;
    return true;
}

static void test_journal_roundtrip_and_recovery(void) {
    const char *jpath = "build/test_journal.json";

    ac3ds_journal_entry_t entries[8];
    ac3ds_journal_t j;
    ac3ds_journal_init(&j, AC3DS_INSTALL_COPY, entries, 8);

    assert(ac3ds_journal_add(&j, AC3DS_TARGET_EXE_NAME, AC3DS_TARGET_EXE_SIZE, AC3DS_TARGET_EXE_SHA256) == 0);
    assert(ac3ds_journal_add(&j, "DataPC.forge", 123456ULL, "") == 0);
    assert(ac3ds_journal_add(&j, "Resources/ui.bin", 99ULL, NULL) == 0);

    /* Reject traversal and invalid hash lengths */
    assert(ac3ds_journal_add(&j, "../bad", 10, NULL) == -1);
    assert(ac3ds_journal_add(&j, "ok.bin", 10, "deadbeef") == -1);

    ac3ds_journal_mark_verified(&j.entries[0], AC3DS_TARGET_EXE_SIZE);
    ac3ds_journal_mark_error(&j.entries[1], 4096ULL, "I/O \"read\" error");
    j.entries[2].state = AC3DS_ENTRY_STAGING;
    j.entries[2].bytes_written = 50ULL;

    assert(ac3ds_journal_count_state(&j, AC3DS_ENTRY_VERIFIED) == 1);
    assert(ac3ds_journal_count_state(&j, AC3DS_ENTRY_ERROR) == 1);
    assert(ac3ds_journal_count_state(&j, AC3DS_ENTRY_STAGING) == 1);

    assert(ac3ds_journal_save_atomic(&j, jpath) == 0);

    ac3ds_journal_entry_t loaded_entries[8];
    ac3ds_journal_t loaded;
    assert(ac3ds_journal_load(&loaded, jpath, loaded_entries, 8) == 0);
    assert(loaded.schema_version == AC3DS_JOURNAL_SCHEMA_VERSION);
    assert(loaded.mode == AC3DS_INSTALL_COPY);
    assert(loaded.count == 3);
    assert(strcmp(loaded.entries[0].relpath, AC3DS_TARGET_EXE_NAME) == 0);
    assert(loaded.entries[0].state == AC3DS_ENTRY_VERIFIED);
    assert(strcmp(loaded.entries[1].last_error, "I/O \"read\" error") == 0);
    assert(loaded.entries[2].state == AC3DS_ENTRY_STAGING);

    /* Reset incomplete entries must leave VERIFIED intact */
    assert(ac3ds_journal_reset_incomplete(&loaded) == 2);
    assert(loaded.entries[0].state == AC3DS_ENTRY_VERIFIED);
    assert(loaded.entries[1].state == AC3DS_ENTRY_PENDING);
    assert(loaded.entries[1].bytes_written == 0);
    assert(loaded.entries[1].last_error[0] == '\0');
    assert(loaded.entries[2].state == AC3DS_ENTRY_PENDING);

    /* Corrupted journal must fail cleanly */
    FILE *bad = fopen(jpath, "wb");
    assert(bad != NULL);
    fputs("{\"schema_version\": 99, \"entries\": []}", bad);
    fclose(bad);
    assert(ac3ds_journal_load(&loaded, jpath, loaded_entries, 8) == -1);

    remove(jpath);
}

static void test_file_copy_and_verify(void) {
    const char *src_path = "build/test_copy_src.bin";
    const char *stg_path = "build/test_copy_dst.part";
    const char *dst_path = "build/test_copy_dst.bin";

    remove(src_path);
    remove(stg_path);
    remove(dst_path);

    /* Write deterministic payload (> 64 bytes) */
    FILE *fp = fopen(src_path, "wb");
    assert(fp != NULL);
    const char *payload =
        "Ac3ds streaming copy and SHA-256 verification payload! "
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    size_t plen = strlen(payload);
    assert(fwrite(payload, 1, plen, fp) == plen);
    fclose(fp);

    uint8_t buf[32];
    char expected_hex[AC3DS_SHA256_HEX_SIZE];
    assert(ac3ds_sha256_file(src_path, buf, sizeof(buf), expected_hex) == 0);

    /* Hash mismatch must remove staging and NOT create destination */
    ac3ds_copy_result_t bad_res = ac3ds_copy_and_verify_file(
        src_path, stg_path, dst_path,
        "0000000000000000000000000000000000000000000000000000000000000000",
        buf, sizeof(buf), NULL, NULL);
    assert(bad_res.status == AC3DS_COPY_ERR_HASH_MISMATCH);
    assert(fopen(stg_path, "rb") == NULL);
    assert(fopen(dst_path, "rb") == NULL);

    /* Cancel callback must abort cleanly and remove staging */
    ac3ds_copy_result_t cancel_res = ac3ds_copy_and_verify_file(
        src_path, stg_path, dst_path, expected_hex,
        buf, sizeof(buf), cancel_after_64, NULL);
    assert(cancel_res.status == AC3DS_COPY_ERR_CANCELLED);
    assert(fopen(stg_path, "rb") == NULL);
    assert(fopen(dst_path, "rb") == NULL);

    /* Valid copy must succeed, report progress, and produce verified dst */
    uint64_t last_progress = 0;
    ac3ds_copy_result_t ok_res = ac3ds_copy_and_verify_file(
        src_path, stg_path, dst_path, expected_hex,
        buf, sizeof(buf), count_progress, &last_progress);
    assert(ok_res.status == AC3DS_COPY_OK);
    assert(ok_res.bytes_written == plen);
    assert(last_progress == plen);
    assert(strcmp(ok_res.sha256_hex, expected_hex) == 0);
    assert(fopen(stg_path, "rb") == NULL);

    char verify_hex[AC3DS_SHA256_HEX_SIZE];
    assert(ac3ds_sha256_file(dst_path, buf, sizeof(buf), verify_hex) == 0);
    assert(strcmp(verify_hex, expected_hex) == 0);

    remove(src_path);
    remove(dst_path);
}

static void test_bench_suite_determinism(void) {
    assert(ac3ds_bench_int_alu(1000) == ac3ds_bench_int_alu(1000));
    assert(ac3ds_bench_scalar_f32(1000) == ac3ds_bench_scalar_f32(1000));
    assert(ac3ds_bench_scalar_f64(1000) == ac3ds_bench_scalar_f64(1000));

    uint8_t scratch[1024];
    uint32_t h1 = ac3ds_bench_sha256_128k(scratch, sizeof(scratch), 4);
    uint32_t h2 = ac3ds_bench_sha256_128k(scratch, sizeof(scratch), 4);
    assert(h1 == h2 && h1 != 0);
}

int main(void) {
    test_journal_roundtrip_and_recovery();
    test_file_copy_and_verify();
    test_bench_suite_determinism();
    printf("test_install_journal: ALL PASSED\n");
    return 0;
}
