#include "install_journal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_str(char *dst, size_t dst_size, const char *src) {
    if (dst == NULL || dst_size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_size) {
        n = dst_size - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

const char *ac3ds_entry_state_name(ac3ds_entry_state_t state) {
    switch (state) {
        case AC3DS_ENTRY_PENDING:  return "pending";
        case AC3DS_ENTRY_STAGING:  return "staging";
        case AC3DS_ENTRY_VERIFIED: return "verified";
        case AC3DS_ENTRY_ERROR:    return "error";
        default:                   return "unknown";
    }
}

static bool parse_state(const char *s, ac3ds_entry_state_t *out) {
    if (strcmp(s, "pending") == 0) {
        *out = AC3DS_ENTRY_PENDING;
        return true;
    }
    if (strcmp(s, "staging") == 0) {
        *out = AC3DS_ENTRY_STAGING;
        return true;
    }
    if (strcmp(s, "verified") == 0) {
        *out = AC3DS_ENTRY_VERIFIED;
        return true;
    }
    if (strcmp(s, "error") == 0) {
        *out = AC3DS_ENTRY_ERROR;
        return true;
    }
    return false;
}

void ac3ds_journal_init(ac3ds_journal_t *j,
                        ac3ds_install_mode_t mode,
                        ac3ds_journal_entry_t *storage,
                        size_t capacity) {
    if (j == NULL) {
        return;
    }
    j->schema_version = AC3DS_JOURNAL_SCHEMA_VERSION;
    j->mode = mode;
    copy_str(j->target_exe_sha256, sizeof(j->target_exe_sha256), AC3DS_TARGET_EXE_SHA256);
    j->entries = storage;
    j->count = 0;
    j->capacity = capacity;
}

int ac3ds_journal_add(ac3ds_journal_t *j,
                      const char *relpath,
                      uint64_t expected_size,
                      const char *expected_sha256) {
    if (j == NULL || j->entries == NULL || j->count >= j->capacity) {
        return -1;
    }
    if (!ac3ds_is_valid_relpath(relpath) || strlen(relpath) >= AC3DS_JOURNAL_MAX_PATH) {
        return -1;
    }
    if (expected_sha256 != NULL && expected_sha256[0] != '\0' &&
        strlen(expected_sha256) != (AC3DS_SHA256_HEX_SIZE - 1)) {
        return -1;
    }

    ac3ds_journal_entry_t *e = &j->entries[j->count++];
    memset(e, 0, sizeof(*e));
    copy_str(e->relpath, sizeof(e->relpath), relpath);
    e->expected_size = expected_size;
    if (expected_sha256 != NULL) {
        copy_str(e->expected_sha256, sizeof(e->expected_sha256), expected_sha256);
    }
    e->bytes_written = 0;
    e->state = AC3DS_ENTRY_PENDING;
    e->last_error[0] = '\0';
    return 0;
}

void ac3ds_journal_mark_verified(ac3ds_journal_entry_t *entry, uint64_t bytes_written) {
    if (entry == NULL) {
        return;
    }
    entry->bytes_written = bytes_written;
    entry->state = AC3DS_ENTRY_VERIFIED;
    entry->last_error[0] = '\0';
}

void ac3ds_journal_mark_error(ac3ds_journal_entry_t *entry,
                              uint64_t bytes_written,
                              const char *reason) {
    if (entry == NULL) {
        return;
    }
    entry->bytes_written = bytes_written;
    entry->state = AC3DS_ENTRY_ERROR;
    copy_str(entry->last_error, sizeof(entry->last_error), reason);
}

size_t ac3ds_journal_reset_incomplete(ac3ds_journal_t *j) {
    if (j == NULL || j->entries == NULL) {
        return 0;
    }
    size_t reset = 0;
    for (size_t i = 0; i < j->count; i++) {
        if (j->entries[i].state == AC3DS_ENTRY_ERROR ||
            j->entries[i].state == AC3DS_ENTRY_STAGING) {
            j->entries[i].state = AC3DS_ENTRY_PENDING;
            j->entries[i].bytes_written = 0;
            j->entries[i].last_error[0] = '\0';
            reset++;
        }
    }
    return reset;
}

size_t ac3ds_journal_count_state(const ac3ds_journal_t *j, ac3ds_entry_state_t state) {
    if (j == NULL || j->entries == NULL) {
        return 0;
    }
    size_t n = 0;
    for (size_t i = 0; i < j->count; i++) {
        if (j->entries[i].state == state) {
            n++;
        }
    }
    return n;
}

static void write_json_string(FILE *fp, const char *s) {
    fputc('"', fp);
    for (const char *p = s; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '"' || c == '\\') {
            fputc('\\', fp);
            fputc((int)c, fp);
        } else if (c == '\n') {
            fputs("\\n", fp);
        } else if (c == '\r') {
            fputs("\\r", fp);
        } else if (c == '\t') {
            fputs("\\t", fp);
        } else if (c < 0x20u) {
            fprintf(fp, "\\u%04x", (unsigned)c);
        } else {
            fputc((int)c, fp);
        }
    }
    fputc('"', fp);
}

