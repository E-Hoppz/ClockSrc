#define _LIBCPP_NO_EXPERIMENTAL_DEPRECATION_WARNING_FILESYSTEM 1
#include <SDL.h>
#include <SDL_opengl.h>
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl2.h"

#include <vector>
#include <iostream>
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>
#include <ctime>
#include <cstring>

#include "timepiece_assets.h"
#include "timepiece_clock.h"

// --- [ COUPLING & LINKAGE RESOLUTION ] ---
extern "C" {
    uint8_t host_virtual_sq_buffer[1024 * 1024];
    uint16_t host_vram_s[640 * 480];
    host_xmtrx_t host_xmtrx;
    WorldClock wc;

    uint32_t frog_audio_get_envelope_vol(uint32_t channel) {
        (void)channel; return 0;
    }

    uint32_t frog_audio_get_position(uint32_t channel) {
        (void)channel;
        static uint32_t dummy_playhead = 0;
        dummy_playhead = (dummy_playhead + 735) % 65536;
        return dummy_playhead;
    }

    void frog_audio_set_pitch(uint32_t channel, float pitch_multiplier) {
        (void)channel; (void)pitch_multiplier;
    }

    void frog_audio_trigger_momentum(uint32_t channel, uint32_t decay_rate) {
        (void)channel; (void)decay_rate;
    }
}

// --- [ WORKSPACE VIEWS CONFIGURATION ] ---
enum RenderMode { RENDER_WIREFRAME = 0, RENDER_FLAT = 1, RENDER_TEXTURED = 2 };
RenderMode g_view_mode[4] = { RENDER_FLAT, RENDER_WIREFRAME, RENDER_WIREFRAME, RENDER_WIREFRAME };

// Default entity template for Hammer Entity Tool (Shift+E)
static int g_entity_template_idx = 0;
static const char* kEntityTemplates[] = {
    "info_player_start",
    "info_player_deathmatch",
    "monster_barney",
    "monster_scientist",
    "monster_zombie",
    "monster_headcrab",
    "weapon_crowbar",
    "weapon_9mmhandgun",
    "weapon_shotgun",
    "weapon_mp5",
    "ammo_9mmclip",
    "ammo_buckshot",
    "item_battery",
    "item_healthkit",
    "light",
    "light_spot",
    "trigger_multiple",
    "trigger_once",
    "func_door",
    "func_wall",
    "func_breakable",
    "trigger_chrono_relay"
};
static const int kNumEntityTemplates = sizeof(kEntityTemplates) / sizeof(kEntityTemplates[0]);

// Default brush texture & color for Hammer Block Tool (Shift+B)
static char g_new_brush_texture[32] = "jade_block";
static float g_new_brush_color[3] = { 0.04f, 0.38f, 0.22f };
static int g_new_brush_contract = -1;

// 2D Ortho interactive drag state
static bool g_ortho_dragging = false;
static int  g_ortho_drag_view = -1;
static float g_ortho_drag_start_u = 0.0f;
static float g_ortho_drag_start_v = 0.0f;
static frog_aabb_t g_drag_initial_aabb;
static vec3_t g_drag_initial_ent_pos;

// --- [ MATH, SELECTION & NAVIGATION HELPERS ] ---

float SnapToGrid(float val, float grid) {
    if (!g_grid_snap || grid <= 0.0f) return val;
    return roundf(val / grid) * grid;
}

uint32_t FloatRGBToU32(const float rgb[3]) {
    uint32_t r = (uint32_t)(fmaxf(0.0f, fminf(1.0f, rgb[0])) * 255.0f);
    uint32_t g = (uint32_t)(fmaxf(0.0f, fminf(1.0f, rgb[1])) * 255.0f);
    uint32_t b = (uint32_t)(fmaxf(0.0f, fminf(1.0f, rgb[2])) * 255.0f);
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}

void U32ToFloatRGB(uint32_t col, float out_rgb[3]) {
    out_rgb[0] = ((col >> 16) & 0xFF) / 255.0f;
    out_rgb[1] = ((col >> 8)  & 0xFF) / 255.0f;
    out_rgb[2] = ( col        & 0xFF) / 255.0f;
}

// NormalizeAABB moved to timepiece_assets.h

bool IntersectRayAABB(vec3_t origin, vec3_t dir, frog_aabb_t aabb, float& t_out) {
    float inv_x = (fabsf(dir.x) > 1e-6f) ? (1.0f / dir.x) : 1e6f;
    float inv_y = (fabsf(dir.y) > 1e-6f) ? (1.0f / dir.y) : 1e6f;
    float inv_z = (fabsf(dir.z) > 1e-6f) ? (1.0f / dir.z) : 1e6f;

    float t1 = (aabb.min.x - origin.x) * inv_x;
    float t2 = (aabb.max.x - origin.x) * inv_x;
    float t3 = (aabb.min.y - origin.y) * inv_y;
    float t4 = (aabb.max.y - origin.y) * inv_y;
    float t5 = (aabb.min.z - origin.z) * inv_z;
    float t6 = (aabb.max.z - origin.z) * inv_z;

    float tmin = fmaxf(fmaxf(fminf(t1, t2), fminf(t3, t4)), fminf(t5, t6));
    float tmax = fminf(fminf(fmaxf(t1, t2), fmaxf(t3, t4)), fmaxf(t5, t6));

    if (tmax < 0 || tmin > tmax) return false;
    t_out = (tmin >= 0.0f) ? tmin : tmax;
    return true;
}

void GetScreenRay(float mouse_x, float mouse_y, float width, float height, vec3_t& out_origin, vec3_t& out_dir) {
    float norm_x = (2.0f * mouse_x) / width - 1.0f;
    float norm_y = 1.0f - (2.0f * mouse_y) / height;

    float yaw = g_cam_rot.y * 3.14159265f / 180.0f;
    float pitch = g_cam_rot.x * 3.14159265f / 180.0f;

    vec3_t forward = {
        sinf(yaw) * cosf(pitch),
        -sinf(pitch),
        -cosf(yaw) * cosf(pitch),
        0.0f
    };

    vec3_t right = { cosf(yaw), 0.0f, sinf(yaw), 0.0f };
    vec3_t up = vec3_cross(right, forward);

    float fov_factor = tanf(60.0f / 360.0f * 3.14159265f);
    float aspect = (height > 0.0f) ? (width / height) : 1.0f;

    vec3_t ray_dir = vec3_add(
        vec3_scale(forward, 1.0f),
        vec3_add(
            vec3_scale(right, norm_x * fov_factor * aspect),
            vec3_scale(up, norm_y * fov_factor)
        )
    );

    out_origin = g_cam_pos;
    out_dir = vec3_normalize(ray_dir);
}

// Converts 2D viewport mouse coordinates into the two planar world coordinates (u, v) for that ortho view:
// view_idx 0 = Top View (u = X, v = Z)
// view_idx 1 = Front View (u = X, v = Y)
// view_idx 2 = Side View (u = Z, v = Y)
void ScreenToOrthoWorld(int ortho_idx, float rel_x, float rel_y, float width, float height, float& out_u, float& out_v) {
    float aspect = (height > 0.0f) ? (width / height) : 1.0f;
    float size = 50.0f * g_ortho_zoom[ortho_idx];
    float ndc_x = (2.0f * rel_x / width) - 1.0f;
    float ndc_y = 1.0f - (2.0f * rel_y / height);

    float view_x = ndc_x * size * aspect - g_ortho_pan[ortho_idx].x;
    float view_y = ndc_y * size - g_ortho_pan[ortho_idx].y;

    if (ortho_idx == 0) { // Top View (X / Z): glRotatef(90, 1, 0, 0) maps world (X, -Z) -> screen (X, Y)
        out_u = view_x;
        out_v = -view_y;
    } else if (ortho_idx == 1) { // Front View (X / Y): maps world (X, Y) -> screen (X, Y)
        out_u = view_x;
        out_v = view_y;
    } else { // Side View (Z / Y): glRotatef(90, 0, 1, 0) maps world (Z, Y) -> screen (X, Y)
        out_u = view_x;
        out_v = view_y;
    }
}

