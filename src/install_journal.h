#ifndef AC3DS_INSTALL_JOURNAL_H
#define AC3DS_INSTALL_JOURNAL_H

#include "installer_plan.h"
#include "sha256.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AC3DS_JOURNAL_SCHEMA_VERSION 1
#define AC3DS_JOURNAL_MAX_PATH       256
#define AC3DS_JOURNAL_MAX_ERROR      96

typedef enum ac3ds_entry_state {
    AC3DS_ENTRY_PENDING = 0,
    AC3DS_ENTRY_STAGING = 1,
    AC3DS_ENTRY_VERIFIED = 2,
    AC3DS_ENTRY_ERROR = 3
} ac3ds_entry_state_t;

typedef struct ac3ds_journal_entry {
    char relpath[AC3DS_JOURNAL_MAX_PATH];
    uint64_t expected_size;
    char expected_sha256[AC3DS_SHA256_HEX_SIZE]; /* empty if unpinned */
    uint64_t bytes_written;
    ac3ds_entry_state_t state;
    char last_error[AC3DS_JOURNAL_MAX_ERROR];
} ac3ds_journal_entry_t;

typedef struct ac3ds_journal {
    uint32_t schema_version;
    ac3ds_install_mode_t mode;
    char target_exe_sha256[AC3DS_SHA256_HEX_SIZE];
    ac3ds_journal_entry_t *entries;
    size_t count;
    size_t capacity;
} ac3ds_journal_t;

/* Initializes a journal using caller-supplied entry storage (no heap allocation). */
void ac3ds_journal_init(ac3ds_journal_t *j,
                        ac3ds_install_mode_t mode,
                        ac3ds_journal_entry_t *storage,
                        size_t capacity);

/* Appends a validated relative path entry. Returns 0 on success, -1 on invalid input or full. */
int ac3ds_journal_add(ac3ds_journal_t *j,
                      const char *relpath,
                      uint64_t expected_size,
                      const char *expected_sha256);

/* Marks an entry as verified with its final byte count. */
void ac3ds_journal_mark_verified(ac3ds_journal_entry_t *entry, uint64_t bytes_written);

/* Marks an entry as failed with a short reason string. */
void ac3ds_journal_mark_error(ac3ds_journal_entry_t *entry,
                              uint64_t bytes_written,
                              const char *reason);

/* Resets all ERROR and STAGING entries back to PENDING for safe retry/resume.
 * Returns the number of entries reset. */
size_t ac3ds_journal_reset_incomplete(ac3ds_journal_t *j);

/* Counts entries currently in the given state. */
size_t ac3ds_journal_count_state(const ac3ds_journal_t *j, ac3ds_entry_state_t state);

/* Returns human-readable state name. */
const char *ac3ds_entry_state_name(ac3ds_entry_state_t state);

/* Atomically saves the journal as UTF-8 JSON to `path` via `<path>.tmp` + rename.
 * Returns 0 on success, -1 on error. */
int ac3ds_journal_save_atomic(const ac3ds_journal_t *j, const char *path);

/* Loads a journal JSON file written by ac3ds_journal_save_atomic().
 * Validates schema version, entry count <= capacity, and relative paths.
 * Returns 0 on success, -1 on error or corruption. */
int ac3ds_journal_load(ac3ds_journal_t *j,
                       const char *path,
                       ac3ds_journal_entry_t *storage,
                       size_t capacity);

#ifdef __cplusplus
}
#endif

#endif /* AC3DS_INSTALL_JOURNAL_H */
