//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
// Elishathehomie Playable Character & Autonomous NPC Module for WORLD_CLOCK Engine
#ifndef FROG_ELISHA_H
#define FROG_ELISHA_H

#include <kos.h>
#include <dc/pvr.h>
#include <stdbool.h>
#include <stdint.h>
#include "world_clock.h"
#include "frog_entity.h"
#include "frog_math_3d.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ELISHA_FACE_OPEN  = 0,
    ELISHA_FACE_CHILL = 1
} ElishaFaceMode;

typedef enum {
    ELISHA_ROLE_PLAYER = 0,
    ELISHA_ROLE_NPC    = 1
} ElishaRole;

typedef enum {
    ELISHA_ANIM_IDLE = 0,
    ELISHA_ANIM_WALK,
    ELISHA_ANIM_RUN,
    ELISHA_ANIM_JUMP,
    ELISHA_ANIM_WAVE,
    ELISHA_ANIM_FINGER_GUN,
    ELISHA_ANIM_TPOSE,
    ELISHA_ANIM_DANCE
} ElishaAnimState;

typedef enum {
    ELISHA_NPC_CHILL  = 0,
    ELISHA_NPC_PATROL = 1,
    ELISHA_NPC_DANCE  = 2
} ElishaNpcBehavior;

typedef struct ElishaActor {
    FrogEntity        *entity;
    ElishaRole         role;
    ElishaFaceMode     face;
    ElishaAnimState    anim;
    ElishaNpcBehavior  npc_behavior;

    bool               show_cig;
    bool               on_ground;
    bool               prev_jump_btn;
    bool               npc_greeted;

    float              yaw;
    float              pitch;
    float              scale;
    float              anim_phase;
    float              walk_blend;
    float              emote_timer;
    float              camera_yaw_ref;

    vec3_t             home_pos;
    float              patrol_radius;
    struct ElishaActor *look_target;

    // Live world position of the cig ember tip (for smoke emitter)
    vec3_t             cig_tip_world;
} ElishaActor;

// Upload ARGB1555 face & PR flag textures to PVR VRAM and compile PVR headers (call once at boot)
void frog_elisha_assets_init(void);

// Spawn Elishathehomie into FrogEntity system as Playable Character (ENT_PLAYER) or NPC (ENT_NPC)
bool frog_elisha_spawn_player(ElishaActor *actor, const char *targetname, vec3_t pos, ElishaFaceMode face);
bool frog_elisha_spawn_npc(ElishaActor *actor, const char *targetname, vec3_t pos, ElishaFaceMode face,
                           ElishaNpcBehavior behavior, ElishaActor *look_target);

void frog_elisha_set_face(ElishaActor *actor, ElishaFaceMode face);
void frog_elisha_toggle_face(ElishaActor *actor);
void frog_elisha_trigger_emote(ElishaActor *actor, ElishaAnimState emote, float duration_sec);

// Shared 3D perspective camera projection helper (matches PVR_DEPTHCMP_GEQUAL 1/w depth)
bool frog_elisha_project_point(float wx, float wy, float wz,
                               float cam_x, float cam_y, float cam_z,
                               float cam_yaw, float cam_pitch,
                               float *out_sx, float *out_sy, float *out_sz, float *out_depth);

// Render articulated 3D character passes (call inside PVR_LIST_OP_POLY and PVR_LIST_PT_POLY)
void frog_elisha_render_op(ElishaActor *actor, const WorldClock *wc,
                           float cam_x, float cam_y, float cam_z,
                           float cam_yaw, float cam_pitch);

void frog_elisha_render_pt(const ElishaActor *actor, const WorldClock *wc,
                           float cam_x, float cam_y, float cam_z,
                           float cam_yaw, float cam_pitch);

// Render the 100% 3D Close-Up Head Bust showcase model (PVR_LIST_OP_POLY)
void frog_elisha_render_closeup_bust_op(float wx, float wy, float wz,
                                        float yaw, float pitch, float scale,
                                        const WorldClock *wc,
                                        float cam_x, float cam_y, float cam_z,
                                        float cam_yaw, float cam_pitch);

#ifdef __cplusplus
}
#endif

#endif // FROG_ELISHA_H
