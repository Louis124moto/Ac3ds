#include "ac_forge.h"
#include <stdlib.h>

#define FILEDATA_HEADER 0x1B8u
#define CONTAINER_MAGIC 0x1004FA9957FBAA33ull
#define NAME_RECORD 0xBCu
#define MAX_ENTRIES 500000u
#define MAX_STREAM (256u << 20)
#define BATCH 256u

static ac_err rd(const ac_io *io, uint64_t off, void *dst, size_t n) {
    if (off > io->size || n > io->size - off) return AC_E_IO;
    return io->read(io->ctx, off, dst, n) ? AC_E_IO : AC_OK;
}

#define TRY(x) do { ac_err e_ = (x); if (e_ != AC_OK) { err = e_; goto fail; } } while (0)

ac_err ac_forge_open(ac_forge *f, ac_io io) {
    uint8_t h[0x30], *idx = NULL, *names = NULL;
    ac_err err = AC_OK;
    size_t names_cap = 0;
    uint32_t cap = 0, blocks = 0;
    memset(f, 0, sizeof *f);
    f->io = io;

    TRY(rd(&io, 0, h, 0x1D));
    if (memcmp(h, "scimitar\0", 9)) return AC_E_FORMAT;
    if (ac_rd32(h + 9) != 25) return AC_E_UNSUPPORTED;
    TRY(rd(&io, ac_rd64(h + 0x0D), h, 0x28));
    uint64_t block = ac_rd64(h + 0x20);

    idx = malloc(16 * BATCH);
    names = malloc(NAME_RECORD * BATCH);
    if (!idx || !names) { err = AC_E_NOMEM; goto fail; }

    while (block != 0 && block != UINT64_MAX) {
        if (++blocks > 100000) { err = AC_E_FORMAT; goto fail; } /* cyclic chain */
        TRY(rd(&io, block, h, 0x30));
        int32_t count = (int32_t)ac_rd32(h);
        uint64_t index_off = ac_rd64(h + 8), next = ac_rd64(h + 0x10), names_off = ac_rd64(h + 0x20);
        for (int32_t done = 0; done < count;) {
            uint32_t n = (uint32_t)(count - done) < BATCH ? (uint32_t)(count - done) : BATCH;
            if (f->count + n > MAX_ENTRIES) { err = AC_E_FORMAT; goto fail; }
            TRY(rd(&io, index_off + 16ull * done, idx, 16 * n));
            TRY(rd(&io, names_off + (uint64_t)NAME_RECORD * done, names, NAME_RECORD * n));
            if (f->count + n > cap) {
                cap = (f->count + n) * 2;
                ac_entry *g = realloc(f->entries, cap * sizeof *g);
                if (!g) { err = AC_E_NOMEM; goto fail; }
                f->entries = g;
            }
            if (f->names_len + 129u * n > names_cap) {
                names_cap = (f->names_len + 129u * n) * 2;
                char *g = realloc(f->names, names_cap);
                if (!g) { err = AC_E_NOMEM; goto fail; }
                f->names = g;
            }
            for (uint32_t i = 0; i < n; i++) {
                const uint8_t *raw = names + NAME_RECORD * i + 0x2C;
                const uint8_t *nul = memchr(raw, 0, 128);
                size_t len = nul ? (size_t)(nul - raw) : 128;
                ac_entry *e = &f->entries[f->count++];
                e->offset = ac_rd64(idx + 16 * i);
                e->id = ac_rd32(idx + 16 * i + 8);
                e->size = ac_rd32(idx + 16 * i + 12);
                e->name = (uint32_t)f->names_len;
                memcpy(f->names + f->names_len, raw, len);
                f->names[f->names_len + len] = 0;
                f->names_len += len + 1;
            }
            done += (int32_t)n;
        }
        block = next;
    }
    free(idx);
    free(names);
    return AC_OK;
fail:
    free(idx);
    free(names);
    ac_forge_close(f);
    return err;
}

