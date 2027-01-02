#ifndef RENDER_H
#define RENDER_H
#include "ac_assets.h"
#include <3ds.h>

typedef struct { float x, y, z, yaw, pitch; } camera;

typedef struct {
    uint32_t objects_total, objects_drawn, triangles, meshes, textures;
    uint32_t mesh_failures, texture_failures;
} render_stats;

int render_init(void);
void render_exit(void);
/* Uploads every mesh and diffuse texture the scene needs. `progress` may be NULL. */
ac_err render_load(ac_pack *pack, const ac_scene *scene, void (*progress)(uint32_t done, uint32_t total));
void render_unload(void);
/* Blanks the top screen (menus only use the bottom one). */
void render_clear(void);
void render_start_camera(camera *cam);
/* The character, as a plain placeholder capsule until models are loaded from the user's files.
 * (x, y, z) are the feet; `visible` 0 hides it. */
void render_set_actor(float x, float y, float z, float fx, float fy, int visible);
void render_frame(const camera *cam);
const render_stats *render_get_stats(void);
#endif
