/* citro3d renderer for static scenes. */
#include "ac_log.h"
#include "render.h"
#include <citro3d.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "vshader_shbin.h"

#define VIEW_DISTANCE 250.0f
#define MAX_DRAWS 1200u
#define LINEAR_RESERVE (3u << 20)
#define MAX_TEXTURE 256u

#define TRANSFER_FLAGS                                                                             \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |               \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

typedef struct {
    uint32_t id;
    C3D_Tex tex;
    bool ok, alpha;
} gpu_texture;

typedef struct {
    uint32_t id;
    void *vertices, *indices;
    uint32_t stride, nsections;
    ac_section *sections;
    int *texture; /* per section: index into textures, -1 = none */
    float radius;                 /* around the mesh origin */
} gpu_mesh;

static C3D_RenderTarget *target;
static DVLB_s *dvlb;
static shaderProgram_s program;
static int u_projview, u_model;
static C3D_Tex white;
static const ac_scene *cur;
static gpu_mesh *meshes;
static uint32_t nmeshes, cap_meshes;
static gpu_texture **textures;
static uint32_t ntextures, cap_textures;
static render_stats stats;

/* placeholder figure: a capsule with a marker on its front, in the game's 24-byte vertex layout */
#define SIDES 10
#define RINGS 6
typedef struct { int16_t p[4]; uint8_t n[4]; uint8_t skip[8]; int16_t uv[2]; } actor_vertex;
static actor_vertex *actor_v;
static u16 *actor_i;
static int actor_indices, actor_visible;
static float actor_pos[3], actor_dir[2];

static actor_vertex vertex(float x, float y, float z, float nx, float ny, float nz) {
    const float unit = 16384 * 3.81481368e-6f; /* w = 16384 */
    actor_vertex v = {.p = {(int16_t)lrintf(x / unit), (int16_t)lrintf(y / unit), (int16_t)lrintf(z / unit), 16384},
                      .n = {(uint8_t)lrintf((nx + 1) * 127.5f), (uint8_t)lrintf((ny + 1) * 127.5f),
                            (uint8_t)lrintf((nz + 1) * 127.5f), 0}};
    return v;
}

static bool build_actor(void) {
    /* radius, height of each ring and the normal's tilt */
    static const float ring[RINGS][3] = {{0.02f, 0.0f, -1}, {0.22f, 0.12f, -0.5f}, {0.28f, 0.45f, 0},
                                         {0.28f, 1.35f, 0}, {0.20f, 1.65f, 0.6f}, {0.02f, 1.8f, 1}};
    int nv = RINGS * SIDES + 4, ni = (RINGS - 1) * SIDES * 6 + 12;
    actor_v = linearAlloc((size_t)nv * sizeof *actor_v);
    actor_i = linearAlloc((size_t)ni * sizeof *actor_i);
    if (!actor_v || !actor_i) return false;
    int v = 0, n = 0;
    for (int r = 0; r < RINGS; r++)
        for (int k = 0; k < SIDES; k++) {
            float a = 6.2831853f * k / SIDES, flat = sqrtf(1 - ring[r][2] * ring[r][2]);
            actor_v[v++] = vertex(ring[r][0] * cosf(a), ring[r][0] * sinf(a), ring[r][1], flat * cosf(a),
                                  flat * sinf(a), ring[r][2]);
        }
    for (int r = 0; r + 1 < RINGS; r++)
        for (int k = 0; k < SIDES; k++) {
            u16 a = (u16)(r * SIDES + k), b = (u16)(r * SIDES + (k + 1) % SIDES);
            u16 c = (u16)(a + SIDES), d = (u16)(b + SIDES);
            u16 quad[6] = {a, b, d, a, d, c};
            memcpy(actor_i + n, quad, sizeof quad);
            n += 6;
        }
    u16 base = (u16)v; /* front marker: +X is forward */
    actor_v[v++] = vertex(0.50f, 0, 1.50f, 1, 0, 0);
    actor_v[v++] = vertex(0.24f, -0.12f, 1.62f, 0, -1, 0);
    actor_v[v++] = vertex(0.24f, 0.12f, 1.62f, 0, 1, 0);
    actor_v[v++] = vertex(0.24f, 0, 1.36f, 0, 0, -1);
    u16 tip[12] = {0, 1, 2, 0, 2, 3, 0, 3, 1, 1, 3, 2};
    for (int k = 0; k < 12; k++) actor_i[n++] = (u16)(base + tip[k]);
    actor_indices = n;
    GSPGPU_FlushDataCache(actor_v, (size_t)v * sizeof *actor_v);
    GSPGPU_FlushDataCache(actor_i, (size_t)n * sizeof *actor_i);
    return true;
}