void ac_forge_close(ac_forge *f) {
    free(f->entries);
    free(f->names);
    memset(f, 0, sizeof *f);
}

int ac_forge_find(const ac_forge *f, const char *name) {
    for (uint32_t i = 0; i < f->count; i++)
        if (!strcmp(ac_forge_name(f, i), name)) return (int)i;
    return -1;
}

ac_err ac_container_open(ac_container *c, const ac_io *io, uint64_t off) {
    uint8_t h[17], *table = NULL;
    ac_err err = AC_OK;
    memset(c, 0, sizeof *c);
    c->io = io;
    for (int i = 0; i < AC_CACHE_SLOTS; i++) c->slot[i].chunk = UINT32_MAX;
    TRY(rd(io, off, h, 17));
    if (ac_rd64(h) != CONTAINER_MAGIC) return AC_E_FORMAT;
    if (h[10] > 1) return AC_E_UNSUPPORTED; /* codec: only LZO1X variants */
    uint32_t n = ac_rd16(h + 15);
    table = malloc(n ? 4 * n : 1);
    c->chunks = malloc((n ? n : 1) * sizeof *c->chunks);
    if (!table || !c->chunks) { err = AC_E_NOMEM; goto fail; }
    TRY(rd(io, off + 17, table, 4 * n));
    uint64_t pos = off + 17 + 4ull * n;
    uint64_t total = 0;
    for (uint32_t i = 0; i < n; i++) {
        ac_chunk *k = &c->chunks[i];
        k->raw = ac_rd16(table + 4 * i);
        k->packed = ac_rd16(table + 4 * i + 2);
        k->raw_at = (uint32_t)total;
        k->file_at = pos;
        total += k->raw;
        pos += 4ull + k->packed;
        if (k->raw > c->cache_cap) c->cache_cap = k->raw;
        if (k->packed > c->scratch_cap) c->scratch_cap = k->packed;
    }
    if (total > MAX_STREAM || pos > io->size) { err = AC_E_FORMAT; goto fail; }
    c->nchunks = n;
    c->total = (uint32_t)total;
    c->end = pos;
    c->scratch = malloc(c->scratch_cap + 4u);
    if (!c->scratch) { err = AC_E_NOMEM; goto fail; }
    free(table);
    return AC_OK;
fail:
    free(table);
    ac_container_close(c);
    return err;
}

void ac_container_close(ac_container *c) {
    free(c->chunks);
    for (int i = 0; i < AC_CACHE_SLOTS; i++) free(c->slot[i].data);
    free(c->scratch);
    memset(c, 0, sizeof *c);
}

static ac_err load_chunk(ac_container *c, uint32_t i, const uint8_t **out) {
    const ac_chunk *k = &c->chunks[i];
    int victim = 0;
    for (int s = 0; s < AC_CACHE_SLOTS; s++) {
        if (c->slot[s].chunk == i) {
            c->slot[s].used = ++c->clock;
            *out = c->slot[s].data;
            return AC_OK;
        }
        if (c->slot[s].used < c->slot[victim].used) victim = s;
    }
    if (!c->slot[victim].data) { /* slots are allocated on first use */
        c->slot[victim].data = malloc(c->cache_cap ? c->cache_cap : 1);
        if (!c->slot[victim].data) return AC_E_NOMEM;
    }
    uint8_t *dst = c->slot[victim].data;
    c->slot[victim].chunk = UINT32_MAX;
    ac_err e = rd(c->io, k->file_at, c->scratch, k->packed + 4u);
    if (e) return e;
    if (ac_adler32_init0(c->scratch + 4, k->packed) != ac_rd32(c->scratch)) return AC_E_CHECKSUM;
    if (k->packed == k->raw) memcpy(dst, c->scratch + 4, k->raw); /* stored */
    else if ((e = ac_lzo1x(c->scratch + 4, k->packed, dst, k->raw))) return e;
    c->slot[victim].chunk = i;
    c->slot[victim].used = ++c->clock;
    c->decodes++;
    *out = dst;
    return AC_OK;
}