void HandleCameraControls(ImVec2 size) {
    (void)size;
    ImGuiIO& io = ImGui::GetIO();
    if (!ImGui::IsWindowHovered()) return;

    if (ImGui::IsMouseDragging(ImGuiMouseButton_Right) ||
        (g_active_tool == TOOL_CAMERA && ImGui::IsMouseDragging(ImGuiMouseButton_Left))) {
        g_cam_rot.y += io.MouseDelta.x * 0.25f;
        g_cam_rot.x += io.MouseDelta.y * 0.25f;
        g_cam_rot.x = fmaxf(-89.0f, fminf(89.0f, g_cam_rot.x));
    }

    float speed = io.KeyShift ? 2.5f : 1.0f;
    float yaw_rad = g_cam_rot.y * 3.14159265f / 180.0f;
    float pitch_rad = g_cam_rot.x * 3.14159265f / 180.0f;
    vec3_t forward = { sinf(yaw_rad) * cosf(pitch_rad), -sinf(pitch_rad), -cosf(yaw_rad) * cosf(pitch_rad), 0.0f };
    vec3_t right = { cosf(yaw_rad), 0.0f, sinf(yaw_rad), 0.0f };

    if (ImGui::IsKeyDown(ImGuiKey_W)) g_cam_pos = vec3_add(g_cam_pos, vec3_scale(forward, speed));
    if (ImGui::IsKeyDown(ImGuiKey_S)) g_cam_pos = vec3_add(g_cam_pos, vec3_scale(forward, -speed));
    if (ImGui::IsKeyDown(ImGuiKey_D)) g_cam_pos = vec3_add(g_cam_pos, vec3_scale(right, speed));
    if (ImGui::IsKeyDown(ImGuiKey_A)) g_cam_pos = vec3_add(g_cam_pos, vec3_scale(right, -speed));
    if (ImGui::IsKeyDown(ImGuiKey_E) || ImGui::IsKeyDown(ImGuiKey_Space)) g_cam_pos.y += speed;
    if (ImGui::IsKeyDown(ImGuiKey_Q)) g_cam_pos.y -= speed;
}

void CommitPendingBrush() {
    if (!g_has_pending_brush) return;
    NormalizeAABB(g_pending_brush_bounds);
    EditorBrush b = {};
    b.bounds = g_pending_brush_bounds;
    b.color = FloatRGBToU32(g_new_brush_color);
    std::strncpy(b.texture, g_new_brush_texture, sizeof(b.texture) - 1);
    b.contract = g_new_brush_contract;
    g_brushes.push_back(b);
    g_selected_brush = (int)g_brushes.size() - 1;
    g_selected_entity = -1;
    g_has_pending_brush = false;
}

void HandleOrthoInteraction(int ortho_idx, ImVec2 pane_pos, ImVec2 size) {
    ImGuiIO& io = ImGui::GetIO();
    bool hovered = ImGui::IsWindowHovered();

    if (hovered && io.MouseWheel != 0.0f) {
        g_ortho_zoom[ortho_idx] -= io.MouseWheel * 0.08f * g_ortho_zoom[ortho_idx];
        g_ortho_zoom[ortho_idx] = fmaxf(0.05f, fminf(12.0f, g_ortho_zoom[ortho_idx]));
    }

    if (hovered && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle) || ImGui::IsMouseDragging(ImGuiMouseButton_Right))) {
        float scale = (50.0f * g_ortho_zoom[ortho_idx]) * (2.0f / fmaxf(1.0f, size.y));
        g_ortho_pan[ortho_idx].x += io.MouseDelta.x * scale;
        g_ortho_pan[ortho_idx].y -= io.MouseDelta.y * scale;
    }

    float rel_x = io.MousePos.x - pane_pos.x;
    float rel_y = io.MousePos.y - pane_pos.y;
    float world_u = 0.0f, world_v = 0.0f;
    ScreenToOrthoWorld(ortho_idx, rel_x, rel_y, size.x, size.y, world_u, world_v);

    // Left-click interactions in 2D Ortho Viewports (Hammer workflow)
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float snapped_u = SnapToGrid(world_u, g_grid_units);
        float snapped_v = SnapToGrid(world_v, g_grid_units);

        if (g_active_tool == TOOL_ENTITY) {
            EditorEntity ent = {};
            std::strncpy(ent.classname, kEntityTemplates[g_entity_template_idx], sizeof(ent.classname) - 1);
            ent.position = { 0.0f, 4.0f, 0.0f, 0.0f };
            if (ortho_idx == 0) { ent.position.x = snapped_u; ent.position.z = snapped_v; }
            else if (ortho_idx == 1) { ent.position.x = snapped_u; ent.position.y = snapped_v; }
            else { ent.position.z = snapped_u; ent.position.y = snapped_v; }
            std::snprintf(ent.targetname, sizeof(ent.targetname), "ent_%zu", g_entities.size());
            g_entities.push_back(ent);
            g_selected_entity = (int)g_entities.size() - 1;
            g_selected_brush = -1;
        }
        else if (g_active_tool == TOOL_BLOCK) {
            g_ortho_dragging = true;
            g_ortho_drag_view = ortho_idx;
            g_ortho_drag_start_u = snapped_u;
            g_ortho_drag_start_v = snapped_v;
            if (!g_has_pending_brush) {
                g_pending_brush_bounds = { {-8.0f, 0.0f, -8.0f, 0.0f}, {8.0f, 16.0f, 8.0f, 0.0f} };
                g_has_pending_brush = true;
            }
            if (ortho_idx == 0) {
                g_pending_brush_bounds.min.x = snapped_u; g_pending_brush_bounds.max.x = snapped_u + g_grid_units;
                g_pending_brush_bounds.min.z = snapped_v; g_pending_brush_bounds.max.z = snapped_v + g_grid_units;
            } else if (ortho_idx == 1) {
                g_pending_brush_bounds.min.x = snapped_u; g_pending_brush_bounds.max.x = snapped_u + g_grid_units;
                g_pending_brush_bounds.min.y = snapped_v; g_pending_brush_bounds.max.y = snapped_v + g_grid_units;
            } else {
                g_pending_brush_bounds.min.z = snapped_u; g_pending_brush_bounds.max.z = snapped_u + g_grid_units;
                g_pending_brush_bounds.min.y = snapped_v; g_pending_brush_bounds.max.y = snapped_v + g_grid_units;
            }
        }
        else { // TOOL_SELECT (or default)
            int hit_ent = -1;
            for (size_t i = 0; i < g_entities.size(); ++i) {
                float eu = (ortho_idx == 2) ? g_entities[i].position.z : g_entities[i].position.x;
                float ev = (ortho_idx == 0) ? g_entities[i].position.z : g_entities[i].position.y;
                if (fabsf(world_u - eu) <= 3.0f && fabsf(world_v - ev) <= 3.0f) {
                    hit_ent = (int)i;
                    break;
                }
            }
            if (hit_ent != -1) {
                g_selected_entity = hit_ent;
                g_selected_brush = -1;
                g_ortho_dragging = true;
                g_ortho_drag_view = ortho_idx;
                g_ortho_drag_start_u = world_u;
                g_ortho_drag_start_v = world_v;
                g_drag_initial_ent_pos = g_entities[hit_ent].position;
            } else {
                int hit_brush = -1;
                for (int i = (int)g_brushes.size() - 1; i >= 0; --i) {
                    const auto& b = g_brushes[i].bounds;
                    float min_u = (ortho_idx == 2) ? b.min.z : b.min.x;
                    float max_u = (ortho_idx == 2) ? b.max.z : b.max.x;
                    float min_v = (ortho_idx == 0) ? b.min.z : b.min.y;
                    float max_v = (ortho_idx == 0) ? b.max.z : b.max.y;
                    if (world_u >= min_u && world_u <= max_u && world_v >= min_v && world_v <= max_v) {
                        hit_brush = i;
                        break;
                    }
                }
                g_selected_brush = hit_brush;
                if (hit_brush != -1) {
                    g_selected_entity = -1;
                    g_ortho_dragging = true;
                    g_ortho_drag_view = ortho_idx;
                    g_ortho_drag_start_u = world_u;
                    g_ortho_drag_start_v = world_v;
                    g_drag_initial_aabb = g_brushes[hit_brush].bounds;
                }
            }
        }
    }

    if (g_ortho_dragging && g_ortho_drag_view == ortho_idx) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (g_active_tool == TOOL_BLOCK && g_has_pending_brush) {
                float cur_u = SnapToGrid(world_u, g_grid_units);
                float cur_v = SnapToGrid(world_v, g_grid_units);
                float min_u = fminf(g_ortho_drag_start_u, cur_u);
                float max_u = fmaxf(g_ortho_drag_start_u, cur_u);
                float min_v = fminf(g_ortho_drag_start_v, cur_v);
                float max_v = fmaxf(g_ortho_drag_start_v, cur_v);
                if (max_u - min_u < g_grid_units) max_u = min_u + g_grid_units;
                if (max_v - min_v < g_grid_units) max_v = min_v + g_grid_units;

                if (ortho_idx == 0) {
                    g_pending_brush_bounds.min.x = min_u; g_pending_brush_bounds.max.x = max_u;
                    g_pending_brush_bounds.min.z = min_v; g_pending_brush_bounds.max.z = max_v;
                } else if (ortho_idx == 1) {
                    g_pending_brush_bounds.min.x = min_u; g_pending_brush_bounds.max.x = max_u;
                    g_pending_brush_bounds.min.y = min_v; g_pending_brush_bounds.max.y = max_v;
                } else {
                    g_pending_brush_bounds.min.z = min_u; g_pending_brush_bounds.max.z = max_u;
                    g_pending_brush_bounds.min.y = min_v; g_pending_brush_bounds.max.y = max_v;
                }
            }
            else if (g_active_tool == TOOL_SELECT) {
                float du = SnapToGrid(world_u - g_ortho_drag_start_u, g_grid_units);
                float dv = SnapToGrid(world_v - g_ortho_drag_start_v, g_grid_units);
                if (g_selected_brush >= 0 && g_selected_brush < (int)g_brushes.size()) {
                    auto& b = g_brushes[g_selected_brush].bounds;
                    b = g_drag_initial_aabb;
                    if (ortho_idx == 0) { b.min.x += du; b.max.x += du; b.min.z += dv; b.max.z += dv; }
                    else if (ortho_idx == 1) { b.min.x += du; b.max.x += du; b.min.y += dv; b.max.y += dv; }
                    else { b.min.z += du; b.max.z += du; b.min.y += dv; b.max.y += dv; }
                }
                else if (g_selected_entity >= 0 && g_selected_entity < (int)g_entities.size()) {
                    auto& p = g_entities[g_selected_entity].position;
                    p = g_drag_initial_ent_pos;
                    if (ortho_idx == 0) { p.x += du; p.z += dv; }
                    else if (ortho_idx == 1) { p.x += du; p.y += dv; }
                    else { p.z += du; p.y += dv; }
                }
            }
        } else {
            g_ortho_dragging = false;
            g_ortho_drag_view = -1;
        }
    }
}