void render_set_actor(float x, float y, float z, float fx, float fy, int visible) {
    actor_pos[0] = x, actor_pos[1] = y, actor_pos[2] = z;
    actor_dir[0] = fx, actor_dir[1] = fy;
    actor_visible = visible;
}

int render_init(void) {
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2)) return -1;
    target = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (!target) return -1;
    C3D_RenderTargetSetOutput(target, GFX_TOP, GFX_LEFT, TRANSFER_FLAGS);
    dvlb = DVLB_ParseFile((u32 *)vshader_shbin, vshader_shbin_size);
    if (!dvlb) return -1;
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    u_projview = shaderInstanceGetUniformLocation(program.vertexShader, "projview");
    u_model = shaderInstanceGetUniformLocation(program.vertexShader, "model");
    if (!C3D_TexInit(&white, 8, 8, GPU_RGB565)) return -1;
    memset(white.data, 0xFF, white.size);
    C3D_TexFlush(&white);
    if (!build_actor()) return -1;
    return 0;
}

void render_unload(void) {
    for (uint32_t i = 0; i < nmeshes; i++) {
        linearFree(meshes[i].vertices);
        linearFree(meshes[i].indices);
        free(meshes[i].sections);
        free(meshes[i].texture);
    }
    for (uint32_t i = 0; i < ntextures; i++) {
        if (textures[i]->ok) C3D_TexDelete(&textures[i]->tex);
        free(textures[i]);
    }
    free(meshes);
    free(textures);
    meshes = NULL;
    textures = NULL;
    nmeshes = cap_meshes = ntextures = cap_textures = 0;
    cur = NULL;
    actor_visible = 0;
    memset(&stats, 0, sizeof stats);
}

void render_clear(void) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0x000000FF, 0);
    C3D_FrameDrawOn(target);
    C3D_FrameEnd(0);
}

void render_exit(void) {
    render_unload();
    C3D_TexDelete(&white);
    linearFree(actor_v);
    linearFree(actor_i);
    shaderProgramFree(&program);
    DVLB_Free(dvlb);
    C3D_Fini();
}

const render_stats *render_get_stats(void) { return &stats; }

static void upload_texture(ac_pack *p, gpu_texture *g) {
    ac_pack *owner;
    const ac_resource *r = ac_pack_resolve(p, g->id, &owner);
    if (!r || r->class_hash != ac_crc32("TextureMap")) {
        ac_note(r ? "texture: id is not a TextureMap" : "texture: id found in no entry");
        return;
    }
    uint32_t size = r->payload_size;
    ac_err e = AC_OK;
    uint8_t *d = ac_pack_load(owner, r, &e);
    ac_texture t;
    ac_tiled_info info;
    if (d) e = ac_texture_parse(d, size, &t);
    if (d && !e) e = ac_texture_to_pica(&t, MAX_TEXTURE, NULL, &info);
    if (!d || e)
        ac_note("texture: %s", ac_strerror(e));
    else if (linearSpaceFree() <= LINEAR_RESERVE + 2u * info.width * info.height ||
             !C3D_TexInit(&g->tex, info.width, info.height, info.rgba4 ? GPU_RGBA4 : GPU_RGB565))
        ac_note("texture: out of linear memory");
    else {
        ac_texture_to_pica(&t, MAX_TEXTURE, g->tex.data, &info);
        C3D_TexFlush(&g->tex);
        C3D_TexSetFilter(&g->tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&g->tex, GPU_REPEAT, GPU_REPEAT);
        g->ok = true;
        g->alpha = info.rgba4;
    }
    free(d);
}

