//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
// Elishathehomie Playable Character & Autonomous NPC Module (WORLD_CLOCK Engine)
#include "frog_elisha.h"
#include "elisha_dc_data.h"
#include "frog_color.h"
#include "frog_config.h"
#include "frog_util.h"
#include <math.h>
#include <string.h>
#include <dc/fmath.h>
#include <dc/pvr.h>

#define MAX_ELISHA_ACTORS 16
#define ELISHA_MAX_PROJ_VERTS 8192

typedef struct {
    float sx, sy, sz, depth;
    uint32_t argb;
} ElishaProjVert;

typedef struct {
    float m[9];
    float tx, ty, tz;
} ElishaXform;

typedef struct {
    FrogEntity  *ent;
    ElishaActor *actor;
} ElishaBinding;

static ElishaBinding s_bindings[MAX_ELISHA_ACTORS];
static ElishaProjVert s_proj_buf[ELISHA_MAX_PROJ_VERTS] __attribute__((aligned(32)));

static bool s_assets_initted = false;
static pvr_ptr_t s_tex_body = NULL;
static pvr_ptr_t s_tex_closeup = NULL;
static pvr_ptr_t s_tex_open = NULL;
static pvr_ptr_t s_tex_chill = NULL;
static pvr_ptr_t s_tex_pr = NULL;

static pvr_poly_hdr_t s_hdr_solid_op;
static pvr_poly_hdr_t s_hdr_body_op;
static pvr_poly_hdr_t s_hdr_closeup_op;
static pvr_poly_hdr_t s_hdr_face_open_pt;
static pvr_poly_hdr_t s_hdr_face_chill_pt;
static pvr_poly_hdr_t s_hdr_pr_patch_pt;

static float wrap_angle(float a) {
    while (a >  3.14159265f) a -= 6.28318530f;
    while (a < -3.14159265f) a += 6.28318530f;
    return a;
}

static ElishaActor* find_actor_for_entity(const FrogEntity *ent) {
    for (int i = 0; i < MAX_ELISHA_ACTORS; i++) {
        if (s_bindings[i].ent == ent) {
            return s_bindings[i].actor;
        }
    }
    return NULL;
}

static void bind_actor_entity(FrogEntity *ent, ElishaActor *actor) {
    for (int i = 0; i < MAX_ELISHA_ACTORS; i++) {
        if (s_bindings[i].ent == ent || s_bindings[i].ent == NULL || !s_bindings[i].ent->active) {
            s_bindings[i].ent = ent;
            s_bindings[i].actor = actor;
            return;
        }
    }
}

static ElishaXform xform_from_euler(float px, float py, float pz, float rx, float ry, float rz) {
    float cx = fcos(rx), sx = fsin(rx);
    float cy = fcos(ry), sy = fsin(ry);
    float cz = fcos(rz), sz = fsin(rz);

    // Z * X * Y rotation (local Euler)
    ElishaXform xf;
    xf.m[0] = cz * cy - sz * sx * sy;
    xf.m[1] = -sz * cx;
    xf.m[2] = cz * sy + sz * sx * cy;

    xf.m[3] = sz * cy + cz * sx * sy;
    xf.m[4] = cz * cx;
    xf.m[5] = sz * sy - cz * sx * cy;

    xf.m[6] = -cx * sy;
    xf.m[7] = sx;
    xf.m[8] = cx * cy;

    xf.tx = px;
    xf.ty = py;
    xf.tz = pz;
    return xf;
}

static ElishaXform xform_mul(const ElishaXform *parent, const ElishaXform *child, float scale) {
    ElishaXform out;
    const float *a = parent->m;
    const float *b = child->m;

    out.m[0] = a[0] * b[0] + a[1] * b[3] + a[2] * b[6];
    out.m[1] = a[0] * b[1] + a[1] * b[4] + a[2] * b[7];
    out.m[2] = a[0] * b[2] + a[1] * b[5] + a[2] * b[8];

    out.m[3] = a[3] * b[0] + a[4] * b[3] + a[5] * b[6];
    out.m[4] = a[3] * b[1] + a[4] * b[4] + a[5] * b[7];
    out.m[5] = a[3] * b[2] + a[4] * b[5] + a[5] * b[8];

    out.m[6] = a[6] * b[0] + a[7] * b[3] + a[8] * b[6];
    out.m[7] = a[6] * b[1] + a[7] * b[4] + a[8] * b[7];
    out.m[8] = a[6] * b[2] + a[7] * b[5] + a[8] * b[8];

    float cx = child->tx * scale;
    float cy = child->ty * scale;
    float cz = child->tz * scale;

    out.tx = parent->tx + a[0] * cx + a[1] * cy + a[2] * cz;
    out.ty = parent->ty + a[3] * cx + a[4] * cy + a[5] * cz;
    out.tz = parent->tz + a[6] * cx + a[7] * cy + a[8] * cz;
    return out;
}