ac_err ac_container_read(ac_container *c, uint32_t at, void *dst, uint32_t n) {
    uint8_t *out = dst;
    if (at > c->total || n > c->total - at) return AC_E_FORMAT;
    if (!n) return AC_OK;
    uint32_t lo = 0, hi = c->nchunks - 1;
    while (lo < hi) { /* last chunk starting at or before `at` */
        uint32_t mid = (lo + hi + 1) / 2;
        if (c->chunks[mid].raw_at <= at) lo = mid; else hi = mid - 1;
    }
    while (n) {
        if (lo >= c->nchunks) return AC_E_FORMAT;
        const ac_chunk *k = &c->chunks[lo];
        uint32_t skip = at - k->raw_at;
        uint32_t take = k->raw - skip < n ? k->raw - skip : n;
        if (take) {
            const uint8_t *data;
            ac_err e = load_chunk(c, lo, &data);
            if (e) return e;
            memcpy(out, data + skip, take);
            out += take;
            at += take;
            n -= take;
        }
        lo++;
    }
    return AC_OK;
}

/* qsort has no context argument, so sort (id, index) pairs. */
typedef struct { uint32_t id, i; } id_pair;
static int cmp_pair(const void *a, const void *b) {
    const id_pair *x = a, *y = b;
    return x->id < y->id ? -1 : x->id > y->id;
}

ac_err ac_pack_open(ac_pack *p, const ac_forge *f, uint32_t entry) {
    ac_container toc;
    uint8_t h[8], *t = NULL;
    id_pair *pairs = NULL;
    ac_err err = AC_OK;
    memset(p, 0, sizeof *p);
    memset(&toc, 0, sizeof toc);
    if (entry >= f->count) return AC_E_FORMAT;
    uint64_t start = f->entries[entry].offset + FILEDATA_HEADER;
    TRY(rd(&f->io, start, h, 8));
    if (ac_rd64(h) != CONTAINER_MAGIC) return AC_E_UNSUPPORTED;
    TRY(ac_container_open(&toc, &f->io, start));
    TRY(ac_container_open(&p->data, &f->io, toc.end));
    if (toc.total < 2) { err = AC_E_FORMAT; goto fail; }
    t = malloc(toc.total);
    if (!t) { err = AC_E_NOMEM; goto fail; }
    TRY(ac_container_read(&toc, 0, t, toc.total));
    uint32_t n = ac_rd16(t);
    if (toc.total != 2 + 8 * n) { err = AC_E_FORMAT; goto fail; }
    p->res = calloc(n ? n : 1, sizeof *p->res);
    p->by_id = malloc((n ? n : 1) * sizeof *p->by_id);
    pairs = malloc((n ? n : 1) * sizeof *pairs);
    if (!p->res || !p->by_id || !pairs) { err = AC_E_NOMEM; goto fail; }
    uint32_t at = 0;
    for (uint32_t i = 0; i < n; i++) {
        ac_resource *r = &p->res[i];
        uint8_t rh[12];
        r->id = ac_rd32(t + 2 + 8 * i);
        r->size = ac_rd32(t + 6 + 8 * i);
        r->at = at;
        if (r->size < 12 || r->size > p->data.total - at) { err = AC_E_FORMAT; goto fail; }
        TRY(ac_container_read(&p->data, at, rh, 12));
        r->class_hash = ac_rd32(rh);
        r->payload_size = ac_rd32(rh + 4);
        uint32_t nl = ac_rd32(rh + 8);
        if (r->payload_size > r->size || nl > r->size - 12) { err = AC_E_FORMAT; goto fail; }
        r->payload_at = at + r->size - r->payload_size;
        uint32_t keep = nl < sizeof r->name - 1 ? nl : (uint32_t)sizeof r->name - 1;
        TRY(ac_container_read(&p->data, at + 12, r->name, keep));
        r->name[keep] = 0;
        pairs[i].id = r->id;
        pairs[i].i = i;
        at += r->size;
    }
    if (at != p->data.total) { err = AC_E_FORMAT; goto fail; }
    qsort(pairs, n, sizeof *pairs, cmp_pair);
    for (uint32_t i = 0; i < n; i++) p->by_id[i] = pairs[i].i;
    p->count = n;
    free(pairs);
    free(t);
    ac_container_close(&toc);
    return AC_OK;
fail:
    free(pairs);
    free(t);
    ac_container_close(&toc);
    ac_pack_close(p);
    return err;
}