static int texture_for(ac_pack *p, uint32_t material) {
    uint32_t id = ac_material_diffuse(p, material);
    if (!id) return -1;
    for (uint32_t i = 0; i < ntextures; i++)
        if (textures[i]->id == id) return textures[i]->ok ? (int)i : -1;
    if (ntextures == cap_textures) {
        uint32_t cap = cap_textures ? cap_textures * 2 : 64;
        gpu_texture **n = realloc(textures, cap * sizeof *n);
        if (!n) return -1;
        textures = n;
        cap_textures = cap;
    }
    gpu_texture *g = calloc(1, sizeof *g);
    if (!g) return -1;
    g->id = id;
    upload_texture(p, g);
    textures[ntextures] = g;
    if (g->ok) stats.textures++; else stats.texture_failures++;
    ntextures++;
    return g->ok ? (int)ntextures - 1 : -1;
}

static gpu_mesh *find_mesh(uint32_t id) {
    for (uint32_t i = 0; i < nmeshes; i++)
        if (meshes[i].id == id) return &meshes[i];
    return NULL;
}

static float mesh_radius(const ac_draw_mesh *m) {
    float r2 = 0;
    for (uint32_t i = 0; i < m->nverts; i++) {
        int16_t q[4];
        memcpy(q, m->vertices + (size_t)i * m->stride, sizeof q);
        float s = fabsf((float)q[3]) * 3.81481368e-6f;
        float d = s * s * ((float)q[0] * q[0] + (float)q[1] * q[1] + (float)q[2] * q[2]);
        if (d > r2) r2 = d;
    }
    return sqrtf(r2);
}

/* Moves a batched mesh into GPU memory; takes the section table over. */
static bool upload_mesh(ac_pack *p, uint32_t id, ac_draw_mesh *m) {
    size_t vb = (size_t)m->nverts * m->stride, ib = (size_t)m->nindices * 2;
    if (nmeshes == cap_meshes) {
        uint32_t cap = cap_meshes ? cap_meshes * 2 : 64;
        gpu_mesh *n = realloc(meshes, cap * sizeof *n);
        if (!n) return false;
        meshes = n, cap_meshes = cap;
    }
    if (linearSpaceFree() <= LINEAR_RESERVE + vb + ib) return false;
    gpu_mesh *g = &meshes[nmeshes];
    memset(g, 0, sizeof *g);
    g->id = id;
    g->stride = m->stride;
    g->vertices = linearAlloc(vb);
    g->indices = linearAlloc(ib);
    g->texture = malloc(m->nsections * sizeof *g->texture);
    if (!g->vertices || !g->indices || !g->texture) {
        linearFree(g->vertices);
        linearFree(g->indices);
        free(g->texture);
        return false;
    }
    memcpy(g->vertices, m->vertices, vb);
    memcpy(g->indices, m->indices, ib);
    GSPGPU_FlushDataCache(g->vertices, vb);
    GSPGPU_FlushDataCache(g->indices, ib);
    g->radius = mesh_radius(m);
    g->nsections = m->nsections;
    g->sections = m->sections;
    m->sections = NULL;
    for (uint32_t k = 0; k < g->nsections; k++) g->texture[k] = texture_for(p, g->sections[k].material);
    nmeshes++;
    stats.meshes++;
    return true;
}