static uint32_t shade_character_vert(float nx, float ny, float nz, uint32_t base_argb, const WorldClock *wc) {
    // 3-band bright comic cel shading preserving baked vertex hues (1.03f, 0.95f, 0.86f)
    float ndl = nx * 0.28f + ny * 0.58f + nz * 0.76f;
    float bass = wc ? wc->sub_bass : 0.0f;
    float diff;
    if (ndl > 0.38f) {
        diff = 1.03f + bass * 0.02f;
    } else if (ndl > -0.18f) {
        diff = 0.95f + bass * 0.02f;
    } else {
        diff = 0.86f;
    }

    float br = (float)((base_argb >> 16) & 0xFF);
    float bg = (float)((base_argb >> 8)  & 0xFF);
    float bb = (float)( base_argb        & 0xFF);

    float r = br * diff;
    float g = bg * diff;
    float b = bb * diff;
    if (r > 255.0f) r = 255.0f;
    if (g > 255.0f) g = 255.0f;
    if (b > 255.0f) b = 255.0f;

    return 0xFF000000U | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

void frog_elisha_assets_init(void) {
    if (s_assets_initted) return;

    s_tex_body    = pvr_mem_malloc(256 * 256 * 2);
    s_tex_closeup = pvr_mem_malloc(256 * 256 * 2);
    s_tex_open    = pvr_mem_malloc(256 * 256 * 2);
    s_tex_chill   = pvr_mem_malloc(256 * 256 * 2);
    s_tex_pr      = pvr_mem_malloc(64 * 64 * 2);

    if (s_tex_body) {
        pvr_txr_load((void *)g_elisha_tex_body, s_tex_body, 256 * 256 * 2);
    }
    if (s_tex_closeup) {
        pvr_txr_load((void *)g_elisha_tex_closeup, s_tex_closeup, 256 * 256 * 2);
    }
    if (s_tex_open) {
        pvr_txr_load((void *)g_elisha_tex_face_open, s_tex_open, 256 * 256 * 2);
    }
    if (s_tex_chill) {
        pvr_txr_load((void *)g_elisha_tex_face_chill, s_tex_chill, 256 * 256 * 2);
    }
    if (s_tex_pr) {
        pvr_txr_load((void *)g_elisha_tex_pr_patch, s_tex_pr, 64 * 64 * 2);
    }

    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.gen.shading = PVR_SHADE_GOURAUD;
    pvr_poly_compile(&s_hdr_solid_op, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                     256, 256, s_tex_body, PVR_FILTER_BILINEAR);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&s_hdr_body_op, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                     256, 256, s_tex_closeup, PVR_FILTER_BILINEAR);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&s_hdr_closeup_op, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_PT_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                     256, 256, s_tex_open, PVR_FILTER_BILINEAR);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&s_hdr_face_open_pt, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_PT_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                     256, 256, s_tex_chill, PVR_FILTER_BILINEAR);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&s_hdr_face_chill_pt, &cxt);

    pvr_poly_cxt_txr(&cxt, PVR_LIST_PT_POLY, PVR_TXRFMT_ARGB1555 | PVR_TXRFMT_NONTWIDDLED,
                     64, 64, s_tex_pr, PVR_FILTER_BILINEAR);
    cxt.depth.comparison = PVR_DEPTHCMP_GEQUAL;
    cxt.depth.write = PVR_DEPTHWRITE_ENABLE;
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&s_hdr_pr_patch_pt, &cxt);

    memset(s_bindings, 0, sizeof(s_bindings));
    s_assets_initted = true;
    frog_util_log("ELISHA: Dreamcast Character Assets & ARGB1555 Textures Online.");
}

