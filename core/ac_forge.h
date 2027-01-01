/* `.forge` (version 25) archive reader with chunk-level random access.
 * Format knowledge from Banned445/AC1-Movement-Rewritten (MIT). */
#ifndef AC_FORGE_H
#define AC_FORGE_H
#include "ac_common.h"

typedef struct {
    uint64_t offset;
    uint32_t id, size;
    uint32_t name; /* offset into ac_forge.names */
} ac_entry;

typedef struct {
    ac_io io;
    ac_entry *entries;
    uint32_t count;
    char *names;
    size_t names_len;
} ac_forge;

ac_err ac_forge_open(ac_forge *f, ac_io io);
void ac_forge_close(ac_forge *f);
static inline const char *ac_forge_name(const ac_forge *f, uint32_t i) { return f->names + f->entries[i].name; }
int ac_forge_find(const ac_forge *f, const char *name); /* -1 when absent */

/* One compressed container: only the chunk table and a few decoded chunks stay in memory.
 * Several slots matter: entities and the objects they reference live far apart. */
#define AC_CACHE_SLOTS 4
typedef struct {
    uint32_t raw_at;  /* offset in the decompressed stream */
    uint64_t file_at; /* offset of the chunk's u32 checksum */
    uint32_t raw, packed;
} ac_chunk;

typedef struct {
    const ac_io *io;
    ac_chunk *chunks;
    uint32_t nchunks, total;
    uint64_t end; /* file offset just past the container */
    struct { uint8_t *data; uint32_t chunk, used; } slot[AC_CACHE_SLOTS]; /* chunk UINT32_MAX: empty */
    uint8_t *scratch;
    uint32_t cache_cap, scratch_cap, clock;
    uint32_t decodes; /* chunks decompressed so far */
} ac_container;

ac_err ac_container_open(ac_container *c, const ac_io *io, uint64_t off);
ac_err ac_container_read(ac_container *c, uint32_t at, void *dst, uint32_t n);
void ac_container_close(ac_container *c);

typedef struct {
    uint32_t id, class_hash;
    uint32_t at, size;                 /* whole record in the data stream */
    uint32_t payload_at, payload_size; /* payload = last payload_size bytes of the record */
    char name[64];                     /* truncated if longer */
} ac_resource;

/* A stored file holding serialized engine objects. */
struct ac_library;
typedef struct {
    ac_container data;
    ac_resource *res;
    uint32_t *by_id; /* indices into res sorted by id */
    uint32_t count;
    struct ac_library *library; /* where ids missing here are looked up; may be NULL */
} ac_pack;

ac_err ac_pack_open(ac_pack *p, const ac_forge *f, uint32_t entry); /* AC_E_UNSUPPORTED: not a pack */
void ac_pack_close(ac_pack *p);
const ac_resource *ac_pack_by_id(const ac_pack *p, uint32_t id);
/* Returns a malloc'd payload (caller frees) or NULL with *err set. */
uint8_t *ac_pack_load(ac_pack *p, const ac_resource *r, ac_err *err);

/* Objects are referenced by id across stored files. The library indexes every file's table of contents (on the
 * first miss) and reads single records, without opening the other files as packs. */
#define AC_LIB_OPEN 4
#define AC_LIB_RESOURCES 8
typedef struct { uint32_t id, entry, at, size; } ac_ref;
typedef struct ac_library {
    const ac_forge *f;
    ac_ref *refs; /* sorted by id */
    uint32_t count, cap;
    int built;
    void (*progress)(uint32_t done, uint32_t total); /* while indexing; may be NULL */
    struct { ac_pack pack; uint32_t entry, used; } open[AC_LIB_OPEN];
    ac_resource res[AC_LIB_RESOURCES]; /* a result stays valid for the next AC_LIB_RESOURCES - 1 lookups */
    uint32_t next, clock, found;
} ac_library;

void ac_library_init(ac_library *l, const ac_forge *f);
void ac_library_close(ac_library *l);
/* `p`'s own resource, else one from its library. Load it from *owner before the next lookups. */
const ac_resource *ac_pack_resolve(ac_pack *p, uint32_t id, ac_pack **owner);

/* Verify every chunk checksum and decode of one stored file. */
ac_err ac_forge_verify_entry(const ac_forge *f, uint32_t entry);
#endif
