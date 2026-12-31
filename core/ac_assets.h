/* Decoders for the engine resources needed to draw a map cell: static meshes, textures,
 * materials and entity placements. Ported from Banned445/AC1-Movement-Rewritten (MIT). */
#ifndef AC_ASSETS_H
#define AC_ASSETS_H
#include "ac_forge.h"

#define AC_VERTEX_STRIDE 24
#define AC_MAX_SECTIONS 64

typedef struct {
    uint32_t first, tris, material;
} ac_section;

/* Views into the payload: vertices and indices are already in a layout PICA200 can fetch. */
typedef struct {
    const uint8_t *vertices, *indices; /* 24-byte vertices, little-endian u16 indices */
    uint32_t nverts, nindices, nsections;
    ac_section sections[AC_MAX_SECTIONS];
} ac_mesh;

ac_err ac_mesh_parse(const uint8_t *d, size_t n, ac_mesh *m);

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