static void elisha_player_physics(FrogEntity *self, WorldClock *wc) {
    ElishaActor *actor = find_actor_for_entity(self);
    if (!actor || !wc) return;

    float dt = (wc->delta_time > 0.0005f && wc->delta_time < 0.05f) ? wc->delta_time : 0.01667f;

    float sx = wc->input.stick_x;
    float sy = wc->input.stick_y;
    float stick_mag = sqrtf(sx * sx + sy * sy);

    if (actor->anim != ELISHA_ANIM_TPOSE) {
        if (stick_mag > 0.08f) {
            float cy = fcos(actor->camera_yaw_ref);
            float s_y = fsin(actor->camera_yaw_ref);
            // Forward vector at camera yaw: (-sin(yaw), -cos(yaw)); Right vector: (cos(yaw), -sin(yaw))
            float move_x = sx * cy + (-sy) * (-s_y);
            float move_z = sx * (-s_y) + (-sy) * (-cy);
            float mlen = sqrtf(move_x * move_x + move_z * move_z);
            if (mlen > 0.001f) {
                move_x /= mlen;
                move_z /= mlen;
                float clamped = (stick_mag > 1.0f) ? 1.0f : stick_mag;
                float speed = (clamped > 0.72f) ? 42.0f : 24.0f;
                self->body.velocity.x = move_x * speed * clamped;
                self->body.velocity.z = move_z * speed * clamped;

                float target_yaw = atan2f(move_x, move_z);
                float dyaw = wrap_angle(target_yaw - actor->yaw);
                float turn = dt * 11.0f;
                if (turn > 1.0f) turn = 1.0f;
                actor->yaw = wrap_angle(actor->yaw + dyaw * turn);
                actor->emote_timer = 0.0f;
            }
        } else {
            float damp = 1.0f - dt * 10.0f;
            if (damp < 0.0f) damp = 0.0f;
            self->body.velocity.x *= damp;
            self->body.velocity.z *= damp;
        }
    } else {
        self->body.velocity.x = 0.0f;
        self->body.velocity.z = 0.0f;
    }

    // Jump with [A]
    if (wc->input.btn_a && !actor->prev_jump_btn && actor->on_ground && actor->anim != ELISHA_ANIM_TPOSE) {
        self->body.velocity.y = 54.0f;
        actor->on_ground = false;
        actor->emote_timer = 0.0f;
    }
    actor->prev_jump_btn = wc->input.btn_a;

    // Gravity
    if (!actor->on_ground) {
        self->body.velocity.y -= 145.0f * dt;
    }

    self->body.position.x += self->body.velocity.x * dt;
    self->body.position.y += self->body.velocity.y * dt;
    self->body.position.z += self->body.velocity.z * dt;

    if (self->body.position.y <= 0.0f) {
        self->body.position.y = 0.0f;
        self->body.velocity.y = 0.0f;
        actor->on_ground = true;
    }

    // Keep comfortably on stage arena
    if (self->body.position.x < -75.0f) self->body.position.x = -75.0f;
    if (self->body.position.x >  75.0f) self->body.position.x =  75.0f;
    if (self->body.position.z < -75.0f) self->body.position.z = -75.0f;
    if (self->body.position.z >  75.0f) self->body.position.z =  75.0f;
}

static void elisha_player_think(FrogEntity *self, WorldClock *wc) {
    ElishaActor *actor = find_actor_for_entity(self);
    if (!actor || !wc) return;

    float dt = (wc->delta_time > 0.0005f && wc->delta_time < 0.05f) ? wc->delta_time : 0.01667f;
    float hspeed = sqrtf(self->body.velocity.x * self->body.velocity.x +
                         self->body.velocity.z * self->body.velocity.z);

    if (actor->emote_timer > 0.0f) {
        actor->emote_timer -= dt;
        if (actor->emote_timer <= 0.0f) {
            actor->emote_timer = 0.0f;
        }
    }

    if (actor->anim != ELISHA_ANIM_TPOSE) {
        if (!actor->on_ground) {
            actor->anim = ELISHA_ANIM_JUMP;
        } else if (actor->emote_timer > 0.0f) {
            // Keep active emote state
        } else if (hspeed > 26.0f) {
            actor->anim = ELISHA_ANIM_RUN;
        } else if (hspeed > 2.5f) {
            actor->anim = ELISHA_ANIM_WALK;
        } else {
            actor->anim = ELISHA_ANIM_IDLE;
        }
    }

    float target_blend = (actor->anim == ELISHA_ANIM_RUN) ? 1.0f : ((actor->anim == ELISHA_ANIM_WALK) ? 0.65f : 0.0f);
    actor->walk_blend += (target_blend - actor->walk_blend) * (dt * 10.0f > 1.0f ? 1.0f : dt * 10.0f);

    float phase_rate = (actor->anim == ELISHA_ANIM_RUN) ? 11.5f :
                       (actor->anim == ELISHA_ANIM_WALK) ? 7.5f : (2.6f + wc->sub_bass * 2.2f);
    actor->anim_phase += dt * phase_rate;
    if (actor->anim_phase > 628.3185f) actor->anim_phase -= 628.3185f;
}