/* Returns false when the mesh cannot be drawn (unsupported or out of memory). */
static bool load_mesh(ac_pack *p, uint32_t id) {
    ac_pack *owner;
    const ac_resource *r = ac_pack_resolve(p, id, &owner);
    if (!r) { ac_note("mesh: id found in no entry"); return false; }
    if (r->class_hash != ac_crc32("Mesh")) { ac_note("mesh: class %08lx", (unsigned long)r->class_hash); return false; }
    uint32_t size = r->payload_size;
    ac_err e = AC_OK;
    uint8_t *d = ac_pack_load(owner, r, &e);
    ac_mesh m;
    ac_draw_mesh draw;
    if (!d) { ac_note("mesh: read failed: %s", ac_strerror(e)); return false; }
    e = ac_mesh_parse(d, size, &m);
    if (!e && (!m.nverts || !m.nindices)) e = AC_E_FORMAT;
    if (!e) e = ac_mesh_batch(&m, AC_MAX_BATCH_VERTS, &draw);
    if (e) {
        ac_note("mesh: %s (category %lu, %lu bytes)", ac_strerror(e),
                (unsigned long)(size >= 12 ? ac_rd32(d + 8) : 0), (unsigned long)size);
        free(d);
        return false;
    }
    free(d);
    bool ok = draw.nindices && upload_mesh(p, id, &draw);
    if (!ok) ac_note(draw.nindices ? "mesh: out of memory on upload" : "mesh: no triangles");
    ac_draw_mesh_free(&draw);
    return ok;
}

ac_err render_load(ac_pack *pack, const ac_scene *scene, void (*progress)(uint32_t, uint32_t)) {
    render_unload();
    cur = scene;
    stats.objects_total = scene->count;
    /* failed ids, so a shared unsupported mesh is only tried once */
    uint32_t *failed = malloc((scene->count ? scene->count * 4 : 1) * sizeof *failed), nfailed = 0;
    if (!failed) return AC_E_NOMEM;
    /* coarsest levels first: if memory runs out, every object still has something to show */
    for (int level = 3; level >= 0; level--) {
        for (uint32_t i = 0; i < scene->count; i++) {
            uint32_t id = scene->objects[i].mesh[level];
            if (progress && !(i & 31)) progress((3 - level) * scene->count + i, 4 * scene->count);
            if (!id || find_mesh(id)) continue;
            uint32_t k = 0;
            while (k < nfailed && failed[k] != id) k++;
            if (k < nfailed) continue;
            if (!load_mesh(pack, id)) failed[nfailed++] = id;
        }
    }
    stats.mesh_failures = nfailed;
    free(failed);
    return AC_OK;
}

void render_start_camera(camera *cam) {
    float x = 0, y = 0, z = 0;
    uint32_t n = cur ? cur->count : 0;
    for (uint32_t i = 0; i < n; i++) {
        x += cur->objects[i].m[12];
        y += cur->objects[i].m[13];
        z += cur->objects[i].m[14];
    }
    if (n) x /= n, y /= n, z /= n;
    *cam = (camera){x - 18.0f, y, z + 7.0f, 0.0f, -0.3f};
}

static void set_row(C3D_FVec *r, float x, float y, float z, float w) { r->x = x, r->y = y, r->z = z, r->w = w; }

