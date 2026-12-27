#ifndef TIMEPIECE_ASSETS_H
#define TIMEPIECE_ASSETS_H

#include <string>
#include <vector>
#include <SDL.h>
#include <SDL_opengl.h>

extern "C" {
    #include "frog_math_3d.h"
    #include "frog_collision_3d.h"
    #include "frog_mesh.h"
    #include "world_clock.h"
}

// State machine State
enum EditorState { STATE_SPLASH_SCREEN, STATE_LAUNCHER, STATE_EDITOR };

// Hammer-style active tool mode

// Target Engine Profile
enum EngineProfile {
    PROFILE_WORLD_CLOCK = 0,
    PROFILE_GOLDSRC_PC   = 1,
    PROFILE_CLOCKSRC_DC  = 2
};

extern EngineProfile g_active_profile;
extern const char* kProfileNames[3];

// Half-Life BSP v30 structures
#define BSPVERSION_HL 30
#define LUMP_ENTITIES_HL 0
#define HEADER_LUMPS_HL 30

struct HL_BSPLump {
    int32_t fileofs;
    int32_t filelen;
};

struct HL_BSPHeader {
    int32_t version;
    HL_BSPLump lumps[HEADER_LUMPS_HL];
};

enum HammerTool {
    TOOL_SELECT = 0,
    TOOL_BLOCK  = 1,
    TOOL_ENTITY = 2,
    TOOL_CAMERA = 3
};

// Level editor data structures
struct EditorEntity {
    char classname[32];
    vec3_t position;
    vec3_t rotation;
    char targetname[32];
    char target[32];
    char model[32];
    char message[64];
    float speed;
    float health;
    int spawnflags;
};

struct EditorBrush {
    frog_aabb_t bounds;
    uint32_t color;
    char texture[32];
    int      contract; // -1 = Use Global, 0 = Opaque, 1 = Glide, 2 = MIPS, 3 = Paradox
};

struct TimelineEvent {
    float time_seconds;
    char event_type[32];
    char parameters[64];
};

// Global asset references
extern GLuint g_splash_texture;
extern int g_splash_width;
extern int g_splash_height;

extern EditorState g_app_state;
extern HammerTool g_active_tool;
extern float g_splash_timer;

extern std::vector<std::string> g_scanned_games;
extern std::string g_active_game;
extern std::string g_active_game_path;

extern std::vector<EditorBrush> g_brushes;
extern std::vector<EditorEntity> g_entities;
extern std::vector<TimelineEvent> g_events;

extern int g_selected_entity;
extern int g_selected_brush;
extern int g_selected_event;

extern bool g_grid_snap;
extern float g_grid_units;

extern float g_ortho_zoom[3];
extern vec3_t g_ortho_pan[3];

extern vec3_t g_cam_pos;
extern vec3_t g_cam_rot;

// Hammer Block Tool preview state
extern bool g_has_pending_brush;
extern frog_aabb_t g_pending_brush_bounds;

void ScanGamesDirectory();
bool CreateNewGameProject(const std::string& name);
void SaveTimePieceProject(const std::string& filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities);
void LoadTimePieceProject(const std::string& filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities);
bool CompileBlenderObjToFmg(const std::string& obj_filepath, const std::string& fmg_filepath);
void ExportLevelBinary(const char* filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities);
bool ImportLevelBinary(const char* filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities);


bool ExportValve220Map(const std::string& filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities);
bool ImportValve220Map(const std::string& filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities);
bool LoadBSPEntities(const std::string& bsp_filepath, std::vector<EditorEntity>& out_entities);
bool InjectBSPEntities(const std::string& src_bsp_filepath, const std::string& dst_bsp_filepath, const std::vector<EditorEntity>& entities);
bool OptimizeBSPTexturesForDreamcast(const std::string& src_bsp_filepath, const std::string& dst_bsp_filepath);
bool ConvertCurrentMapToTarget(EngineProfile target_profile, const std::string& output_path);


inline void NormalizeAABB(frog_aabb_t& aabb) {
    if (aabb.min.x > aabb.max.x) std::swap(aabb.min.x, aabb.max.x);
    if (aabb.min.y > aabb.max.y) std::swap(aabb.min.y, aabb.max.y);
    if (aabb.min.z > aabb.max.z) std::swap(aabb.min.z, aabb.max.z);
    if (aabb.max.x - aabb.min.x < 1.0f) aabb.max.x = aabb.min.x + (g_grid_snap ? g_grid_units : 4.0f);
    if (aabb.max.y - aabb.min.y < 1.0f) aabb.max.y = aabb.min.y + (g_grid_snap ? g_grid_units : 4.0f);
    if (aabb.max.z - aabb.min.z < 1.0f) aabb.max.z = aabb.min.z + (g_grid_snap ? g_grid_units : 4.0f);
}

void ApplyCosmicJadeTheme();

#ifdef __APPLE__
GLuint LoadPNGNativeMacOS(const char* filepath, int* out_width, int* out_height);
SDL_Surface* LoadICNSAsSDLSurface(const char* filepath);
#endif

#endif