static void elisha_npc_physics(FrogEntity *self, WorldClock *wc) {
    ElishaActor *actor = find_actor_for_entity(self);
    if (!actor || !wc) return;

    float dt = (wc->delta_time > 0.0005f && wc->delta_time < 0.05f) ? wc->delta_time : 0.01667f;
    float t = (float)wc->audio.monotonic_samples * (1.0f / 44100.0f);

    float dist_to_target = 9999.0f;
    float dir_to_tx = 0.0f, dir_to_tz = 1.0f;
    if (actor->look_target && actor->look_target->entity) {
        dir_to_tx = actor->look_target->entity->body.position.x - self->body.position.x;
        dir_to_tz = actor->look_target->entity->body.position.z - self->body.position.z;
        dist_to_target = sqrtf(dir_to_tx * dir_to_tx + dir_to_tz * dir_to_tz);
    }

    // Friendly proximity greet when player walks up
    if (dist_to_target < 32.0f) {
        if (!actor->npc_greeted) {
            actor->npc_greeted = true;
            frog_elisha_trigger_emote(actor, ELISHA_ANIM_WAVE, 2.2f);
        }
    } else if (dist_to_target > 42.0f) {
        actor->npc_greeted = false;
    }

    if (actor->npc_behavior == ELISHA_NPC_PATROL && dist_to_target >= 28.0f && actor->emote_timer <= 0.0f) {
        float patrol_ang = t * 0.55f;
        float tx = actor->home_pos.x + fcos(patrol_ang) * actor->patrol_radius;
        float tz = actor->home_pos.z + fsin(patrol_ang) * (actor->patrol_radius * 0.65f);
        float dx = tx - self->body.position.x;
        float dz = tz - self->body.position.z;
        float dlen = sqrtf(dx * dx + dz * dz);
        if (dlen > 1.5f) {
            self->body.velocity.x = (dx / dlen) * 16.0f;
            self->body.velocity.z = (dz / dlen) * 16.0f;
            float target_yaw = atan2f(dx, dz);
            float dyaw = wrap_angle(target_yaw - actor->yaw);
            actor->yaw = wrap_angle(actor->yaw + dyaw * (dt * 6.0f > 1.0f ? 1.0f : dt * 6.0f));
        } else {
            self->body.velocity.x = 0.0f;
            self->body.velocity.z = 0.0f;
        }
        self->body.position.x += self->body.velocity.x * dt;
        self->body.position.z += self->body.velocity.z * dt;
    } else {
        self->body.velocity.x = 0.0f;
        self->body.velocity.z = 0.0f;
        if (dist_to_target > 0.5f && actor->look_target) {
            float target_yaw = atan2f(dir_to_tx, dir_to_tz);
            float dyaw = wrap_angle(target_yaw - actor->yaw);
            actor->yaw = wrap_angle(actor->yaw + dyaw * (dt * 5.0f > 1.0f ? 1.0f : dt * 5.0f));
        }
    }
}

static void elisha_npc_think(FrogEntity *self, WorldClock *wc) {
    ElishaActor *actor = find_actor_for_entity(self);
    if (!actor || !wc) return;

    float dt = (wc->delta_time > 0.0005f && wc->delta_time < 0.05f) ? wc->delta_time : 0.01667f;
    float hspeed = sqrtf(self->body.velocity.x * self->body.velocity.x +
                         self->body.velocity.z * self->body.velocity.z);

    if (actor->emote_timer > 0.0f) {
        actor->emote_timer -= dt;
        if (actor->emote_timer <= 0.0f) actor->emote_timer = 0.0f;
    }

    if (actor->emote_timer > 0.0f) {
        // Keep active emote
    } else if (hspeed > 2.0f) {
        actor->anim = ELISHA_ANIM_WALK;
    } else if (actor->npc_behavior == ELISHA_NPC_DANCE) {
        actor->anim = ELISHA_ANIM_DANCE;
    } else if (actor->npc_behavior == ELISHA_NPC_CHILL) {
        actor->anim = ELISHA_ANIM_FINGER_GUN;
    } else {
        actor->anim = ELISHA_ANIM_IDLE;
    }

    float target_blend = (actor->anim == ELISHA_ANIM_WALK) ? 0.65f : 0.0f;
    actor->walk_blend += (target_blend - actor->walk_blend) * (dt * 8.0f > 1.0f ? 1.0f : dt * 8.0f);

    float rate = (actor->anim == ELISHA_ANIM_WALK) ? 7.0f :
                 (actor->anim == ELISHA_ANIM_DANCE) ? (4.8f + wc->sub_bass * 3.0f) : 2.8f;
    actor->anim_phase += dt * rate;
    if (actor->anim_phase > 628.3185f) actor->anim_phase -= 628.3185f;
}

bool frog_elisha_spawn_player(ElishaActor *actor, const char *targetname, vec3_t pos, ElishaFaceMode face) {
    if (!actor) return false;
    memset(actor, 0, sizeof(ElishaActor));

    FrogEntity *ent = frog_entity_spawn(ENT_PLAYER, targetname ? targetname : "elisha_player", NULL);
    if (!ent) return false;

    frog_physics_body_init(&ent->body, 1.0f, 5.0f);
    ent->body.position = pos;
    ent->physics_update = elisha_player_physics;
    ent->think = elisha_player_think;

    actor->entity = ent;
    actor->role = ELISHA_ROLE_PLAYER;
    actor->face = face;
    actor->anim = ELISHA_ANIM_IDLE;
    actor->npc_behavior = ELISHA_NPC_CHILL;
    actor->show_cig = true;
    actor->on_ground = true;
    actor->scale = 1.0f;
    actor->home_pos = pos;
    actor->yaw = 0.0f;

    bind_actor_entity(ent, actor);
    return true;
}

