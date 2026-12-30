#ifndef AC3DS_INSTALLER_PLAN_H
#define AC3DS_INSTALLER_PLAN_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Canonical target release: Assassin's Creed (2007) GOG 1.02 DX9.
 * Reference: docs/TARGET_RELEASE.md */
#define AC3DS_TARGET_EXE_NAME    "AssassinsCreed_Dx9.exe"
#define AC3DS_TARGET_EXE_SIZE    24666760ULL
#define AC3DS_TARGET_EXE_SHA256  "2fa8d50c60398cc249c6d908de46b15f48e445dd0c605b5956e94fa2f445a713"
#define AC3DS_TARGET_BINK_SHA256 "603d0a96d1f27422f88d78b20ca525975ebe5e0d7667e62b98a3db80766702b4"
#define AC3DS_TARGET_EAX_SHA256  "70c38f00d9fb722bcee85e4de6b30edbe580adefb49925c641978deb01a2601b"

#define AC3DS_INSTALL_MARGIN_BYTES (256ULL * 1024ULL * 1024ULL)

typedef enum ac3ds_install_mode {
    AC3DS_INSTALL_COPY = 0,
    AC3DS_INSTALL_MOVE = 1
} ac3ds_install_mode_t;

typedef struct ac3ds_space_plan {
    uint64_t available_bytes;
    uint64_t required_bytes;
    uint64_t margin_bytes;
    bool overflow;
    bool fits;
} ac3ds_space_plan_t;

/* Computes free-space requirements for copy vs in-place move mode.
 * COPY mode requires missing_bytes + max_single_file_bytes + margin_bytes.
 * MOVE mode requires margin_bytes (when source and destination share SD card). */
ac3ds_space_plan_t ac3ds_estimate_space(ac3ds_install_mode_t mode,
                                        uint64_t available_bytes,
                                        uint64_t missing_bytes,
                                        uint64_t max_single_file_bytes,
                                        uint64_t margin_bytes);

/* Returns true if size and SHA-256 hex (case-insensitive) match canonical GOG 1.02 DX9. */
bool ac3ds_verify_exe_metadata(uint64_t size_bytes, const char *sha256_hex);

/* Returns true if relpath is a safe relative POSIX-style path (no '..', no leading '/', no '\\'). */
bool ac3ds_is_valid_relpath(const char *relpath);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_INSTALLER_PLAN_H */