void ac_pack_close(ac_pack *p) {
    ac_container_close(&p->data);
    free(p->res);
    free(p->by_id);
    memset(p, 0, sizeof *p);
}

const ac_resource *ac_pack_by_id(const ac_pack *p, uint32_t id) {
    uint32_t lo = 0, hi = p->count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        const ac_resource *r = &p->res[p->by_id[mid]];
        if (r->id == id) return r;
        if (r->id < id) lo = mid + 1; else hi = mid;
    }
    return NULL;
}

uint8_t *ac_pack_load(ac_pack *p, const ac_resource *r, ac_err *err) {
    uint8_t *b = malloc(r->payload_size ? r->payload_size : 1);
    ac_err e = b ? ac_container_read(&p->data, r->payload_at, b, r->payload_size) : AC_E_NOMEM;
    if (e) { free(b); b = NULL; }
    if (err) *err = e;
    return b;
}

/* ---- library ------------------------------------------------------------------------------ */

#define MAX_REFS (1u << 20)

void ac_library_init(ac_library *l, const ac_forge *f) {
    memset(l, 0, sizeof *l);
    l->f = f;
    for (int i = 0; i < AC_LIB_OPEN; i++) l->open[i].entry = UINT32_MAX;
}

void ac_library_close(ac_library *l) {
    for (int i = 0; i < AC_LIB_OPEN; i++) ac_pack_close(&l->open[i].pack);
    free(l->refs);
    ac_library_init(l, l->f);
}

/* Adds one stored file's table of contents. Files that are not packs or are damaged are skipped. */
static void index_entry(ac_library *l, uint32_t entry) {
    const ac_forge *f = l->f;
    uint8_t h[8], *t = NULL;
    ac_container toc;
    uint64_t start = f->entries[entry].offset + FILEDATA_HEADER;
    if (rd(&f->io, start, h, 8) || ac_rd64(h) != CONTAINER_MAGIC || ac_container_open(&toc, &f->io, start)) return;
    uint32_t n = 0;
    if (toc.total >= 2 && (t = malloc(toc.total)) && !ac_container_read(&toc, 0, t, toc.total)) n = ac_rd16(t);
    if (t && n && toc.total == 2 + 8 * n && l->count + n <= MAX_REFS) {
        if (l->count + n > l->cap) {
            uint32_t cap = (l->count + n) * 2;
            ac_ref *g = realloc(l->refs, cap * sizeof *g);
            if (g) l->refs = g, l->cap = cap;
        }
        if (l->count + n <= l->cap) {
            uint64_t at = 0;
            for (uint32_t i = 0; i < n; i++) {
                uint32_t size = ac_rd32(t + 6 + 8 * i);
                if (size < 12 || at + size > MAX_STREAM) break;
                l->refs[l->count++] = (ac_ref){ac_rd32(t + 2 + 8 * i), entry, (uint32_t)at, size};
                at += size;
            }
        }
    }
    free(t);
    ac_container_close(&toc);
}

static int cmp_ref(const void *a, const void *b) {
    const ac_ref *x = a, *y = b;
    if (x->id != y->id) return x->id < y->id ? -1 : 1;
    return x->entry < y->entry ? -1 : x->entry > y->entry;
}