bool frog_elisha_spawn_npc(ElishaActor *actor, const char *targetname, vec3_t pos, ElishaFaceMode face,
                           ElishaNpcBehavior behavior, ElishaActor *look_target) {
    if (!actor) return false;
    memset(actor, 0, sizeof(ElishaActor));

    FrogEntity *ent = frog_entity_spawn(ENT_NPC, targetname ? targetname : "elisha_npc", NULL);
    if (!ent) return false;

    frog_physics_body_init(&ent->body, 1.0f, 5.0f);
    ent->body.position = pos;
    ent->physics_update = elisha_npc_physics;
    ent->think = elisha_npc_think;

    actor->entity = ent;
    actor->role = ELISHA_ROLE_NPC;
    actor->face = face;
    actor->npc_behavior = behavior;
    actor->anim = (behavior == ELISHA_NPC_DANCE) ? ELISHA_ANIM_DANCE :
                  (behavior == ELISHA_NPC_CHILL) ? ELISHA_ANIM_FINGER_GUN : ELISHA_ANIM_IDLE;
    actor->show_cig = true;
    actor->on_ground = true;
    actor->scale = 1.0f;
    actor->home_pos = pos;
    actor->patrol_radius = 18.0f;
    actor->look_target = look_target;
    actor->yaw = -0.35f;

    bind_actor_entity(ent, actor);
    return true;
}

void frog_elisha_set_face(ElishaActor *actor, ElishaFaceMode face) {
    if (actor) actor->face = face;
}

void frog_elisha_toggle_face(ElishaActor *actor) {
    if (actor) {
        actor->face = (actor->face == ELISHA_FACE_OPEN) ? ELISHA_FACE_CHILL : ELISHA_FACE_OPEN;
    }
}

void frog_elisha_trigger_emote(ElishaActor *actor, ElishaAnimState emote, float duration_sec) {
    if (!actor) return;
    actor->anim = emote;
    actor->emote_timer = duration_sec;
}

bool frog_elisha_project_point(float wx, float wy, float wz,
                               float cam_x, float cam_y, float cam_z,
                               float cam_yaw, float cam_pitch,
                               float *out_sx, float *out_sy, float *out_sz, float *out_depth) {
    float dx = wx - cam_x;
    float dy = wy - cam_y;
    float dz = wz - cam_z;

    float cy = fcos(cam_yaw), sy = fsin(cam_yaw);
    float cp = fcos(cam_pitch), sp = fsin(cam_pitch);

    // Camera forward in XZ: (-sy, -cy); Right in XZ: (cy, -sy)
    float xc  = dx * cy + dz * (-sy);
    float h_f = dx * (-sy) + dz * (-cy);

    float depth = h_f * cp - dy * sp;
    if (depth < 4.0f) return false;

    float yc = dy * cp + h_f * sp;
    float inv_w = 1.0f / depth;

    *out_sx = 320.0f + xc * (430.0f * inv_w);
    *out_sy = 240.0f - yc * (430.0f * inv_w);
    *out_sz = 16.0f * inv_w;
    if (out_depth) *out_depth = depth;
    return true;
}

typedef struct {
    ElishaXform torso;
    ElishaXform head;
    ElishaXform uarm_l, farm_l;
    ElishaXform uarm_r, farm_r;
    ElishaXform leg_l, boot_l;
    ElishaXform leg_r, boot_r;
} ElishaBoneRig;