// --- [ DRAWING HELPERS ] ---

void DrawCelestialGrids(float step, float range) {
    if (step < 1.0f) step = 1.0f;
    glDisable(GL_DEPTH_TEST);
    glBegin(GL_LINES);
    for (float i = -range; i <= range; i += step) {
        if (fabsf(i) < 0.001f) {
            glColor3f(0.83f, 0.71f, 0.23f); // Gold Primary origin axis
        } else if (fmodf(fabsf(i), 64.0f) < 0.001f) {
            glColor3f(0.10f, 0.36f, 0.25f); // Major 64-unit Hammer block lines
        } else {
            glColor3f(0.04f, 0.18f, 0.13f); // Minor grid lines
        }
        glVertex3f(i, -range, 0.0f); glVertex3f(i, range, 0.0f);
        glVertex3f(-range, i, 0.0f); glVertex3f(range, i, 0.0f);
    }
    glEnd();

    glBegin(GL_LINE_STRIP);
    glColor4f(0.09f, 0.55f, 0.38f, 0.3f);
    for (int a = 0; a <= 360; a += 10) {
        float r = (float)a * 3.14159265f / 180.0f;
        glVertex3f(cosf(r) * 48.0f, sinf(r) * 48.0f, 0.0f);
    }
    glEnd();
}

void DrawWireframeAABB(const frog_aabb_t& aabb, uint32_t color, float line_width = 1.0f) {
    float r = ((color >> 16) & 0xFF) / 255.0f;
    float g = ((color >> 8)  & 0xFF) / 255.0f;
    float b = ( color        & 0xFF) / 255.0f;
    glColor3f(r, g, b);
    glLineWidth(line_width);

    glBegin(GL_LINES);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z); glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z); glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z); glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z); glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z);

    glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z); glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z); glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z); glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z); glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z);

    glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z); glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z); glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z); glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z); glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z);
    glEnd();
    glLineWidth(1.0f);
}

void DrawSolidAABB(const frog_aabb_t& aabb, uint32_t color) {
    float r = ((color >> 16) & 0xFF) / 255.0f;
    float g = ((color >> 8)  & 0xFF) / 255.0f;
    float b = ( color        & 0xFF) / 255.0f;

    glBegin(GL_QUADS);
    // Top face (+Y) - brightest
    glColor3f(r * 1.05f, g * 1.05f, b * 1.05f);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z);

    // Bottom face (-Y) - darkest
    glColor3f(r * 0.50f, g * 0.50f, b * 0.50f);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z);

    // Front face (+Z)
    glColor3f(r * 0.88f, g * 0.88f, b * 0.88f);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z);

    // Back face (-Z)
    glColor3f(r * 0.78f, g * 0.78f, b * 0.78f);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z);

    // Right face (+X)
    glColor3f(r * 0.70f, g * 0.70f, b * 0.70f);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.max.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.min.z);
    glVertex3f(aabb.max.x, aabb.max.y, aabb.max.z);

    // Left face (-X)
    glColor3f(r * 0.65f, g * 0.65f, b * 0.65f);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.min.z);
    glVertex3f(aabb.min.x, aabb.min.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.max.z);
    glVertex3f(aabb.min.x, aabb.max.y, aabb.min.z);
    glEnd();
}