static ac_pack *library_pack(ac_library *l, uint32_t entry) {
    int victim = 0;
    for (int i = 0; i < AC_LIB_OPEN; i++) {
        if (l->open[i].entry == entry) {
            l->open[i].used = ++l->clock;
            return &l->open[i].pack;
        }
        if (l->open[i].used < l->open[victim].used) victim = i;
    }
    const ac_forge *f = l->f;
    ac_pack *p = &l->open[victim].pack;
    ac_container toc;
    ac_pack_close(p);
    l->open[victim].entry = UINT32_MAX;
    if (ac_container_open(&toc, &f->io, f->entries[entry].offset + FILEDATA_HEADER)) return NULL;
    uint64_t data = toc.end;
    ac_container_close(&toc);
    if (ac_container_open(&p->data, &f->io, data)) return NULL;
    l->open[victim].entry = entry;
    l->open[victim].used = ++l->clock;
    return p;
}

static const ac_resource *library_find(ac_library *l, uint32_t id, ac_pack **owner) {
    if (!l->built) {
        for (uint32_t i = 0; i < l->f->count; i++) {
            if (l->progress && !(i & 15)) l->progress(i, l->f->count);
            index_entry(l, i);
        }
        if (l->count) qsort(l->refs, l->count, sizeof *l->refs, cmp_ref);
        l->built = 1;
    }
    uint32_t lo = 0, hi = l->count;
    while (lo < hi) { /* first record with this id */
        uint32_t mid = lo + (hi - lo) / 2;
        if (l->refs[mid].id < id) lo = mid + 1; else hi = mid;
    }
    if (lo == l->count || l->refs[lo].id != id) return NULL;
    const ac_ref *ref = &l->refs[lo];
    ac_pack *p = library_pack(l, ref->entry);
    uint8_t rh[12];
    if (!p || ref->size > p->data.total || ref->at > p->data.total - ref->size ||
        ac_container_read(&p->data, ref->at, rh, 12))
        return NULL;
    ac_resource *r = &l->res[l->next++ % AC_LIB_RESOURCES];
    r->id = id;
    r->at = ref->at;
    r->size = ref->size;
    r->class_hash = ac_rd32(rh);
    r->payload_size = ac_rd32(rh + 4);
    uint32_t nl = ac_rd32(rh + 8);
    if (r->payload_size > r->size || nl > r->size - 12) return NULL;
    r->payload_at = r->at + r->size - r->payload_size;
    uint32_t keep = nl < sizeof r->name - 1 ? nl : (uint32_t)sizeof r->name - 1;
    if (ac_container_read(&p->data, r->at + 12, r->name, keep)) return NULL;
    r->name[keep] = 0;
    l->found++;
    *owner = p;
    return r;
}

const ac_resource *ac_pack_resolve(ac_pack *p, uint32_t id, ac_pack **owner) {
    *owner = p;
    const ac_resource *r = ac_pack_by_id(p, id);
    if (!r && id && p->library) r = library_find(p->library, id, owner);
    return r;
}

ac_err ac_forge_verify_entry(const ac_forge *f, uint32_t entry) {
    uint8_t h[8];
    if (entry >= f->count) return AC_E_FORMAT;
    const ac_entry *en = &f->entries[entry];
    if (en->offset > f->io.size || en->size > f->io.size - en->offset) return AC_E_IO;
    uint64_t off = en->offset + FILEDATA_HEADER;
    if (rd(&f->io, off, h, 8) || ac_rd64(h) != CONTAINER_MAGIC) return AC_OK; /* stored record */
    for (int k = 0; k < 2; k++) {
        ac_container c;
        ac_err e = ac_container_open(&c, &f->io, off);
        const uint8_t *data;
        for (uint32_t i = 0; !e && i < c.nchunks; i++) e = load_chunk(&c, i, &data);
        off = c.end;
        ac_container_close(&c);
        if (e) return e;
    }
    return AC_OK;
}