static void compute_actor_rig(const ElishaActor *actor, const WorldClock *wc, ElishaBoneRig *rig) {
    float sc = (actor->scale > 0.05f) ? actor->scale : 1.0f;
    float ph = actor->anim_phase;
    float bass = wc ? wc->sub_bass : 0.0f;

    float root_x = actor->entity ? actor->entity->body.position.x : 0.0f;
    float root_y = actor->entity ? actor->entity->body.position.y : 0.0f;
    float root_z = actor->entity ? actor->entity->body.position.z : 0.0f;

    float stride = fsin(ph) * (0.58f * actor->walk_blend);
    float stride_bob = fabsf(fcos(ph)) * (0.45f * actor->walk_blend);
    float groove_bob = (actor->anim == ELISHA_ANIM_DANCE)
                     ? (0.45f + bass * 0.75f) * fabsf(fsin(ph * 0.5f))
                     : (0.16f + bass * 0.25f) * (0.5f + 0.5f * fsin(ph));
    if (actor->anim == ELISHA_ANIM_TPOSE) {
        stride_bob = 0.0f;
        groove_bob = 0.0f;
    }

    ElishaXform xf_root = xform_from_euler(root_x, root_y + (stride_bob + groove_bob) * sc, root_z,
                                           actor->pitch, actor->yaw, 0.0f);

    float chest_rx = (actor->anim == ELISHA_ANIM_RUN) ? 0.16f : (actor->walk_blend * 0.08f);
    float chest_ry = (actor->anim == ELISHA_ANIM_DANCE) ? (fsin(ph * 0.5f) * 0.16f) : (-stride * 0.14f);
    if (actor->anim == ELISHA_ANIM_TPOSE) {
        chest_rx = 0.0f;
        chest_ry = 0.0f;
    }

    // Chest
    ElishaXform lc_chest = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[2],
        chest_rx, chest_ry, 0.0f
    );
    rig->torso = xform_mul(&xf_root, &lc_chest, sc);

    // Head
    float head_rx = (actor->anim == ELISHA_ANIM_DANCE) ? (fsin(ph) * 0.16f) : (fsin(ph) * 0.04f);
    float head_ry = (actor->anim == ELISHA_ANIM_DANCE) ? (fcos(ph * 0.5f) * 0.14f) : 0.0f;
    if (actor->anim == ELISHA_ANIM_TPOSE) {
        head_rx = 0.0f;
        head_ry = 0.0f;
    }
    ElishaXform lc_head = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_HEAD].pivot[0] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_HEAD].pivot[1] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_HEAD].pivot[2] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[2],
        head_rx, head_ry, 0.0f
    );
    rig->head = xform_mul(&rig->torso, &lc_head, sc);

    // Arms: T-pose is 0.0; resting drops +X arm down (-1.12 rad around Z) & -X arm down (+1.12 rad around Z)
    float ual_rx = 0.0f, ual_ry = 0.0f, ual_rz = -1.12f;
    float fal_rx = 0.0f, fal_ry = 0.25f, fal_rz = -0.10f;
    float uar_rx = 0.0f, uar_ry = 0.0f, uar_rz =  1.12f;
    float far_rx = 0.0f, far_ry = -0.25f, far_rz =  0.10f;

    if (actor->anim == ELISHA_ANIM_TPOSE) {
        ual_rx = ual_ry = ual_rz = 0.0f;
        fal_rx = fal_ry = fal_rz = 0.0f;
        uar_rx = uar_ry = uar_rz = 0.0f;
        far_rx = far_ry = far_rz = 0.0f;
    } else if (actor->anim == ELISHA_ANIM_JUMP) {
        ual_rz = 0.45f;  fal_rz = 0.35f;
        uar_rz = -0.45f; far_rz = -0.35f;
    } else if (actor->anim == ELISHA_ANIM_WAVE) {
        // Left arm raised waving happily; right arm relaxed
        ual_rz = 0.65f;
        ual_ry = 0.20f;
        fal_rz = 0.55f + fsin(ph * 3.0f) * 0.42f;
        uar_rz = 1.12f;
    } else if (actor->anim == ELISHA_ANIM_FINGER_GUN) {
        // Sheet 1 iconic pose: Right arm bent across toward chest with finger pose; left hand relaxed near hip
        uar_rz = 0.85f;
        uar_ry = -0.35f;
        far_ry = -1.25f;
        far_rz = -0.35f;
        ual_rz = -1.14f;
        fal_ry = 0.42f;
    } else if (actor->anim == ELISHA_ANIM_DANCE) {
        ual_rz = -0.35f + fsin(ph) * 0.38f;
        fal_ry = 0.65f + fcos(ph) * 0.30f;
        uar_rz =  0.35f + fsin(ph) * 0.38f;
        far_ry = -0.65f + fcos(ph) * 0.30f;
    } else {
        // Idle / Walk / Run arm swing (swing around Y in T-frame swings forward/back)
        float sw = stride * 1.15f + fsin(ph) * 0.05f;
        ual_ry =  sw;
        uar_ry =  sw;
        fal_ry = 0.28f + fabsf(stride) * 0.35f;
        far_ry = -0.28f - fabsf(stride) * 0.35f;
    }

    ElishaXform lc_ual = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[0] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[1] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[2] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[2],
        ual_rx, ual_ry, ual_rz
    );
    rig->uarm_l = xform_mul(&rig->torso, &lc_ual, sc);

    ElishaXform lc_fal = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_FOREARM_L].pivot[0] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_FOREARM_L].pivot[1] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_FOREARM_L].pivot[2] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_L].pivot[2],
        fal_rx, fal_ry, fal_rz
    );
    rig->farm_l = xform_mul(&rig->uarm_l, &lc_fal, sc);

    ElishaXform lc_uar = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[0] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[1] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[2] - g_elisha_dc_parts[ELISHA_PART_TORSO].pivot[2],
        uar_rx, uar_ry, uar_rz
    );
    rig->uarm_r = xform_mul(&rig->torso, &lc_uar, sc);

    ElishaXform lc_far = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_FOREARM_R].pivot[0] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_FOREARM_R].pivot[1] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_FOREARM_R].pivot[2] - g_elisha_dc_parts[ELISHA_PART_UPPERARM_R].pivot[2],
        far_rx, far_ry, far_rz
    );
    rig->farm_r = xform_mul(&rig->uarm_r, &lc_far, sc);

    // Legs & Boots
    float leg_l_rx = -stride;
    float leg_r_rx =  stride;
    if (actor->anim == ELISHA_ANIM_JUMP) {
        leg_l_rx = -0.38f;
        leg_r_rx =  0.22f;
    } else if (actor->anim == ELISHA_ANIM_TPOSE) {
        leg_l_rx = 0.0f;
        leg_r_rx = 0.0f;
    }

    ElishaXform lc_ll = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[2],
        leg_l_rx, 0.0f, 0.0f
    );
    rig->leg_l = xform_mul(&xf_root, &lc_ll, sc);

    ElishaXform lc_bl = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_BOOT_L].pivot[0] - g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_BOOT_L].pivot[1] - g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_BOOT_L].pivot[2] - g_elisha_dc_parts[ELISHA_PART_LEG_L].pivot[2],
        (leg_l_rx * -0.25f), 0.0f, 0.0f
    );
    rig->boot_l = xform_mul(&rig->leg_l, &lc_bl, sc);

    ElishaXform lc_lr = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[2],
        leg_r_rx, 0.0f, 0.0f
    );
    rig->leg_r = xform_mul(&xf_root, &lc_lr, sc);

    ElishaXform lc_br = xform_from_euler(
        g_elisha_dc_parts[ELISHA_PART_BOOT_R].pivot[0] - g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[0],
        g_elisha_dc_parts[ELISHA_PART_BOOT_R].pivot[1] - g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[1],
        g_elisha_dc_parts[ELISHA_PART_BOOT_R].pivot[2] - g_elisha_dc_parts[ELISHA_PART_LEG_R].pivot[2],
        (leg_r_rx * -0.25f), 0.0f, 0.0f
    );
    rig->boot_r = xform_mul(&rig->leg_r, &lc_br, sc);
}