int ac3ds_journal_save_atomic(const ac3ds_journal_t *j, const char *path) {
    if (j == NULL || path == NULL || path[0] == '\0') {
        return -1;
    }

    size_t path_len = strlen(path);
    if (path_len + 5 > AC3DS_JOURNAL_MAX_PATH * 2) {
        return -1;
    }

    char tmp_path[AC3DS_JOURNAL_MAX_PATH * 2];
    int wn = snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
    if (wn < 0 || (size_t)wn >= sizeof(tmp_path)) {
        return -1;
    }

    FILE *fp = fopen(tmp_path, "wb");
    if (fp == NULL) {
        return -1;
    }

    fprintf(fp, "{\n");
    fprintf(fp, "  \"schema_version\": %u,\n", (unsigned)j->schema_version);
    fprintf(fp, "  \"mode\": \"%s\",\n", (j->mode == AC3DS_INSTALL_MOVE) ? "move" : "copy");
    fputs("  \"target_exe_sha256\": ", fp);
    write_json_string(fp, j->target_exe_sha256);
    fputs(",\n  \"entries\": [\n", fp);

    for (size_t i = 0; i < j->count; i++) {
        const ac3ds_journal_entry_t *e = &j->entries[i];
        fputs("    {\"relpath\": ", fp);
        write_json_string(fp, e->relpath);
        fprintf(fp, ", \"expected_size\": %llu, \"expected_sha256\": ",
                (unsigned long long)e->expected_size);
        write_json_string(fp, e->expected_sha256);
        fprintf(fp, ", \"bytes_written\": %llu, \"state\": ",
                (unsigned long long)e->bytes_written);
        write_json_string(fp, ac3ds_entry_state_name(e->state));
        fputs(", \"last_error\": ", fp);
        write_json_string(fp, e->last_error);
        fprintf(fp, "}%s\n", (i + 1 < j->count) ? "," : "");
    }

    fputs("  ]\n}\n", fp);

    if (fflush(fp) != 0 || ferror(fp)) {
        fclose(fp);
        remove(tmp_path);
        return -1;
    }
    if (fclose(fp) != 0) {
        remove(tmp_path);
        return -1;
    }

    /* Replace target atomically (remove first for FAT32/newlib compatibility on 3DS). */
    remove(path);
    if (rename(tmp_path, path) != 0) {
        remove(tmp_path);
        return -1;
    }
    return 0;
}

/* --- Minimal strict JSON parser for journal schema v1 --- */

typedef struct json_cursor {
    const char *p;
} json_cursor_t;

static void skip_ws(json_cursor_t *c) {
    while (*c->p != '\0' && isspace((unsigned char)*c->p)) {
        c->p++;
    }
}

static bool expect_char(json_cursor_t *c, char ch) {
    skip_ws(c);
    if (*c->p != ch) {
        return false;
    }
    c->p++;
    return true;
}

static bool parse_json_string(json_cursor_t *c, char *out, size_t out_size) {
    skip_ws(c);
    if (*c->p != '"') {
        return false;
    }
    c->p++;
    size_t len = 0;
    while (*c->p != '\0' && *c->p != '"') {
        char ch = *c->p++;
        if (ch == '\\') {
            char esc = *c->p++;
            switch (esc) {
                case '"':  ch = '"';  break;
                case '\\': ch = '\\'; break;
                case '/':  ch = '/';  break;
                case 'n':  ch = '\n'; break;
                case 'r':  ch = '\r'; break;
                case 't':  ch = '\t'; break;
                default:   return false;
            }
        }
        if (len + 1 >= out_size) {
            return false;
        }
        out[len++] = ch;
    }
    if (*c->p != '"') {
        return false;
    }
    c->p++;
    out[len] = '\0';
    return true;
}

static bool parse_json_u64(json_cursor_t *c, uint64_t *out) {
    skip_ws(c);
    if (!isdigit((unsigned char)*c->p)) {
        return false;
    }
    uint64_t val = 0;
    while (isdigit((unsigned char)*c->p)) {
        uint64_t d = (uint64_t)(*c->p - '0');
        if (val > (UINT64_MAX - d) / 10ULL) {
            return false;
        }
        val = val * 10ULL + d;
        c->p++;
    }
    *out = val;
    return true;
}

