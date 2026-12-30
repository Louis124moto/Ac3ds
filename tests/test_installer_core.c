#include "../src/installer_plan.h"
#include "../src/sha256.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void sha256_str(const char *s, char out[AC3DS_SHA256_HEX_SIZE]) {
    ac3ds_sha256_ctx_t ctx;
    uint8_t digest[AC3DS_SHA256_DIGEST_SIZE];
    ac3ds_sha256_init(&ctx);
    ac3ds_sha256_update(&ctx, (const uint8_t *)s, strlen(s));
    ac3ds_sha256_final(&ctx, digest);
    ac3ds_sha256_to_hex(digest, out);
}

static void test_sha256_vectors(void) {
    char hex[AC3DS_SHA256_HEX_SIZE];

    sha256_str("", hex);
    assert(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);

    sha256_str("abc", hex);
    assert(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);

    const char *long_vec = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    sha256_str(long_vec, hex);
    assert(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);

    /* Streaming update byte-by-byte must produce identical digest */
    ac3ds_sha256_ctx_t ctx;
    uint8_t digest[AC3DS_SHA256_DIGEST_SIZE];
    ac3ds_sha256_init(&ctx);
    for (size_t i = 0; i < strlen(long_vec); i++) {
        ac3ds_sha256_update(&ctx, (const uint8_t *)&long_vec[i], 1);
    }
    ac3ds_sha256_final(&ctx, digest);
    ac3ds_sha256_to_hex(digest, hex);
    assert(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);
}

static void test_verify_exe_metadata(void) {
    assert(ac3ds_verify_exe_metadata(AC3DS_TARGET_EXE_SIZE, AC3DS_TARGET_EXE_SHA256));
    assert(ac3ds_verify_exe_metadata(
        24666760ULL,
        "2FA8D50C60398CC249C6D908DE46B15F48E445DD0C605B5956E94FA2F445A713"));
    assert(!ac3ds_verify_exe_metadata(AC3DS_TARGET_EXE_SIZE + 1, AC3DS_TARGET_EXE_SHA256));
    assert(!ac3ds_verify_exe_metadata(AC3DS_TARGET_EXE_SIZE, AC3DS_TARGET_BINK_SHA256));
    assert(!ac3ds_verify_exe_metadata(AC3DS_TARGET_EXE_SIZE, NULL));
}

static void test_space_estimation(void) {
    uint64_t margin = AC3DS_INSTALL_MARGIN_BYTES;
    uint64_t gib = 1024ULL * 1024ULL * 1024ULL;

    ac3ds_space_plan_t copy_ok = ac3ds_estimate_space(AC3DS_INSTALL_COPY, 10 * gib, 6 * gib, 1 * gib, margin);
    assert(!copy_ok.overflow);
    assert(copy_ok.required_bytes == (7 * gib) + margin);
    assert(copy_ok.fits);

    ac3ds_space_plan_t copy_fail = ac3ds_estimate_space(AC3DS_INSTALL_COPY, 7 * gib, 6 * gib, 1 * gib, margin);
    assert(!copy_fail.overflow);
    assert(!copy_fail.fits);

    ac3ds_space_plan_t move_ok = ac3ds_estimate_space(AC3DS_INSTALL_MOVE, 512ULL * 1024ULL * 1024ULL, 6 * gib, 1 * gib, margin);
    assert(!move_ok.overflow);
    assert(move_ok.required_bytes == margin);
    assert(move_ok.fits);

    ac3ds_space_plan_t overflow = ac3ds_estimate_space(AC3DS_INSTALL_COPY, gib, UINT64_MAX - 10, 100, margin);
    assert(overflow.overflow);
    assert(!overflow.fits);
}

static void test_relpath_validation(void) {
    assert(ac3ds_is_valid_relpath("AssassinsCreed_Dx9.exe"));
    assert(ac3ds_is_valid_relpath("DataPC.forge"));
    assert(ac3ds_is_valid_relpath("Resources/ui/font.dat"));

    assert(!ac3ds_is_valid_relpath(NULL));
    assert(!ac3ds_is_valid_relpath(""));
    assert(!ac3ds_is_valid_relpath("/absolute/path"));
    assert(!ac3ds_is_valid_relpath("../escape"));
    assert(!ac3ds_is_valid_relpath("a/../b"));
    assert(!ac3ds_is_valid_relpath("a/./b"));
    assert(!ac3ds_is_valid_relpath("a//b"));
    assert(!ac3ds_is_valid_relpath("a\\b"));
    assert(!ac3ds_is_valid_relpath("dir/"));
}

int main(void) {
    test_sha256_vectors();
    test_verify_exe_metadata();
    test_space_estimation();
    test_relpath_validation();
    printf("test_installer_core: ALL PASSED\n");
    return 0;
}