// --- [ VIEWPORT RENDERING PIPELINE ] ---
void RenderViewport(int view_id, int x, int y, int width, int height) {
    glViewport(x, y, width, height);
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    float aspect = (height > 0) ? ((float)width / (float)height) : 1.0f;

    if (view_id == 0) { // 3D Perspective Viewport
        float fH = tanf(60.0f / 360.0f * 3.14159265f) * 0.1f;
        float fW = fH * aspect;
        glFrustum(-fW, fW, -fH, fH, 0.1f, 2000.0f);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glRotatef(g_cam_rot.x, 1.0f, 0.0f, 0.0f);
        glRotatef(g_cam_rot.y, 0.0f, 1.0f, 0.0f);
        glTranslatef(-g_cam_pos.x, -g_cam_pos.y, -g_cam_pos.z);

        glPushMatrix();
        glRotatef(90.0f, 1.0f, 0.0f, 0.0f);
        DrawCelestialGrids(g_grid_units, 256.0f);
        glPopMatrix();

        glEnable(GL_DEPTH_TEST);
    } 
    else { // 2D Orthographic Views (Hammer Top X/Z, Front X/Y, Side Z/Y)
        glDisable(GL_DEPTH_TEST);
        float size = 50.0f * g_ortho_zoom[view_id - 1];
        glOrtho(-size * aspect, size * aspect, -size, size, -2000.0f, 2000.0f);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glTranslatef(g_ortho_pan[view_id - 1].x, g_ortho_pan[view_id - 1].y, 0.0f);

        // Draw the 2D celestial grid in screen-aligned ortho plane BEFORE rotating world axes!
        DrawCelestialGrids(g_grid_units, 512.0f);

        if (view_id == 1) { // Top View (X / Z)
            glRotatef(90.0f, 1.0f, 0.0f, 0.0f);
        } else if (view_id == 3) { // Side View (Z / Y)
            glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
        }
    }

    // Draw Level Brushes
    for (size_t i = 0; i < g_brushes.size(); ++i) {
        bool is_sel = (g_selected_brush == (int)i);
        uint32_t color = g_brushes[i].color;

        if (view_id == 0 && g_view_mode[0] != RENDER_WIREFRAME) {
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            DrawSolidAABB(g_brushes[i].bounds, color);
            DrawWireframeAABB(g_brushes[i].bounds, is_sel ? 0xFFFF2222 : 0xFF152520, is_sel ? 2.0f : 1.0f);
        } else {
            DrawWireframeAABB(g_brushes[i].bounds, is_sel ? 0xFFFF2222 : color, is_sel ? 2.0f : 1.0f);
        }
    }

    // Draw Pending Hammer Block Tool Brush (Cyan/Gold preview)
    if (g_has_pending_brush) {
        DrawWireframeAABB(g_pending_brush_bounds, 0xFF00FFFF, 2.0f);
    }

    // Draw Point Entities
    for (size_t i = 0; i < g_entities.size(); ++i) {
        const auto& ent = g_entities[i];
        bool is_sel = (g_selected_entity == (int)i);
        frog_aabb_t bounds = {
            { ent.position.x - 1.5f, ent.position.y - 1.5f, ent.position.z - 1.5f, 0.0f },
            { ent.position.x + 1.5f, ent.position.y + 1.5f, ent.position.z + 1.5f, 0.0f }
        };
        uint32_t ent_col = is_sel ? 0xFFFF2222 : 0xFFE5C03B;
        if (view_id == 0 && g_view_mode[0] != RENDER_WIREFRAME) {
            DrawSolidAABB(bounds, ent_col);
        }
        DrawWireframeAABB(bounds, is_sel ? 0xFFFFFFFF : ent_col, is_sel ? 2.0f : 1.5f);
    }

    // Draw 3D Camera Indicator inside the 2D Ortho Viewports (Hammer style)
    if (view_id > 0) {
        frog_aabb_t cam_box = {
            { g_cam_pos.x - 1.2f, g_cam_pos.y - 1.2f, g_cam_pos.z - 1.2f, 0.0f },
            { g_cam_pos.x + 1.2f, g_cam_pos.y + 1.2f, g_cam_pos.z + 1.2f, 0.0f }
        };
        DrawWireframeAABB(cam_box, 0xFF00E5FF, 1.5f);
        float yaw = g_cam_rot.y * 3.14159265f / 180.0f;
        float pitch = g_cam_rot.x * 3.14159265f / 180.0f;
        vec3_t fwd = { sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch), 0.0f };
        glBegin(GL_LINES);
        glColor3f(0.0f, 0.9f, 1.0f);
        glVertex3f(g_cam_pos.x, g_cam_pos.y, g_cam_pos.z);
        glVertex3f(g_cam_pos.x + fwd.x * 12.0f, g_cam_pos.y + fwd.y * 12.0f, g_cam_pos.z + fwd.z * 12.0f);
        glEnd();
    }

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

// --- [ ACTIVE DIRECT-LOADING VIEWPORT SPLASH RENDERER ] ---
void RenderActiveSplashScreen(ImGuiIO& io) {
    (void)io;
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("SplashWindow", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground);

    ImDrawList* draw_list = ImGui::GetWindowDrawList();

    if (g_splash_texture != 0 && g_splash_height > 0) {
        float img_aspect = (float)g_splash_width / (float)g_splash_height;
        float vp_aspect = viewport->Size.x / viewport->Size.y;
        
        ImVec2 p_min = viewport->Pos;
        ImVec2 p_max = ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y);

        if (vp_aspect > img_aspect) {
            float w = viewport->Size.y * img_aspect;
            float x_offset = (viewport->Size.x - w) / 2.0f;
            p_min.x += x_offset;
            p_max.x = p_min.x + w;
        } else {
            float h = viewport->Size.x / img_aspect;
            float y_offset = (viewport->Size.y - h) / 2.0f;
            p_min.y += y_offset;
            p_max.y = p_min.y + h;
        }
        
        draw_list->AddImage((ImTextureID)(uintptr_t)g_splash_texture, p_min, p_max);
    }

    ImVec2 center = ImVec2(viewport->Size.x / 2.0f, viewport->Size.y / 2.0f);
    float time_val = g_splash_timer * 1.5f;
    for (int i = 0; i < 2; i++) {
        float r = 240.0f + (i * 30.0f);
        draw_list->AddCircle(center, r, ImGui::GetColorU32(ImVec4(0.83f, 0.71f, 0.23f, 0.15f)), 64, 1.0f);
        
        float pt_x = center.x + cosf(time_val * (0.8f - i * 0.1f)) * r;
        float pt_y = center.y + sinf(time_val * (0.8f - i * 0.1f)) * r;
        draw_list->AddCircleFilled(ImVec2(pt_x, pt_y), 4.0f, ImGui::GetColorU32(ImVec4(0.09f, 0.55f, 0.38f, 0.50f)), 16);
    }

    ImVec2 loading_pos = ImVec2(40.0f, viewport->Size.y - 60.0f);
    draw_list->AddText(ImGui::GetFont(), 24.0f, loading_pos, 
                       ImGui::GetColorU32(ImVec4(0.2f, 0.9f, 0.3f, 0.90f)), "Loading...");

    ImGui::End();
}

