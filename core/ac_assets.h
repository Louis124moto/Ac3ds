/* Decoders for the engine resources needed to draw a map cell: static meshes, textures,
 * materials and entity placements. Ported from Banned445/AC1-Movement-Rewritten (MIT). */
#ifndef AC_ASSETS_H
#define AC_ASSETS_H
#include "ac_forge.h"

#define AC_VERTEX_STRIDE 24
#define AC_SKINNED_STRIDE 32
/* position s16 xyzw, normal u8x4 at 8, uv s16x2 at 20 in both layouts */
#define AC_SKINNED_SCALE_W 128 /* skinned positions are s16 / 2048 m: 128 * 3.81481368e-6 */
#define AC_MAX_SECTIONS 256
#define AC_MAX_BATCH_VERTS 0xFFFFu

typedef struct {
    uint32_t first, tris, material, base; /* indices are relative to vertex `base` */
} ac_section;

/* Views into the payload. */
typedef struct {
    const uint8_t *vertices, *indices; /* little-endian */
    uint32_t stride;                   /* AC_VERTEX_STRIDE or AC_SKINNED_STRIDE (drawn in bind pose) */
    uint32_t index_size;               /* 2, or 4 when there are more vertices than u16 can address */
    uint32_t nverts, nindices, nsections;
    ac_section sections[AC_MAX_SECTIONS];
} ac_mesh;

ac_err ac_mesh_parse(const uint8_t *d, size_t n, ac_mesh *m);

/* A mesh as the GPU draws it: u16 indices, patched position scale. Meshes with more than 65535 vertices are
 * cut into several sections, each with its own vertex range. Buffers are malloc'd. */
typedef struct {
    uint8_t *vertices;
    uint16_t *indices;
    uint32_t stride, nverts, nindices, nsections;
    ac_section *sections;
} ac_draw_mesh;
ac_err ac_mesh_batch(const ac_mesh *m, uint32_t max_verts, ac_draw_mesh *out);
void ac_draw_mesh_free(ac_draw_mesh *d);

typedef struct {
    uint32_t width, height, mips;
    int bc3;
    const uint8_t *blocks; /* mip chain, largest first */
} ac_texture;

ac_err ac_texture_parse(const uint8_t *d, size_t n, ac_texture *t);

/* Output of the PICA200 conversion: 8x8 Morton tiles, first memory row = first image row. */
typedef struct {
    uint16_t width, height;
    int rgba4; /* 0: RGB565, 1: RGBA4 */
} ac_tiled_info;

/* Picks the largest mip not exceeding max_dim and converts it. `out` may be NULL to query the size. */
ac_err ac_texture_to_pica(const ac_texture *t, uint32_t max_dim, uint16_t *out, ac_tiled_info *info);

/* Material -> TextureSet -> "Diffuse" TextureMapSpec -> TextureMap id (0 if not resolvable in `p`). */
uint32_t ac_material_diffuse(ac_pack *p, ac_pack *shared, uint32_t material_id);

typedef struct {
    float m[16];       /* column-major; translation in m[12..14]; game space is Z-up */
    uint32_t mesh[4];  /* mesh resource ids by level of detail, 0 = empty */
    float distance[4]; /* each level is used up to this distance */
} ac_object;

typedef struct {
    ac_object *objects;
    uint32_t count, cap;
    uint32_t entities, without_visual, unsupported;
} ac_scene;

/* Column-major placement of an entity body; 0 when the body has none. */
int ac_entity_placement(const uint8_t *body, size_t n, float m[16]);
/* Calls `fn` for every Entity and every inline member of an EntityGroup. */
typedef ac_err (*ac_entity_fn)(void *ctx, const uint8_t *body, size_t n);
ac_err ac_for_each_entity(ac_pack *p, ac_entity_fn fn, void *ctx);

ac_err ac_scene_load(ac_scene *s, ac_pack *p);
void ac_scene_free(ac_scene *s);
uint32_t ac_object_lod(const ac_object *o, float distance); /* mesh id, 0 = draw nothing */
#endif