static void submit_part(const ElishaDcPart *part, const ElishaXform *xf, float scale,
                        const WorldClock *wc,
                        float cam_x, float cam_y, float cam_z,
                        float cam_yaw, float cam_pitch,
                        bool is_textured_pt,
                        bool is_textured_op) {
    uint16_t vc = part->num_verts;
    if (vc > ELISHA_MAX_PROJ_VERTS) vc = ELISHA_MAX_PROJ_VERTS;

    const float *m = xf->m;
    float cam_cy = fcos(cam_yaw), cam_sy = fsin(cam_yaw);
    float cam_cp = fcos(cam_pitch), cam_sp = fsin(cam_pitch);

    for (uint16_t i = 0; i < vc; i++) {
        const ElishaDcVert *mv = &part->verts[i];
        float lx = mv->x * scale;
        float ly = mv->y * scale;
        float lz = mv->z * scale;

        float wx = xf->tx + m[0] * lx + m[1] * ly + m[2] * lz;
        float wy = xf->ty + m[3] * lx + m[4] * ly + m[5] * lz;
        float wz = xf->tz + m[6] * lx + m[7] * ly + m[8] * lz;

        float nx = m[0] * mv->nx + m[1] * mv->ny + m[2] * mv->nz;
        float ny = m[3] * mv->nx + m[4] * mv->ny + m[5] * mv->nz;
        float nz = m[6] * mv->nx + m[7] * mv->ny + m[8] * mv->nz;

        float dx = wx - cam_x;
        float dy = wy - cam_y;
        float dz = wz - cam_z;

        float xc  = dx * cam_cy + dz * (-cam_sy);
        float h_f = dx * (-cam_sy) + dz * (-cam_cy);
        float depth = h_f * cam_cp - dy * cam_sp;

        s_proj_buf[i].depth = depth;
        if (depth >= 4.0f) {
            float yc = dy * cam_cp + h_f * cam_sp;
            float inv_w = 1.0f / depth;
            s_proj_buf[i].sx = 320.0f + xc * (430.0f * inv_w);
            s_proj_buf[i].sy = 240.0f - yc * (430.0f * inv_w);
            s_proj_buf[i].sz = (is_textured_pt ? 16.06f : 16.0f) * inv_w;
        } else {
            s_proj_buf[i].sx = 0.0f;
            s_proj_buf[i].sy = 0.0f;
            s_proj_buf[i].sz = 0.0f;
        }

        if (is_textured_pt) {
            // Keep eyes/whites & PR patch vivid while respecting front directional shading
            float ndl = nx * 0.36f + ny * 0.62f + nz * 0.69f;
            float lit = 0.88f + 0.12f * ((ndl > 0.0f) ? ndl : 0.0f);
            uint8_t cb = (uint8_t)(lit * 255.0f);
            s_proj_buf[i].argb = 0xFF000000U | ((uint32_t)cb << 16) | ((uint32_t)cb << 8) | cb;
        } else if (is_textured_op) {
            // Projected 256x256 reference texture with subtle 3-band directional cel shading
            s_proj_buf[i].argb = shade_character_vert(nx, ny, nz, 0xFFFFFFFFU, wc);
        } else {
            s_proj_buf[i].argb = shade_character_vert(nx, ny, nz, mv->argb, wc);
        }
    }

    pvr_vertex_t vert;
    vert.oargb = 0;

    const uint16_t *idx = part->indices;
    uint16_t tcount = part->num_tris;
    for (uint16_t t = 0; t < tcount; t++) {
        uint16_t i0 = idx[t * 3 + 0];
        uint16_t i1 = idx[t * 3 + 1];
        uint16_t i2 = idx[t * 3 + 2];
        if (i0 >= vc || i1 >= vc || i2 >= vc) continue;

        const ElishaProjVert *p0 = &s_proj_buf[i0];
        const ElishaProjVert *p1 = &s_proj_buf[i1];
        const ElishaProjVert *p2 = &s_proj_buf[i2];
        if (p0->depth < 4.0f || p1->depth < 4.0f || p2->depth < 4.0f) continue;

        const ElishaDcVert *dv0 = &part->verts[i0];
        const ElishaDcVert *dv1 = &part->verts[i1];
        const ElishaDcVert *dv2 = &part->verts[i2];

        vert.flags = PVR_CMD_VERTEX;
        vert.x = p0->sx; vert.y = p0->sy; vert.z = p0->sz;
        vert.u = dv0->u; vert.v = dv0->v; vert.argb = p0->argb;
        pvr_prim(&vert, sizeof(vert));

        vert.x = p1->sx; vert.y = p1->sy; vert.z = p1->sz;
        vert.u = dv1->u; vert.v = dv1->v; vert.argb = p1->argb;
        pvr_prim(&vert, sizeof(vert));

        vert.flags = PVR_CMD_VERTEX_EOL;
        vert.x = p2->sx; vert.y = p2->sy; vert.z = p2->sz;
        vert.u = dv2->u; vert.v = dv2->v; vert.argb = p2->argb;
        pvr_prim(&vert, sizeof(vert));
    }
}