static bool parse_entry_object(json_cursor_t *c, ac3ds_journal_entry_t *e) {
    memset(e, 0, sizeof(*e));
    if (!expect_char(c, '{')) {
        return false;
    }

    char key[64];
    char state_s[32];
    bool has_relpath = false;
    bool has_state = false;

    for (;;) {
        skip_ws(c);
        if (*c->p == '}') {
            c->p++;
            break;
        }
        if (!parse_json_string(c, key, sizeof(key)) || !expect_char(c, ':')) {
            return false;
        }
        if (strcmp(key, "relpath") == 0) {
            if (!parse_json_string(c, e->relpath, sizeof(e->relpath))) {
                return false;
            }
            if (!ac3ds_is_valid_relpath(e->relpath)) {
                return false;
            }
            has_relpath = true;
        } else if (strcmp(key, "expected_size") == 0) {
            if (!parse_json_u64(c, &e->expected_size)) {
                return false;
            }
        } else if (strcmp(key, "expected_sha256") == 0) {
            if (!parse_json_string(c, e->expected_sha256, sizeof(e->expected_sha256))) {
                return false;
            }
        } else if (strcmp(key, "bytes_written") == 0) {
            if (!parse_json_u64(c, &e->bytes_written)) {
                return false;
            }
        } else if (strcmp(key, "state") == 0) {
            if (!parse_json_string(c, state_s, sizeof(state_s)) ||
                !parse_state(state_s, &e->state)) {
                return false;
            }
            has_state = true;
        } else if (strcmp(key, "last_error") == 0) {
            if (!parse_json_string(c, e->last_error, sizeof(e->last_error))) {
                return false;
            }
        } else {
            return false;
        }

        skip_ws(c);
        if (*c->p == ',') {
            c->p++;
        } else if (*c->p == '}') {
            c->p++;
            break;
        } else {
            return false;
        }
    }

    return has_relpath && has_state;
}

int ac3ds_journal_load(ac3ds_journal_t *j,
                       const char *path,
                       ac3ds_journal_entry_t *storage,
                       size_t capacity) {
    if (j == NULL || path == NULL || storage == NULL) {
        return -1;
    }

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return -1;
    }

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long fsize = ftell(fp);
    if (fsize <= 0 || fsize > (2 * 1024 * 1024)) {
        fclose(fp);
        return -1;
    }
    if (fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }

    char *buf = (char *)malloc((size_t)fsize + 1);
    if (buf == NULL) {
        fclose(fp);
        return -1;
    }
    size_t nread = fread(buf, 1, (size_t)fsize, fp);
    fclose(fp);
    if (nread != (size_t)fsize) {
        free(buf);
        return -1;
    }
    buf[nread] = '\0';

    ac3ds_journal_init(j, AC3DS_INSTALL_COPY, storage, capacity);
    j->schema_version = 0;

    json_cursor_t c = {buf};
    bool ok = expect_char(&c, '{');
    char key[64];
    char str_val[AC3DS_SHA256_HEX_SIZE];
    uint64_t num_val = 0;

    while (ok) {
        skip_ws(&c);
        if (*c.p == '}') {
            c.p++;
            break;
        }
        if (!parse_json_string(&c, key, sizeof(key)) || !expect_char(&c, ':')) {
            ok = false;
            break;
        }
        if (strcmp(key, "schema_version") == 0) {
            if (!parse_json_u64(&c, &num_val) || num_val != AC3DS_JOURNAL_SCHEMA_VERSION) {
                ok = false;
                break;
            }
            j->schema_version = (uint32_t)num_val;
        } else if (strcmp(key, "mode") == 0) {
            if (!parse_json_string(&c, str_val, sizeof(str_val))) {
                ok = false;
                break;
            }
            if (strcmp(str_val, "copy") == 0) {
                j->mode = AC3DS_INSTALL_COPY;
            } else if (strcmp(str_val, "move") == 0) {
                j->mode = AC3DS_INSTALL_MOVE;
            } else {
                ok = false;
                break;
            }
        } else if (strcmp(key, "target_exe_sha256") == 0) {
            if (!parse_json_string(&c, j->target_exe_sha256, sizeof(j->target_exe_sha256))) {
                ok = false;
                break;
            }
        } else if (strcmp(key, "entries") == 0) {
            if (!expect_char(&c, '[')) {
                ok = false;
                break;
            }
            skip_ws(&c);
            if (*c.p == ']') {
                c.p++;
            } else {
                for (;;) {
                    if (j->count >= j->capacity ||
                        !parse_entry_object(&c, &j->entries[j->count])) {
                        ok = false;
                        break;
                    }
                    j->count++;
                    skip_ws(&c);
                    if (*c.p == ',') {
                        c.p++;
                    } else if (*c.p == ']') {
                        c.p++;
                        break;
                    } else {
                        ok = false;
                        break;
                    }
                }
            }
        } else {
            ok = false;
            break;
        }

        if (!ok) {
            break;
        }
        skip_ws(&c);
        if (*c.p == ',') {
            c.p++;
        } else if (*c.p == '}') {
            c.p++;
            break;
        } else {
            ok = false;
            break;
        }
    }

    skip_ws(&c);
    if (!ok || *c.p != '\0' || j->schema_version != AC3DS_JOURNAL_SCHEMA_VERSION) {
        free(buf);
        return -1;
    }

    free(buf);
    return 0;
}