int main(int argc, char* argv[]) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO) < 0) {
        std::cerr << "SDL Init Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "TIMEPIECE - Hammer Level Editor (Sega Dreamcast)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1440, 810,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

#ifdef __APPLE__
    SDL_Surface* app_icon = LoadICNSAsSDLSurface("resources/timepiece_darwin.icns");
    if (app_icon) {
        SDL_SetWindowIcon(window, app_icon);
        SDL_FreeSurface(app_icon);
    }
#endif

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    ApplyCosmicJadeTheme();

    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL2_Init();

#ifdef __APPLE__
    g_splash_texture = LoadPNGNativeMacOS("resources/timepiece_splash.png", &g_splash_width, &g_splash_height);
#endif

    std::ifstream test_proj("projects/musivis_clock_test.tpc");
    if (test_proj.is_open()) {
        test_proj.close();
        LoadTimePieceProject("projects/musivis_clock_test.tpc", g_brushes, g_entities);
    } else {
        g_brushes.push_back({ {{-40.0f, -4.0f, -40.0f, 0.0f}, {40.0f, 0.0f, 40.0f, 0.0f}}, 0xFF3A5F4B, "stone_base", -1 });
        g_entities.push_back({ "info_player_start", {0.0f, 2.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, "spawn1", "" });
    }

    world_clock_init(&wc);
    ScanGamesDirectory();

    bool running = true;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) {
                running = false;
            }
            if (event.type == SDL_DROPFILE) {
                char* dropped_path = event.drop.file;
                std::string path_str(dropped_path);
                if (path_str.length() >= 4 && path_str.rfind(".tpc") == path_str.length() - 4) {
                    LoadTimePieceProject(path_str, g_brushes, g_entities);
                    g_app_state = STATE_EDITOR; 
                }
                else if (path_str.length() >= 4 && path_str.rfind(".fmp") == path_str.length() - 4) {
                    ImportLevelBinary(path_str.c_str(), g_brushes, g_entities);
                    g_app_state = STATE_EDITOR;
                }
                SDL_free(dropped_path);
            }
        }

        world_clock_update(&wc);
        SimulateAudioTelemetry(wc.delta_time);

        ImGui_ImplOpenGL2_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        // Global Hammer keyboard shortcuts when not typing in a text box
        if (g_app_state == STATE_EDITOR && !io.WantTextInput) {
            if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_S)) g_active_tool = TOOL_SELECT;
            if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_B)) g_active_tool = TOOL_BLOCK;
            if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_E)) g_active_tool = TOOL_ENTITY;
            if (io.KeyShift && ImGui::IsKeyPressed(ImGuiKey_C)) g_active_tool = TOOL_CAMERA;

            // Hammer Grid Bracket Stepping: '[' halves grid, ']' doubles grid
            if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket)) {
                g_grid_units = fmaxf(1.0f, g_grid_units * 0.5f);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_RightBracket)) {
                g_grid_units = fminf(128.0f, g_grid_units * 2.0f);
            }

            // Enter commits pending brush in Block Tool
            if (ImGui::IsKeyPressed(ImGuiKey_Enter) && g_has_pending_brush) {
                CommitPendingBrush();
            }

            // Delete / Backspace deletes selected Brush or Entity
            if (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) {
                if (g_selected_brush >= 0 && g_selected_brush < (int)g_brushes.size()) {
                    g_brushes.erase(g_brushes.begin() + g_selected_brush);
                    g_selected_brush = -1;
                } else if (g_selected_entity >= 0 && g_selected_entity < (int)g_entities.size()) {
                    g_entities.erase(g_entities.begin() + g_selected_entity);
                    g_selected_entity = -1;
                }
            }

            // Ctrl+D / Cmd+D duplicates selected Brush or Entity
            if ((io.KeyCtrl || io.KeySuper) && ImGui::IsKeyPressed(ImGuiKey_D)) {
                float offset = g_grid_snap ? g_grid_units : 8.0f;
                if (g_selected_brush >= 0 && g_selected_brush < (int)g_brushes.size()) {
                    EditorBrush copy = g_brushes[g_selected_brush];
                    copy.bounds.min.x += offset; copy.bounds.max.x += offset;
                    copy.bounds.min.z += offset; copy.bounds.max.z += offset;
                    g_brushes.push_back(copy);
                    g_selected_brush = (int)g_brushes.size() - 1;
                } else if (g_selected_entity >= 0 && g_selected_entity < (int)g_entities.size()) {
                    EditorEntity copy = g_entities[g_selected_entity];
                    copy.position.x += offset; copy.position.z += offset;
                    g_entities.push_back(copy);
                    g_selected_entity = (int)g_entities.size() - 1;
                }
            }
        }

        if (g_app_state == STATE_SPLASH_SCREEN) {
            g_splash_timer += io.DeltaTime;
            glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            
            RenderActiveSplashScreen(io);

            if (g_splash_timer > 3.5f || ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Space)) {
                if (g_splash_texture != 0) {
                    glDeleteTextures(1, &g_splash_texture);
                    g_splash_texture = 0;
                }
                g_app_state = STATE_LAUNCHER;
            }
        } 
        else if (g_app_state == STATE_LAUNCHER) {
            glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            ImGuiViewport* vp = ImGui::GetMainViewport();
            ImGui::SetNextWindowPos(ImVec2(vp->Size.x / 2.0f - 300.0f, vp->Size.y / 2.0f - 200.0f));
            ImGui::SetNextWindowSize(ImVec2(600.0f, 400.0f));
            
            ImGui::Begin("TIMEPIECE - Project Selector Launcher", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize);
            ImGui::Text("Active Hardware Pipeline Launcher");
            ImGui::Separator();

            ImGui::Columns(2, "launcher_split", true);
            
            ImGui::Text("Discovered Game Projects:");
            ImGui::BeginChild("scanned_games_child", ImVec2(0, 250.0f), true);
            for (const auto& game : g_scanned_games) {
                if (ImGui::Selectable(game.c_str(), g_active_game == game)) {
                    g_active_game = game;
                    g_active_game_path = "../../GAMES/" + game;
                }
            }
            ImGui::EndChild();

            if (!g_active_game.empty()) {
                if (ImGui::Button("Load Selected Game", ImVec2(-1, 0))) {
                    g_app_state = STATE_EDITOR; 
                }
            }

            ImGui::NextColumn();

            ImGui::Text("Create New Game Project:");
            static char new_game_name[64] = "";
            ImGui::InputText("Project Name", new_game_name, 64);
            if (ImGui::Button("Generate Structure", ImVec2(-1, 0))) {
                if (CreateNewGameProject(new_game_name)) {
                    g_active_game = new_game_name;
                    g_active_game_path = "../../GAMES/" + g_active_game;
                    g_app_state = STATE_EDITOR;
                }
            }
            ImGui::Separator();
            ImGui::TextWrapped("Dragging a '.tpc' project file directly onto this window will mount it.");

            ImGui::Columns(1);
            ImGui::End();
        } 
        else if (g_app_state == STATE_EDITOR) {
            glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
            glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            ImGui::SetNextWindowPos(ImGui::GetMainViewport()->WorkPos);
            ImGui::SetNextWindowSize(ImGui::GetMainViewport()->WorkSize);
            ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
            ImGui::Begin("TIMEPIECE_Base", nullptr, ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking | 
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | 
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus);
            
            ImGuiID dockspace_id = ImGui::GetID("BaseLayout");
            ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);

            if (ImGui::BeginMenuBar()) {
                if (ImGui::BeginMenu("Profile")) {
                    for (int p = 0; p < 3; ++p) {
                        bool active = (g_active_profile == (EngineProfile)p);
                        if (ImGui::MenuItem(kProfileNames[p], nullptr, active)) {
                            g_active_profile = (EngineProfile)p;
                        }
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("File")) {
                    if (ImGui::MenuItem("Load Test Map (projects/musivis_clock_test.tpc)")) {
                        LoadTimePieceProject("projects/musivis_clock_test.tpc", g_brushes, g_entities);
                    }
                    if (ImGui::MenuItem("Load Map from SHARED (.fmp)...")) {
                        ImportLevelBinary("../SHARED/level01.fmp", g_brushes, g_entities);
                    }
                    if (ImGui::MenuItem("Save Map to SHARED (.fmp)...")) {
                        ExportLevelBinary("../SHARED/level01.fmp", g_brushes, g_entities);
                        std::cout << "TIMEPIECE: Level successfully exported." << std::endl;
                    }
                    if (!g_active_game.empty() && ImGui::MenuItem("Import Map from Active Game romdisk...")) {
                        std::string in_fmp = g_active_game_path + "/romdisk/level01.fmp";
                        ImportLevelBinary(in_fmp.c_str(), g_brushes, g_entities);
                    }
                    if (!g_active_game.empty() && ImGui::MenuItem("Export Map to Active Game romdisk...")) {
                        std::string out_fmp = g_active_game_path + "/romdisk/level01.fmp";
                        ExportLevelBinary(out_fmp.c_str(), g_brushes, g_entities);
                        std::cout << "TIMEPIECE: Exported to " << out_fmp << std::endl;
                    }
                    ImGui::Separator();
                    ImGui::TextDisabled("--- Universal Modding Suite ---");
                    if (ImGui::MenuItem("Import Valve 220 (.map)...")) {
                        ImportValve220Map("projects/custom_level.map", g_brushes, g_entities);
                    }
                    if (ImGui::MenuItem("Export Valve 220 (.map)...")) {
                        ExportValve220Map("projects/custom_level.map", g_brushes, g_entities);
                        std::cout << "TIMEPIECE: Exported Valve 220 .map to projects/custom_level.map" << std::endl;
                    }
                    if (ImGui::MenuItem("Open Half-Life BSP Entities (Instant Edit)...")) {
                        LoadBSPEntities("projects/c1a0.bsp", g_entities);
                    }
                    if (ImGui::MenuItem("Inject Half-Life BSP Entities (Instant Save)...")) {
                        InjectBSPEntities("projects/c1a0.bsp", "projects/c1a0_modded.bsp", g_entities);
                        std::cout << "TIMEPIECE: Injected entities into projects/c1a0_modded.bsp" << std::endl;
                    }
                    if (ImGui::MenuItem("Convert Map to Target Profile...")) {
                        std::string conv_out = (g_active_profile == PROFILE_WORLD_CLOCK) ? "projects/converted.fmp" : "projects/converted.map";
                        ConvertCurrentMapToTarget(g_active_profile, conv_out);
                        std::cout << "TIMEPIECE: Converted scene to target profile: " << kProfileNames[g_active_profile] << std::endl;
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("Back to Launcher")) {
                        g_app_state = STATE_LAUNCHER;
                    }
                    if (ImGui::MenuItem("Exit")) { running = false; }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Tools (Hammer)")) {
                    if (ImGui::MenuItem("Select Tool (Shift+S)", nullptr, g_active_tool == TOOL_SELECT)) g_active_tool = TOOL_SELECT;
                    if (ImGui::MenuItem("Block / Brush Tool (Shift+B)", nullptr, g_active_tool == TOOL_BLOCK)) g_active_tool = TOOL_BLOCK;
                    if (ImGui::MenuItem("Entity Tool (Shift+E)", nullptr, g_active_tool == TOOL_ENTITY)) g_active_tool = TOOL_ENTITY;
                    if (ImGui::MenuItem("3D Camera Tool (Shift+C)", nullptr, g_active_tool == TOOL_CAMERA)) g_active_tool = TOOL_CAMERA;
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("ClockSource DC")) {
                    if (ImGui::MenuItem("Optimize BSP Textures (Externalize to VQ WAD)...")) {
                        OptimizeBSPTexturesForDreamcast("projects/c1a0.bsp", "projects/c1a0_dc_opt.bsp");
                    }
                    if (ImGui::MenuItem("Batch Optimize WADs (Pyrite 64 VQ Engine)...")) {
                        std::cout << "TIMEPIECE: Running Pyrite 64 VQ Batch Pipeline..." << std::endl;
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Grid")) {
                    ImGui::MenuItem("Snap Active", nullptr, &g_grid_snap);
                    if (ImGui::BeginMenu("Grid Resolution ([ / ])")) {
                        if (ImGui::MenuItem("1 Unit", nullptr, g_grid_units == 1.0f)) g_grid_units = 1.0f;
                        if (ImGui::MenuItem("2 Units", nullptr, g_grid_units == 2.0f)) g_grid_units = 2.0f;
                        if (ImGui::MenuItem("4 Units", nullptr, g_grid_units == 4.0f)) g_grid_units = 4.0f;
                        if (ImGui::MenuItem("8 Units", nullptr, g_grid_units == 8.0f)) g_grid_units = 8.0f;
                        if (ImGui::MenuItem("16 Units", nullptr, g_grid_units == 16.0f)) g_grid_units = 16.0f;
                        if (ImGui::MenuItem("32 Units", nullptr, g_grid_units == 32.0f)) g_grid_units = 32.0f;
                        if (ImGui::MenuItem("64 Units", nullptr, g_grid_units == 64.0f)) g_grid_units = 64.0f;
                        ImGui::EndMenu();
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("View")) {
                    if (ImGui::MenuItem("3D Solid Shaded", nullptr, g_view_mode[0] == RENDER_FLAT)) g_view_mode[0] = RENDER_FLAT;
                    if (ImGui::MenuItem("3D Wireframe", nullptr, g_view_mode[0] == RENDER_WIREFRAME)) g_view_mode[0] = RENDER_WIREFRAME;
                    if (ImGui::MenuItem("Reset 2D Ortho Pan/Zoom")) {
                        for (int v = 0; v < 3; ++v) {
                            g_ortho_zoom[v] = 1.0f;
                            g_ortho_pan[v] = {0.0f, 0.0f, 0.0f, 0.0f};
                        }
                    }
                    ImGui::EndMenu();
                }

                ImGui::Separator();
                const char* tool_labels[] = { "SELECT (Shift+S)", "BLOCK (Shift+B)", "ENTITY (Shift+E)", "CAMERA (Shift+C)" };
                ImGui::TextColored(ImVec4(0.09f, 0.85f, 0.55f, 1.0f), "[%s]", kProfileNames[g_active_profile]);
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.83f, 0.71f, 0.23f, 1.0f), "| Tool: %s | Grid: %.0f u (%s) | Brushes: %zu | Entities: %zu",
                                   tool_labels[(int)g_active_tool], g_grid_units, g_grid_snap ? "SNAP" : "FREE",
                                   g_brushes.size(), g_entities.size());
                ImGui::EndMenuBar();
            }
            ImGui::End();

            // --- [ HAMMER TOOLBOX & ENTITY DIRECTORY ] ---
            ImGui::Begin("Entity Directory");
            ImGui::Text("Hammer Tool Mode:");
            if (ImGui::RadioButton("Select", g_active_tool == TOOL_SELECT)) g_active_tool = TOOL_SELECT;
            ImGui::SameLine();
            if (ImGui::RadioButton("Block", g_active_tool == TOOL_BLOCK)) g_active_tool = TOOL_BLOCK;
            ImGui::SameLine();
            if (ImGui::RadioButton("Entity", g_active_tool == TOOL_ENTITY)) g_active_tool = TOOL_ENTITY;
            ImGui::SameLine();
            if (ImGui::RadioButton("Cam", g_active_tool == TOOL_CAMERA)) g_active_tool = TOOL_CAMERA;

            ImGui::Separator();
            ImGui::Combo("Entity Class", &g_entity_template_idx, kEntityTemplates, kNumEntityTemplates);
            if (ImGui::Button("Spawn Point Entity", ImVec2(-1, 0))) {
                EditorEntity e = {};
                std::strncpy(e.classname, kEntityTemplates[g_entity_template_idx], sizeof(e.classname) - 1);
                e.position = { 0.0f, 2.0f, 0.0f, 0.0f };
                std::snprintf(e.targetname, sizeof(e.targetname), "ent_%zu", g_entities.size());
                g_entities.push_back(e);
                g_selected_entity = (int)g_entities.size() - 1;
                g_selected_brush = -1;
            }
            ImGui::Separator();
            for (size_t i = 0; i < g_entities.size(); ++i) {
                char label[64];
                snprintf(label, sizeof(label), "Entity %zu: %s", i, g_entities[i].classname);
                if (ImGui::Selectable(label, g_selected_entity == (int)i)) {
                    g_selected_entity = (int)i;
                    g_selected_brush = -1;
                }
            }
            ImGui::End();

            // --- [ SOLID GEOMETRY BRUSHES & BLOCK BUILDER ] ---
            ImGui::Begin("Solid Geometry Brushes");
            ImGui::InputText("New Texture", g_new_brush_texture, 32);
            ImGui::ColorEdit3("Brush Color", g_new_brush_color);
            if (ImGui::Button("Create Convex Brush")) {
                EditorBrush b = { {{-8.0f, 0.0f, -8.0f, 0.0f}, {8.0f, 16.0f, 8.0f, 0.0f}}, FloatRGBToU32(g_new_brush_color), "", g_new_brush_contract };
                std::strncpy(b.texture, g_new_brush_texture, sizeof(b.texture) - 1);
                g_brushes.push_back(b);
                g_selected_brush = (int)g_brushes.size() - 1;
                g_selected_entity = -1;
            }
            if (g_has_pending_brush) {
                ImGui::SameLine();
                if (ImGui::Button("Commit Block (Enter)")) {
                    CommitPendingBrush();
                }
            }
            ImGui::Separator();
            for (size_t i = 0; i < g_brushes.size(); ++i) {
                char label[64];
                snprintf(label, sizeof(label), "Brush %zu: (%s)", i, g_brushes[i].texture);
                if (ImGui::Selectable(label, g_selected_brush == (int)i)) {
                    g_selected_brush = (int)i;
                    g_selected_entity = -1;
                }
            }
            ImGui::End();

            // --- [ SELECTED NODE INSPECTOR ] ---
            ImGui::Begin("Selected Node Properties");
            if (g_selected_entity >= 0 && g_selected_entity < (int)g_entities.size()) {
                auto& ent = g_entities[g_selected_entity];
                ImGui::InputText("Target Class", ent.classname, 32);
                if (ImGui::DragFloat3("Coord Position", &ent.position.x, 0.5f)) {
                    ent.position.x = SnapToGrid(ent.position.x, g_grid_units);
                    ent.position.y = SnapToGrid(ent.position.y, g_grid_units);
                    ent.position.z = SnapToGrid(ent.position.z, g_grid_units);
                }
                ImGui::DragFloat3("Rotation (PYR)", &ent.rotation.x, 1.0f);
                ImGui::InputText("Target Name", ent.targetname, 32);
                ImGui::InputText("Trigger Target", ent.target, 32);
                ImGui::InputText("Model / Submodel", ent.model, 32);
                ImGui::InputText("Message / Title", ent.message, 64);
                ImGui::InputInt("Spawnflags", &ent.spawnflags);
                if (g_active_profile == PROFILE_CLOCKSRC_DC) {
                    ImGui::TextColored(ImVec4(0.09f, 0.85f, 0.55f, 1.0f), "World Clock: 44.1kHz AICA Playhead Slaved");
                }
                if (ImGui::Button("Delete Entity (Del)")) {
                    g_entities.erase(g_entities.begin() + g_selected_entity);
                    g_selected_entity = -1;
                }
            } 
            else if (g_selected_brush >= 0 && g_selected_brush < (int)g_brushes.size()) {
                auto& b = g_brushes[g_selected_brush];
                ImGui::Text("AABB Geometric Bounds");
                if (ImGui::DragFloat3("AABB Min", &b.bounds.min.x, 0.5f)) {
                    b.bounds.min.x = SnapToGrid(b.bounds.min.x, g_grid_units);
                    b.bounds.min.y = SnapToGrid(b.bounds.min.y, g_grid_units);
                    b.bounds.min.z = SnapToGrid(b.bounds.min.z, g_grid_units);
                }
                if (ImGui::DragFloat3("AABB Max", &b.bounds.max.x, 0.5f)) {
                    b.bounds.max.x = SnapToGrid(b.bounds.max.x, g_grid_units);
                    b.bounds.max.y = SnapToGrid(b.bounds.max.y, g_grid_units);
                    b.bounds.max.z = SnapToGrid(b.bounds.max.z, g_grid_units);
                }
                ImGui::InputText("Texture Key", b.texture, 32);
                float col_rgb[3];
                U32ToFloatRGB(b.color, col_rgb);
                if (ImGui::ColorEdit3("Surface Color", col_rgb)) {
                    b.color = FloatRGBToU32(col_rgb);
                }
                const char* contracts[] = { "Use Global (-1)", "Opaque (0)", "3dfx Glide (1)", "Saturn MIPS (2)", "Paradox Warp (3)" };
                int contract_ui = b.contract + 1;
                if (contract_ui < 0 || contract_ui > 4) contract_ui = 0;
                if (ImGui::Combo("Shader Contract", &contract_ui, contracts, 5)) {
                    b.contract = contract_ui - 1;
                }
                if (ImGui::Button("Delete Brush (Del)")) {
                    g_brushes.erase(g_brushes.begin() + g_selected_brush);
                    g_selected_brush = -1;
                }
            } else {
                ImGui::TextDisabled("Select a Brush or Entity in any viewport.");
            }
            ImGui::End();

            // --- [ CHRONO-AUDIO DECK ] ---
            ImGui::Begin("Chrono-Audio Deck");
            ImGui::Text("AICA SPU Wave Signal Telemetry");
            
            ImGui::ProgressBar(wc.sub_bass, ImVec2(-1, 0), "Sub-Bass (MOD_SRC_SUB_BASS)");
            ImGui::ProgressBar(wc.mids, ImVec2(-1, 0), "Mids (MOD_SRC_MIDS)");
            ImGui::ProgressBar(wc.treble, ImVec2(-1, 0), "Treble (MOD_SRC_TREBLE)");
            ImGui::ProgressBar(wc.mid_energy, ImVec2(-1, 0), "Stereo Mid-Center (MOD_SRC_MID_CENTER)");
            ImGui::ProgressBar(wc.side_energy, ImVec2(-1, 0), "Stereo Side-Width (MOD_SRC_SIDE_WIDTH)");
            
            ImGui::Text("SPU Panning Bias: %s", wc.pan_bias > 0.05f ? "Right Shift" : (wc.pan_bias < -0.05f ? "Left Shift" : "Mono Center"));
            ImGui::SliderFloat("Panning Trace", &wc.pan_bias, -1.0f, 1.0f, "Pan Bias: %.2f");

            ImGui::Separator();
            ImGui::Text("AICA Emulated Tape Transport Controls");
            if (g_audio_deck.is_playing) {
                if (ImGui::Button("Pause Deck")) {
                    g_audio_deck.is_playing = false;
                }
            } else {
                if (ImGui::Button("Play Deck")) {
                    g_audio_deck.is_playing = true;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Rewind")) {
                g_audio_deck.current_time = 0.0f;
            }

            ImGui::Text("Timeline Position: %.2f / %.2f seconds", g_audio_deck.current_time, g_audio_deck.duration);
            
            ImGui::Separator();
            ImGui::Text("Signal Modulation Routing Matrix");
            const char* src_names[] = { "Sub-Bass", "Mids", "Treble", "Master Peak", "Mid-Center", "Side-Width", "None" };
            const char* dest_names[] = { "Ambient Light Gain", "Stroke Jitter", "VMU LCD VU Bar", "Mesh Displacement" };

            for (int i = 0; i < MOD_DEST_COUNT; ++i) {
                int current_src = (int)g_mod_matrix[i];
                if (ImGui::Combo(dest_names[i], &current_src, src_names, 7)) {
                    g_mod_matrix[i] = (ModSource)current_src;
                }
            }
            ImGui::End();

            // --- [ TELEMETRY GATES ] ---
            ImGui::Begin("Telemetry Gates (SPU Trigger Hysteresis)");
            for (int i = 0; i < 4; i++) {
                ImGui::PushID(i);
                char bar_label[64];
                snprintf(bar_label, sizeof(bar_label), "Gate [%d]: %s", i, wc.gates[i].is_open ? "OPEN (Active)" : "CLOSED");
                
                if (ImGui::CollapsingHeader(bar_label, ImGuiTreeNodeFlags_DefaultOpen)) {
                    int source_selection = (int)wc.gates[i].source;
                    if (ImGui::Combo("Signal Source", &source_selection, src_names, 7)) {
                        wc.gates[i].source = (ModSource)source_selection;
                    }
                    ImGui::SliderFloat("Threshold", &wc.gates[i].threshold, 0.0f, 1.0f, "Limit: %.2f");
                    ImGui::SliderFloat("Hysteresis", &wc.gates[i].hysteresis, 0.0f, 0.5f, "Delta: %.2f");
                    
                    ImGui::Text("Gate Status: ");
                    ImGui::SameLine();
                    if (wc.gates[i].is_open) {
                        ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.3f, 1.0f), "OPEN (Trigger active)");
                    } else {
                        ImGui::TextColored(ImVec4(0.9f, 0.2f, 0.2f, 1.0f), "CLOSED");
                    }
                }
                ImGui::PopID();
            }
            ImGui::End();

            // --- [ TIME-STREAM TIMELINE ] ---
            ImGui::Begin("Time-Stream Timeline");
            ImGui::Text("Chrono-Events (Sequence Map)");
            if (ImGui::Button("Add Sequence Event")) {
                g_entities.push_back({ "trigger_chrono_relay", {0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, "timeline_relay", "" });
            }
            
            ImGui::Separator();
            for (size_t i = 0; i < g_entities.size(); ++i) {
                char bar_label[64];
                snprintf(bar_label, sizeof(bar_label), "Seq %zu: %s", i, g_entities[i].classname);
                float position_ratio = (g_entities[i].position.x + 40.0f) / 80.0f; 
                ImGui::Text("%s", bar_label);
                ImGui::SameLine(150.0f);
                ImGui::PushID((int)i);
                if (ImGui::SliderFloat("##time_pos", &position_ratio, 0.0f, 1.0f, "Step: %.2f")) {
                    g_entities[i].position.x = SnapToGrid((position_ratio * 80.0f) - 40.0f, g_grid_units);
                }
                ImGui::PopID();
            }
            ImGui::End();

            // --- [ ASSET COMPILER PIPELINE ] ---
            ImGui::Begin("Asset Compiler Pipeline");
            ImGui::Text("Compile Blender Models (.obj -> .fmg)");
            static char raw_model_path[128] = "raw_assets/jade_pillar.obj";
            static char comp_model_path[128] = "../../GAMES/my_game/romdisk/jade_pillar.fmg";
            ImGui::InputText("Source .obj", raw_model_path, 128);
            ImGui::InputText("Output .fmg", comp_model_path, 128);
            if (ImGui::Button("Compile 3D Model")) {
                CompileBlenderObjToFmg(raw_model_path, comp_model_path);
            }

            ImGui::Separator();
            ImGui::Text("Binary Level (.fmp) State");
            static char binary_fmp_path[128] = "projects/musivis_clock_test.fmp";
            ImGui::InputText("Binary .fmp File", binary_fmp_path, 128);
            if (ImGui::Button("Export .fmp Map")) {
                ExportLevelBinary(binary_fmp_path, g_brushes, g_entities);
            }
            ImGui::SameLine();
            if (ImGui::Button("Import .fmp Map")) {
                ImportLevelBinary(binary_fmp_path, g_brushes, g_entities);
            }

            ImGui::Separator();
            ImGui::Text("Project Save / Load State (.tpc)");
            static char project_path[128] = "projects/musivis_clock_test.tpc";
            ImGui::InputText("Project File", project_path, 128);
            if (ImGui::Button("Save Current Project")) {
                SaveTimePieceProject(project_path, g_brushes, g_entities);
            }
            ImGui::SameLine();
            if (ImGui::Button("Load Project File")) {
                LoadTimePieceProject(project_path, g_brushes, g_entities);
            }
            ImGui::End();

            // --- [ 4-QUADRANT HAMMER VIEWPORTS ] ---
            const char* pane_names[4] = { "Camera (3D Perspective)", "Top View (X / Z)", "Front View (X / Y)", "Side View (Z / Y)" };
            for (int i = 0; i < 4; ++i) {
                ImGui::Begin(pane_names[i], nullptr, ImGuiWindowFlags_NoBackground);
                ImVec2 pane_size = ImGui::GetContentRegionAvail();
                ImVec2 pane_pos = ImGui::GetCursorScreenPos();

                if (i > 0) {
                    HandleOrthoInteraction(i - 1, pane_pos, pane_size);
                }

                if (i == 0) {
                    HandleCameraControls(pane_size);

                    if (ImGui::BeginPopupContextWindow()) {
                        if (ImGui::MenuItem("Create Jade Brush at Cursor")) {
                            EditorBrush b = { {{g_cam_pos.x - 4.0f, g_cam_pos.y - 4.0f, g_cam_pos.z - 15.0f, 0.0f},
                                               {g_cam_pos.x + 4.0f, g_cam_pos.y + 4.0f, g_cam_pos.z - 7.0f, 0.0f}}, 
                                              0xFF095526, "jade_block", -1 };
                            g_brushes.push_back(b);
                            g_selected_brush = (int)g_brushes.size() - 1;
                            g_selected_entity = -1;
                        }
                        if (ImGui::MenuItem("Create Info Spawn at Cursor")) {
                            EditorEntity e = { "info_spawn", {g_cam_pos.x, g_cam_pos.y, g_cam_pos.z - 10.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}, "target", "" };
                            g_entities.push_back(e);
                            g_selected_entity = (int)g_entities.size() - 1;
                            g_selected_brush = -1;
                        }
                        ImGui::Separator();
                        if (ImGui::MenuItem("3D Solid Shaded", nullptr, g_view_mode[0] == RENDER_FLAT)) g_view_mode[0] = RENDER_FLAT;
                        if (ImGui::MenuItem("3D Wireframe", nullptr, g_view_mode[0] == RENDER_WIREFRAME)) g_view_mode[0] = RENDER_WIREFRAME;
                        ImGui::EndPopup();
                    }

                    // 3D Raycast picking for BOTH Brushes and Point Entities
                    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsWindowHovered() && g_active_tool != TOOL_CAMERA) {
                        ImVec2 m_pos = ImGui::GetMousePos();
                        float relative_x = m_pos.x - pane_pos.x;
                        float relative_y = m_pos.y - pane_pos.y;

                        vec3_t origin, dir;
                        GetScreenRay(relative_x, relative_y, pane_size.x, pane_size.y, origin, dir);

                        float closest_t = 999999.0f;
                        int picked_brush = -1;
                        int picked_entity = -1;

                        for (size_t b_idx = 0; b_idx < g_brushes.size(); ++b_idx) {
                            float t_hit;
                            if (IntersectRayAABB(origin, dir, g_brushes[b_idx].bounds, t_hit)) {
                                if (t_hit < closest_t) {
                                    closest_t = t_hit;
                                    picked_brush = (int)b_idx;
                                    picked_entity = -1;
                                }
                            }
                        }

                        for (size_t e_idx = 0; e_idx < g_entities.size(); ++e_idx) {
                            const auto& ent = g_entities[e_idx];
                            frog_aabb_t ent_box = {
                                { ent.position.x - 1.5f, ent.position.y - 1.5f, ent.position.z - 1.5f, 0.0f },
                                { ent.position.x + 1.5f, ent.position.y + 1.5f, ent.position.z + 1.5f, 0.0f }
                            };
                            float t_hit;
                            if (IntersectRayAABB(origin, dir, ent_box, t_hit)) {
                                if (t_hit < closest_t) {
                                    closest_t = t_hit;
                                    picked_entity = (int)e_idx;
                                    picked_brush = -1;
                                }
                            }
                        }

                        if (picked_entity != -1) {
                            g_selected_entity = picked_entity;
                            g_selected_brush = -1;
                        } else if (picked_brush != -1) {
                            g_selected_brush = picked_brush;
                            g_selected_entity = -1;
                        }
                    }
                }

                // --- [ SCREEN TO WORLD COUPLING SHUNT ] ---
                int gl_x = (int)pane_pos.x;
                int gl_y = (int)io.DisplaySize.y - (int)(pane_pos.y + pane_size.y);
                int gl_w = (int)pane_size.x;
                int gl_h = (int)pane_size.y;

                if (gl_w > 0 && gl_h > 0) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(gl_x, gl_y, gl_w, gl_h);

                    RenderViewport(i, gl_x, gl_y, gl_w, gl_h);

                    glDisable(GL_SCISSOR_TEST);
                }

                ImGui::End();
            }
        }

        ImGui::Render();
        glViewport(0, 0, (int)io.DisplaySize.x, (int)io.DisplaySize.y);
        ImGui_ImplOpenGL2_RenderDrawData(ImGui::GetDrawData());

        SDL_GL_SwapWindow(window);
    }

    ImGui_ImplOpenGL2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