void frog_elisha_render_op(ElishaActor *actor, const WorldClock *wc,
                           float cam_x, float cam_y, float cam_z,
                           float cam_yaw, float cam_pitch) {
    if (!actor || !s_assets_initted) return;

    float sc = (actor->scale > 0.05f) ? actor->scale : 1.0f;
    ElishaBoneRig rig;
    compute_actor_rig(actor, wc, &rig);

    // Update live cig ember world coordinate for particle smoke emitter
    {
        const float *m = rig.head.m;
        float lx = 1.492f * sc, ly = -1.119f * sc, lz = 3.220f * sc;
        actor->cig_tip_world.x = rig.head.tx + m[0] * lx + m[1] * ly + m[2] * lz;
        actor->cig_tip_world.y = rig.head.ty + m[3] * lx + m[4] * ly + m[5] * lz;
        actor->cig_tip_world.z = rig.head.tz + m[6] * lx + m[7] * ly + m[8] * lz;
    }

    pvr_prim(&s_hdr_body_op, sizeof(s_hdr_body_op));
    submit_part(&g_elisha_dc_parts[ELISHA_PART_TORSO],      &rig.torso,  sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_HEAD],       &rig.head,   sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_HAIR],       &rig.head,   sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_UPPERARM_L], &rig.uarm_l, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_FOREARM_L],  &rig.farm_l, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_UPPERARM_R], &rig.uarm_r, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_FOREARM_R],  &rig.farm_r, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_LEG_L],      &rig.leg_l,  sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_BOOT_L],     &rig.boot_l, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_LEG_R],      &rig.leg_r,  sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
    submit_part(&g_elisha_dc_parts[ELISHA_PART_BOOT_R],     &rig.boot_r, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);

    if (actor->show_cig) {
        pvr_prim(&s_hdr_solid_op, sizeof(s_hdr_solid_op));
        submit_part(&g_elisha_dc_parts[ELISHA_PART_CIG],    &rig.head,   sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, false);
    }
}

void frog_elisha_render_pt(const ElishaActor *actor, const WorldClock *wc,
                           float cam_x, float cam_y, float cam_z,
                           float cam_yaw, float cam_pitch) {
    if (!actor || !s_assets_initted) return;

    float sc = (actor->scale > 0.05f) ? actor->scale : 1.0f;
    ElishaBoneRig rig;
    compute_actor_rig(actor, wc, &rig);

    pvr_poly_hdr_t *face_hdr = (actor->face == ELISHA_FACE_CHILL) ? &s_hdr_face_chill_pt : &s_hdr_face_open_pt;
    pvr_prim(face_hdr, sizeof(pvr_poly_hdr_t));
    submit_part(&g_elisha_dc_parts[ELISHA_PART_FACE], &rig.head, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, true, false);

    pvr_prim(&s_hdr_pr_patch_pt, sizeof(s_hdr_pr_patch_pt));
    submit_part(&g_elisha_dc_parts[ELISHA_PART_PR_PATCH], &rig.torso, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, true, false);
}

void frog_elisha_render_closeup_bust_op(float wx, float wy, float wz,
                                        float yaw, float pitch, float scale,
                                        const WorldClock *wc,
                                        float cam_x, float cam_y, float cam_z,
                                        float cam_yaw, float cam_pitch) {
    if (!s_assets_initted) return;
    float sc = (scale > 0.05f) ? scale : 1.0f;
    ElishaXform xf = xform_from_euler(wx, wy, wz, pitch, yaw, 0.0f);
    pvr_prim(&s_hdr_closeup_op, sizeof(s_hdr_closeup_op));
    submit_part(&g_elisha_dc_parts[ELISHA_PART_CLOSEUP_BUST], &xf, sc, wc, cam_x, cam_y, cam_z, cam_yaw, cam_pitch, false, true);
}