void render_frame(const camera *cam) {
    float cy = cosf(cam->yaw), sy = sinf(cam->yaw), cp = cosf(cam->pitch), sp = sinf(cam->pitch);
    float f[3] = {cp * cy, cp * sy, sp};              /* forward, Z-up world */
    float s[3] = {sy, -cy, 0};                        /* right */
    float u[3] = {-sp * cy, -sp * sy, cp};            /* up */
    float eye[3] = {cam->x, cam->y, cam->z};
    C3D_Mtx view, proj, projview;
    Mtx_Identity(&view);
    set_row(&view.r[0], s[0], s[1], s[2], -(s[0] * eye[0] + s[1] * eye[1] + s[2] * eye[2]));
    set_row(&view.r[1], u[0], u[1], u[2], -(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]));
    set_row(&view.r[2], -f[0], -f[1], -f[2], f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]);
    Mtx_PerspTilt(&proj, C3D_AngleFromDegrees(55.0f), C3D_AspectRatioTop, 0.3f, VIEW_DISTANCE * 1.5f, false);
    Mtx_Multiply(&projview, &proj, &view);

    stats.objects_drawn = stats.triangles = 0;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0x87AFD7FF, 0);
    C3D_FrameDrawOn(target);
    C3D_BindProgram(&program);
    C3D_CullFace(GPU_CULL_NONE);

    C3D_AttrInfo *attr = C3D_GetAttrInfo();
    AttrInfo_Init(attr);
    AttrInfo_AddLoader(attr, 0, GPU_SHORT, 4);         /* position + scale */
    AttrInfo_AddLoader(attr, 1, GPU_UNSIGNED_BYTE, 4); /* normal */
    AttrInfo_AddLoader(attr, 2, GPU_SHORT, 2);         /* uv */

    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_projview, &projview);

    const C3D_Tex *bound = NULL;
    uint32_t draws = 0;
    for (uint32_t i = 0; cur && i < cur->count && draws < MAX_DRAWS; i++) {
        const ac_object *o = &cur->objects[i];
        float d[3] = {o->m[12] - eye[0], o->m[13] - eye[1], o->m[14] - eye[2]};
        float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        uint32_t id = ac_object_lod(o, dist);
        gpu_mesh *g = id ? find_mesh(id) : NULL;
        for (int k = 3; !g && k >= 0; k--) /* finer level missing: use whatever was uploaded */
            if (o->mesh[k]) g = find_mesh(o->mesh[k]);
        if (!g) continue;
        float scale = 0;
        for (int c = 0; c < 3; c++) {
            const float *a = &o->m[4 * c];
            float l = a[0] * a[0] + a[1] * a[1] + a[2] * a[2];
            if (l > scale) scale = l;
        }
        float radius = g->radius * sqrtf(scale);
        float ahead = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
        /* bounding sphere against the far distance and a cone around the view (half diagonal ~45 deg) */
        if (dist - radius > VIEW_DISTANCE || ahead < -radius) continue;
        float side = sqrtf(fmaxf(dist * dist - ahead * ahead, 0));
        if (side - ahead * 1.05f > radius * 1.45f) continue;

        C3D_Mtx model;
        Mtx_Identity(&model);
        for (int row = 0; row < 3; row++) set_row(&model.r[row], o->m[row], o->m[4 + row], o->m[8 + row], o->m[12 + row]);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_model, &model);

        for (uint32_t k = 0; k < g->nsections && draws < MAX_DRAWS; k++) {
            if (!g->sections[k].tris) continue;
            C3D_BufInfo *buf = C3D_GetBufInfo();
            BufInfo_Init(buf);
            /* position, normal, 8 bytes skipped (tangent, color), uv; skinned vertices end with 8 more */
            BufInfo_Add(buf, (const u8 *)g->vertices + (size_t)g->sections[k].base * g->stride, g->stride, 4, 0x2D10);
            gpu_texture *t = g->texture[k] >= 0 ? textures[g->texture[k]] : NULL;
            C3D_Tex *tex = t ? &t->tex : &white;
            if (tex != bound) {
                C3D_TexBind(0, tex);
                C3D_AlphaTest(t && t->alpha, GPU_GREATER, 0x40);
                bound = tex;
            }
            C3D_DrawElements(GPU_TRIANGLES, (int)g->sections[k].tris * 3, C3D_UNSIGNED_SHORT,
                             (const u16 *)g->indices + g->sections[k].first);
            stats.triangles += g->sections[k].tris;
            draws++;
        }
        stats.objects_drawn++;
    }
    if (actor_visible) {
        C3D_Mtx model;
        Mtx_Identity(&model);
        set_row(&model.r[0], actor_dir[0], -actor_dir[1], 0, actor_pos[0]);
        set_row(&model.r[1], actor_dir[1], actor_dir[0], 0, actor_pos[1]);
        set_row(&model.r[2], 0, 0, 1, actor_pos[2]);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, u_model, &model);
        C3D_BufInfo *buf = C3D_GetBufInfo();
        BufInfo_Init(buf);
        BufInfo_Add(buf, actor_v, sizeof *actor_v, 4, 0x2D10);
        C3D_TexBind(0, &white);
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
        C3D_DrawElements(GPU_TRIANGLES, actor_indices, C3D_UNSIGNED_SHORT, actor_i);
    }
    C3D_FrameEnd(0);
}
