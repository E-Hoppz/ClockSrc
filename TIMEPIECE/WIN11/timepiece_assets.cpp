#define _LIBCPP_NO_EXPERIMENTAL_DEPRECATION_WARNING_FILESYSTEM 1
#include "imgui.h"
#include "timepiece_assets.h"
#include "timepiece_clock.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstring>

#if defined(__APPLE__) && __cplusplus < 201703L
namespace fs = std::__fs::filesystem;
#else
namespace fs = std::filesystem;
#endif

std::vector<EditorBrush> g_brushes;
std::vector<EditorEntity> g_entities;
std::vector<TimelineEvent> g_events;

int g_selected_entity = -1;
int g_selected_brush = -1;
int g_selected_event = -1;

bool g_grid_snap = true;
float g_grid_units = 8.0f;

vec3_t g_cam_pos = { 0.0f, 20.0f, 50.0f, 1.0f };
vec3_t g_cam_rot = { 25.0f, 0.0f, 0.0f, 0.0f };

GLuint g_splash_texture = 0;
int g_splash_width = 0;
int g_splash_height = 0;


EngineProfile g_active_profile = PROFILE_WORLD_CLOCK;
const char* kProfileNames[3] = {
    "FROGHOUSE World Clock",
    "Half-Life GoldSrc (PC)",
    "Half-Life ClockSrc (Dreamcast)"
};

EditorState g_app_state = STATE_SPLASH_SCREEN;
HammerTool g_active_tool = TOOL_SELECT;
float g_splash_timer = 0.0f;

std::vector<std::string> g_scanned_games;
std::string g_active_game = "";
std::string g_active_game_path = "";

float g_ortho_zoom[3] = { 1.0f, 1.0f, 1.0f };
vec3_t g_ortho_pan[3] = { {0,0,0,0}, {0,0,0,0}, {0,0,0,0} };

bool g_has_pending_brush = false;
frog_aabb_t g_pending_brush_bounds = { {-8.0f, 0.0f, -8.0f, 0.0f}, {8.0f, 16.0f, 8.0f, 0.0f} };

#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

GLuint LoadPNGNativeMacOS(const char* filepath, int* out_width, int* out_height) {
    CFStringRef pathRef = CFStringCreateWithCString(NULL, filepath, kCFStringEncodingUTF8);
    CFURLRef urlRef = CFURLCreateWithFileSystemPath(NULL, pathRef, kCFURLPOSIXPathStyle, false);
    CFRelease(pathRef);
    if (!urlRef) return 0;

    CGImageSourceRef sourceRef = CGImageSourceCreateWithURL(urlRef, NULL);
    CFRelease(urlRef);
    if (!sourceRef) return 0;

    CGImageRef imageRef = CGImageSourceCreateImageAtIndex(sourceRef, 0, NULL);
    CFRelease(sourceRef);
    if (!imageRef) return 0;

    size_t width = CGImageGetWidth(imageRef);
    size_t height = CGImageGetHeight(imageRef);
    *out_width = (int)width;
    *out_height = (int)height;

    std::vector<uint32_t> buffer(width * height);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef contextRef = CGBitmapContextCreate(
        buffer.data(), width, height, 8, width * 4, colorSpace,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big
    );
    CGColorSpaceRelease(colorSpace);

    if (!contextRef) {
        CGImageRelease(imageRef);
        return 0;
    }

    CGContextDrawImage(contextRef, CGRectMake(0, 0, width, height), imageRef);
    CGContextRelease(contextRef);
    CGImageRelease(imageRef);

    GLuint texture_id;
    glGenTextures(1, &texture_id);
    glBindTexture(GL_TEXTURE_2D, texture_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, buffer.data());

    return texture_id;
}

SDL_Surface* LoadICNSAsSDLSurface(const char* filepath) {
    CFStringRef pathRef = CFStringCreateWithCString(NULL, filepath, kCFStringEncodingUTF8);
    CFURLRef urlRef = CFURLCreateWithFileSystemPath(NULL, pathRef, kCFURLPOSIXPathStyle, false);
    CFRelease(pathRef);
    if (!urlRef) return nullptr;

    CGImageSourceRef sourceRef = CGImageSourceCreateWithURL(urlRef, NULL);
    CFRelease(urlRef);
    if (!sourceRef) return nullptr;

    CGImageRef imageRef = CGImageSourceCreateImageAtIndex(sourceRef, 0, NULL);
    CFRelease(sourceRef);
    if (!imageRef) return nullptr;

    size_t width = CGImageGetWidth(imageRef);
    size_t height = CGImageGetHeight(imageRef);

    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surface) {
        CGImageRelease(imageRef);
        return nullptr;
    }

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef contextRef = CGBitmapContextCreate(
        surface->pixels, width, height, 8, width * 4, colorSpace,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big
    );
    CGColorSpaceRelease(colorSpace);

    if (!contextRef) {
        SDL_FreeSurface(surface);
        CGImageRelease(imageRef);
        return nullptr;
    }

    CGContextDrawImage(contextRef, CGRectMake(0, 0, width, height), imageRef);
    CGContextRelease(contextRef);
    CGImageRelease(imageRef);

    return surface;
}
#endif

void ApplyCosmicJadeTheme() {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* colors = style.Colors;

    colors[ImGuiCol_WindowBg]             = ImVec4(0.04f, 0.05f, 0.08f, 1.00f);
    colors[ImGuiCol_ChildBg]              = ImVec4(0.05f, 0.06f, 0.10f, 1.00f);
    colors[ImGuiCol_PopupBg]              = ImVec4(0.04f, 0.05f, 0.08f, 0.95f);
    colors[ImGuiCol_Border]               = ImVec4(0.83f, 0.71f, 0.23f, 0.40f);

    colors[ImGuiCol_Header]               = ImVec4(0.02f, 0.22f, 0.15f, 0.80f); 
    colors[ImGuiCol_HeaderHovered]        = ImVec4(0.05f, 0.35f, 0.24f, 0.85f);
    colors[ImGuiCol_HeaderActive]         = ImVec4(0.09f, 0.55f, 0.38f, 1.00f);
    colors[ImGuiCol_Tab]                  = ImVec4(0.02f, 0.22f, 0.15f, 0.60f);
    colors[ImGuiCol_TabHovered]           = ImVec4(0.05f, 0.35f, 0.24f, 0.80f);
    colors[ImGuiCol_TabActive]            = ImVec4(0.09f, 0.55f, 0.38f, 1.00f);

    colors[ImGuiCol_TitleBg]              = ImVec4(0.02f, 0.15f, 0.10f, 1.00f);
    colors[ImGuiCol_TitleBgActive]        = ImVec4(0.02f, 0.22f, 0.15f, 1.00f);
    colors[ImGuiCol_FrameBg]              = ImVec4(0.07f, 0.10f, 0.15f, 1.00f);
    colors[ImGuiCol_Button]               = ImVec4(0.52f, 0.45f, 0.15f, 0.60f);
    colors[ImGuiCol_ButtonHovered]        = ImVec4(0.83f, 0.71f, 0.23f, 0.80f);
    colors[ImGuiCol_ButtonActive]         = ImVec4(0.09f, 0.55f, 0.38f, 1.00f);

    colors[ImGuiCol_Text]                 = ImVec4(0.92f, 0.95f, 0.94f, 1.00f);
    colors[ImGuiCol_ScrollbarGrab]        = ImVec4(0.02f, 0.22f, 0.15f, 0.80f);
    colors[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.83f, 0.71f, 0.23f, 1.00f);

    style.WindowRounding   = 4.0f;
    style.FrameRounding    = 3.0f;
    style.WindowBorderSize = 1.0f;
}

void ScanGamesDirectory() {
    g_scanned_games.clear();
    std::string path = "../../GAMES";
    try {
        if (fs::exists(path) && fs::is_directory(path)) {
            for (const auto& entry : fs::directory_iterator(path)) {
                if (fs::is_directory(entry.path())) {
                    g_scanned_games.push_back(entry.path().filename().string());
                }
            }
        } else {
            fs::create_directories(path);
        }
    } catch (...) {}
}

bool CreateNewGameProject(const std::string& name) {
    if (name.empty()) return false;
    std::string root_path = "../../GAMES/" + name;
    std::string romdisk_path = root_path + "/romdisk";
    try {
        if (fs::exists(root_path)) return false;
        fs::create_directories(romdisk_path);
        ScanGamesDirectory();
        return true;
    } catch (...) {
        return false;
    }
}

void SaveTimePieceProject(const std::string& filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities) {
    try {
        fs::path p(filepath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }
    } catch (...) {}

    std::ofstream out(filepath);
    if (!out) return;
    out << "[Workspace]\n";
    out << "CameraPos " << g_cam_pos.x << " " << g_cam_pos.y << " " << g_cam_pos.z << "\n";
    out << "CameraRot " << g_cam_rot.x << " " << g_cam_rot.y << " " << g_cam_rot.z << "\n";
    out << "GridSnap " << (g_grid_snap ? 1 : 0) << "\n";
    out << "GridUnits " << g_grid_units << "\n";
    out << "AudioDeckTime " << g_audio_deck.current_time << "\n";

    out << "\n[Brushes] " << brushes.size() << "\n";
    for (const auto& b : brushes) {
        const char* tex = (b.texture[0] != '\0') ? b.texture : "default";
        out << b.bounds.min.x << " " << b.bounds.min.y << " " << b.bounds.min.z << " "
            << b.bounds.max.x << " " << b.bounds.max.y << " " << b.bounds.max.z << " "
            << b.color << " " << tex << " " << b.contract << "\n";
    }

    out << "\n[Entities] " << entities.size() << "\n";
    for (const auto& e : entities) {
        const char* cname = (e.classname[0] != '\0') ? e.classname : "info_null";
        const char* tname = (e.targetname[0] != '\0') ? e.targetname : "none";
        const char* targ  = (e.target[0] != '\0') ? e.target : "none";
        out << cname << " "
            << e.position.x << " " << e.position.y << " " << e.position.z << " "
            << e.rotation.x << " " << e.rotation.y << " " << e.rotation.z << " "
            << tname << " " << targ << "\n";
    }
    out.close();
}

void LoadTimePieceProject(const std::string& filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities) {
    std::ifstream in(filepath);
    if (!in) return;
    std::string line, section;
    brushes.clear();
    entities.clear();
    g_selected_brush = -1;
    g_selected_entity = -1;

    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[') {
            section = line;
            continue;
        }
        std::stringstream ss(line);
        if (section == "[Workspace]") {
            std::string key; ss >> key;
            if (key == "CameraPos")     ss >> g_cam_pos.x >> g_cam_pos.y >> g_cam_pos.z;
            if (key == "CameraRot")     ss >> g_cam_rot.x >> g_cam_rot.y >> g_cam_rot.z;
            if (key == "GridSnap")      { int val; ss >> val; g_grid_snap = (val == 1); }
            if (key == "GridUnits")     ss >> g_grid_units;
            if (key == "AudioDeckTime") ss >> g_audio_deck.current_time;
        } 
        else if (section.rfind("[Brushes]", 0) == 0) {
            EditorBrush b = {};
            b.contract = -1;
            ss >> b.bounds.min.x >> b.bounds.min.y >> b.bounds.min.z
               >> b.bounds.max.x >> b.bounds.max.y >> b.bounds.max.z
               >> b.color >> b.texture >> b.contract;
            brushes.push_back(b);
        } 
        else if (section.rfind("[Entities]", 0) == 0) {
            EditorEntity e = {};
            ss >> e.classname 
               >> e.position.x >> e.position.y >> e.position.z
               >> e.rotation.x >> e.rotation.y >> e.rotation.z
               >> e.targetname >> e.target;
            if (std::strcmp(e.targetname, "none") == 0) e.targetname[0] = '\0';
            if (std::strcmp(e.target, "none") == 0) e.target[0] = '\0';
            entities.push_back(e);
        }
    }
    in.close();
}

bool CompileBlenderObjToFmg(const std::string& obj_filepath, const std::string& fmg_filepath) {
    std::ifstream file(obj_filepath);
    if (!file.is_open()) return false;

    std::vector<vec3_t> temp_positions;
    struct UV { float u, v; };
    std::vector<UV> temp_uvs;
    std::vector<FrogVertex> compiled_vertices;

    std::string line;
    while (std::getline(file, line)) {
        if (line.rfind("v ", 0) == 0) {
            std::stringstream ss(line.substr(2));
            vec3_t pos = {0.0f, 0.0f, 0.0f, 0.0f};
            ss >> pos.x >> pos.y >> pos.z;
            temp_positions.push_back(pos);
        } 
        else if (line.rfind("vt ", 0) == 0) {
            std::stringstream ss(line.substr(3));
            UV uv = {0.0f, 0.0f};
            ss >> uv.u >> uv.v;
            uv.v = 1.0f - uv.v; 
            temp_uvs.push_back(uv);
        } 
        else if (line.rfind("f ", 0) == 0) {
            std::stringstream ss(line.substr(2));
            std::string v1, v2, v3;
            ss >> v1 >> v2 >> v3;

            auto ParseVertexToken = [&](const std::string& token) -> FrogVertex {
                int p_idx = 0, t_idx = 0, n_idx = 0;
                if (token.find('/') == std::string::npos) {
                    p_idx = std::stoi(token);
                } else {
                    std::stringstream ts(token);
                    std::string part;
                    if (std::getline(ts, part, '/')) p_idx = std::stoi(part);
                    if (std::getline(ts, part, '/')) {
                        if (!part.empty()) t_idx = std::stoi(part);
                    }
                    if (std::getline(ts, part, '/')) {
                        if (!part.empty()) n_idx = std::stoi(part);
                    }
                }

                FrogVertex compiled_v = {};
                if (p_idx > 0 && p_idx <= (int)temp_positions.size()) {
                    compiled_v.x = temp_positions[p_idx - 1].x;
                    compiled_v.y = temp_positions[p_idx - 1].y;
                    compiled_v.z = temp_positions[p_idx - 1].z;
                }

                if (t_idx > 0 && t_idx <= (int)temp_uvs.size()) {
                    compiled_v.u = temp_uvs[t_idx - 1].u;
                    compiled_v.v = temp_uvs[t_idx - 1].v;
                }
                compiled_v.argb = 0xFFFFFFFF;  
                compiled_v.oargb = 0x00000000; 

                return compiled_v;
            };

            compiled_vertices.push_back(ParseVertexToken(v1));
            compiled_vertices.push_back(ParseVertexToken(v2));
            compiled_vertices.push_back(ParseVertexToken(v3));
        }
    }
    file.close();

    try {
        fs::path p(fmg_filepath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }
    } catch (...) {}

    std::ofstream out(fmg_filepath, std::ios::binary);
    if (!out) return false;
    out.write((char*)compiled_vertices.data(), compiled_vertices.size() * sizeof(FrogVertex));
    out.close();
    return true;
}

void ExportLevelBinary(const char* filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities) {
    try {
        fs::path p(filepath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }
    } catch (...) {}

    std::ofstream out(filepath, std::ios::binary);
    if (!out) return;

    uint32_t brush_cnt = (uint32_t)brushes.size();
    uint32_t entity_cnt = (uint32_t)entities.size();

    out.write((char*)&brush_cnt, sizeof(uint32_t));
    out.write((char*)&entity_cnt, sizeof(uint32_t));

    for (const auto& b : brushes) {
        out.write((char*)&b.bounds, sizeof(frog_aabb_t));
        out.write((char*)&b.color, sizeof(uint32_t));
        out.write((char*)b.texture, 32);
        out.write((char*)&b.contract, sizeof(int32_t));
    }

    for (const auto& e : entities) {
        out.write((char*)e.classname, 32);
        out.write((char*)&e.position, sizeof(vec3_t));
        out.write((char*)&e.rotation, sizeof(vec3_t));
        out.write((char*)e.targetname, 32);
        out.write((char*)e.target, 32);
    }

    out.close();
}

bool ImportLevelBinary(const char* filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in) return false;

    uint32_t brush_cnt = 0;
    uint32_t entity_cnt = 0;

    in.read((char*)&brush_cnt, sizeof(uint32_t));
    in.read((char*)&entity_cnt, sizeof(uint32_t));

    if (brush_cnt > 10000 || entity_cnt > 10000) return false;

    brushes.clear();
    entities.clear();

    for (uint32_t i = 0; i < brush_cnt; ++i) {
        EditorBrush b = {};
        in.read((char*)&b.bounds, sizeof(frog_aabb_t));
        in.read((char*)&b.color, sizeof(uint32_t));
        in.read((char*)b.texture, 32);
        in.read((char*)&b.contract, sizeof(int32_t));
        b.texture[31] = '\0';
        brushes.push_back(b);
    }

    for (uint32_t i = 0; i < entity_cnt; ++i) {
        EditorEntity e = {};
        in.read((char*)e.classname, 32);
        in.read((char*)&e.position, sizeof(vec3_t));
        in.read((char*)&e.rotation, sizeof(vec3_t));
        in.read((char*)e.targetname, 32);
        in.read((char*)e.target, 32);
        e.classname[31] = '\0';
        e.targetname[31] = '\0';
        e.target[31] = '\0';
        entities.push_back(e);
    }

    in.close();
    g_selected_brush = -1;
    g_selected_entity = -1;
    return true;
}

// =========================================================================
// UNIVERSAL MODDING SUITE: VALVE 220, GOLDSRC BSP & CLOCKSRC DC CONVERTER
// =========================================================================

bool ExportValve220Map(const std::string& filepath, const std::vector<EditorBrush>& brushes, const std::vector<EditorEntity>& entities) {
    try {
        fs::path p(filepath);
        if (p.has_parent_path()) fs::create_directories(p.parent_path());
    } catch (...) {}

    std::ofstream out(filepath);
    if (!out) return false;

    // Header comment
    out << "// TIMEPIECE Universal Level Editor - Valve 220 Export\n";
    out << "// Target Profile: " << kProfileNames[g_active_profile] << "\n\n";

    // Worldspawn entity (holds map properties and all world brushes)
    out << "{\n";
    out << "\"classname\" \"worldspawn\"\n";
    out << "\"mapversion\" \"220\"\n";
    if (g_active_profile == PROFILE_CLOCKSRC_DC) {
        out << "\"wad\" \"/cd/valve/halflife.wad;/cd/valve/decals.wad;/cd/valve/xeno.wad;\"\n";
        out << "\"engine\" \"ClockSource_DC\"\n";
        out << "\"aica_frequency\" \"44100\"\n";
    } else {
        out << "\"wad\" \"\\valve\\halflife.wad;\\valve\\decals.wad;\\valve\\xeno.wad;\"\n";
    }

    // Export each brush as 6 Valve 220 planes
    for (size_t b_idx = 0; b_idx < brushes.size(); ++b_idx) {
        const auto& b = brushes[b_idx];
        const char* tex = (b.texture[0] != '\0') ? b.texture : "AAATRIGGER";

        float x1 = b.bounds.min.x, y1 = b.bounds.min.y, z1 = b.bounds.min.z;
        float x2 = b.bounds.max.x, y2 = b.bounds.max.y, z2 = b.bounds.max.z;

        out << "{\n";
        // Face 1: Bottom (-Z)
        out << "( " << x1 << " " << y1 << " " << z1 << " ) "
            << "( " << x1 << " " << y2 << " " << z1 << " ) "
            << "( " << x2 << " " << y2 << " " << z1 << " ) "
            << tex << " [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n";
        // Face 2: Top (+Z)
        out << "( " << x1 << " " << y1 << " " << z2 << " ) "
            << "( " << x2 << " " << y1 << " " << z2 << " ) "
            << "( " << x2 << " " << y2 << " " << z2 << " ) "
            << tex << " [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1\n";
        // Face 3: South (-Y)
        out << "( " << x1 << " " << y1 << " " << z1 << " ) "
            << "( " << x2 << " " << y1 << " " << z1 << " ) "
            << "( " << x2 << " " << y1 << " " << z2 << " ) "
            << tex << " [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1\n";
        // Face 4: North (+Y)
        out << "( " << x2 << " " << y2 << " " << z1 << " ) "
            << "( " << x1 << " " << y2 << " " << z1 << " ) "
            << "( " << x1 << " " << y2 << " " << z2 << " ) "
            << tex << " [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1\n";
        // Face 5: West (-X)
        out << "( " << x1 << " " << y2 << " " << z1 << " ) "
            << "( " << x1 << " " << y1 << " " << z1 << " ) "
            << "( " << x1 << " " << y1 << " " << z2 << " ) "
            << tex << " [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1\n";
        // Face 6: East (+X)
        out << "( " << x2 << " " << y1 << " " << z1 << " ) "
            << "( " << x2 << " " << y2 << " " << z1 << " ) "
            << "( " << x2 << " " << y2 << " " << z2 << " ) "
            << tex << " [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1\n";
        out << "}\n";
    }
    out << "}\n"; // End worldspawn

    // Export point entities
    for (const auto& e : entities) {
        out << "{\n";
        out << "\"classname\" \"" << ((e.classname[0] != '\0') ? e.classname : "info_null") << "\"\n";
        out << "\"origin\" \"" << e.position.x << " " << e.position.y << " " << e.position.z << "\"\n";
        if (e.rotation.y != 0.0f) {
            out << "\"angle\" \"" << e.rotation.y << "\"\n";
        }
        if (e.targetname[0] != '\0' && std::strcmp(e.targetname, "none") != 0) {
            out << "\"targetname\" \"" << e.targetname << "\"\n";
        }
        if (e.target[0] != '\0' && std::strcmp(e.target, "none") != 0) {
            out << "\"target\" \"" << e.target << "\"\n";
        }
        if (e.message[0] != '\0') {
            out << "\"message\" \"" << e.message << "\"\n";
        }
        if (e.model[0] != '\0') {
            out << "\"model\" \"" << e.model << "\"\n";
        }
        if (e.spawnflags != 0) {
            out << "\"spawnflags\" \"" << e.spawnflags << "\"\n";
        }
        if (g_active_profile == PROFILE_CLOCKSRC_DC) {
            if (std::strstr(e.classname, "chrono") || std::strstr(e.classname, "trigger")) {
                out << "\"clock_slave\" \"1\"\n";
                out << "\"aica_sync\" \"1\"\n";
            }
        }
        out << "}\n";
    }

    out.close();
    return true;
}

bool ImportValve220Map(const std::string& filepath, std::vector<EditorBrush>& brushes, std::vector<EditorEntity>& entities) {
    std::ifstream in(filepath);
    if (!in) return false;

    brushes.clear();
    entities.clear();

    std::string line;
    bool in_entity = false;
    bool in_brush = false;
    EditorEntity cur_ent = {};
    std::vector<vec3_t> cur_brush_pts;
    char cur_brush_tex[32] = "default";

    while (std::getline(in, line)) {
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        line = line.substr(start);
        if (line.empty() || line[0] == '/') continue;

        if (line == "{") {
            if (!in_entity) {
                in_entity = true;
                cur_ent = {};
            } else if (!in_brush) {
                in_brush = true;
                cur_brush_pts.clear();
                std::strcpy(cur_brush_tex, "default");
            }
        } else if (line == "}") {
            if (in_brush) {
                in_brush = false;
                if (!cur_brush_pts.empty()) {
                    EditorBrush b = {};
                    b.bounds.min = { 1e9f, 1e9f, 1e9f, 1.0f };
                    b.bounds.max = { -1e9f, -1e9f, -1e9f, 1.0f };
                    for (const auto& pt : cur_brush_pts) {
                        b.bounds.min.x = fminf(b.bounds.min.x, pt.x);
                        b.bounds.min.y = fminf(b.bounds.min.y, pt.y);
                        b.bounds.min.z = fminf(b.bounds.min.z, pt.z);
                        b.bounds.max.x = fmaxf(b.bounds.max.x, pt.x);
                        b.bounds.max.y = fmaxf(b.bounds.max.y, pt.y);
                        b.bounds.max.z = fmaxf(b.bounds.max.z, pt.z);
                    }
                    std::strncpy(b.texture, cur_brush_tex, 31);
                    b.color = 0xFF147548; // Cosmic jade default
                    b.contract = -1;
                    NormalizeAABB(b.bounds);
                    brushes.push_back(b);
                }
            } else if (in_entity) {
                in_entity = false;
                if (cur_ent.classname[0] != '\0' && std::strcmp(cur_ent.classname, "worldspawn") != 0) {
                    entities.push_back(cur_ent);
                }
            }
        } else if (in_brush && line[0] == '(') {
            // Parse plane points: ( x y z ) ( x y z ) ( x y z ) texture ...
            float p[9];
            char tex_name[64] = "default";
            if (sscanf(line.c_str(), "( %f %f %f ) ( %f %f %f ) ( %f %f %f ) %63s",
                       &p[0], &p[1], &p[2], &p[3], &p[4], &p[5], &p[6], &p[7], &p[8], tex_name) >= 9) {
                for (int i = 0; i < 3; ++i) {
                    vec3_t pt = { p[i*3], p[i*3+1], p[i*3+2], 1.0f };
                    cur_brush_pts.push_back(pt);
                }
                std::strncpy(cur_brush_tex, tex_name, 31);
                cur_brush_tex[31] = '\0';
            }
        } else if (in_entity && !in_brush && line[0] == '\"') {
            // Parse key-value: "key" "value"
            char key[64] = {0}, val[128] = {0};
            if (sscanf(line.c_str(), "\"%63[^\"]\" \"%127[^\"]\"", key, val) == 2) {
                if (std::strcmp(key, "classname") == 0) {
                    std::strncpy(cur_ent.classname, val, 31);
                } else if (std::strcmp(key, "origin") == 0) {
                    sscanf(val, "%f %f %f", &cur_ent.position.x, &cur_ent.position.y, &cur_ent.position.z);
                } else if (std::strcmp(key, "angle") == 0) {
                    sscanf(val, "%f", &cur_ent.rotation.y);
                } else if (std::strcmp(key, "angles") == 0) {
                    sscanf(val, "%f %f %f", &cur_ent.rotation.x, &cur_ent.rotation.y, &cur_ent.rotation.z);
                } else if (std::strcmp(key, "targetname") == 0) {
                    std::strncpy(cur_ent.targetname, val, 31);
                } else if (std::strcmp(key, "target") == 0) {
                    std::strncpy(cur_ent.target, val, 31);
                } else if (std::strcmp(key, "model") == 0) {
                    std::strncpy(cur_ent.model, val, 31);
                } else if (std::strcmp(key, "message") == 0) {
                    std::strncpy(cur_ent.message, val, 63);
                } else if (std::strcmp(key, "spawnflags") == 0) {
                    cur_ent.spawnflags = std::atoi(val);
                }
            }
        }
    }

    in.close();
    g_selected_brush = -1;
    g_selected_entity = -1;
    return true;
}

bool LoadBSPEntities(const std::string& bsp_filepath, std::vector<EditorEntity>& out_entities) {
    std::ifstream in(bsp_filepath, std::ios::binary);
    if (!in) return false;

    HL_BSPHeader header = {};
    in.read((char*)&header, sizeof(HL_BSPHeader));
    if (header.version != BSPVERSION_HL) {
        in.close();
        return false;
    }

    int32_t ent_ofs = header.lumps[LUMP_ENTITIES_HL].fileofs;
    int32_t ent_len = header.lumps[LUMP_ENTITIES_HL].filelen;
    if (ent_ofs <= 0 || ent_len <= 0 || ent_len > 10 * 1024 * 1024) {
        in.close();
        return false;
    }

    std::vector<char> ent_buf(ent_len + 1, 0);
    in.seekg(ent_ofs, std::ios::beg);
    in.read(ent_buf.data(), ent_len);
    in.close();

    out_entities.clear();
    std::string ent_str(ent_buf.data());
    std::istringstream stream(ent_str);
    std::string line;
    bool in_ent = false;
    EditorEntity cur = {};

    while (std::getline(stream, line)) {
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        line = line.substr(start);

        if (line == "{") {
            in_ent = true;
            cur = {};
        } else if (line == "}") {
            if (in_ent) {
                in_ent = false;
                if (cur.classname[0] != '\0') {
                    out_entities.push_back(cur);
                }
            }
        } else if (in_ent && line[0] == '\"') {
            char key[64] = {0}, val[128] = {0};
            if (sscanf(line.c_str(), "\"%63[^\"]\" \"%127[^\"]\"", key, val) == 2) {
                if (std::strcmp(key, "classname") == 0) {
                    std::strncpy(cur.classname, val, 31);
                } else if (std::strcmp(key, "origin") == 0) {
                    sscanf(val, "%f %f %f", &cur.position.x, &cur.position.y, &cur.position.z);
                } else if (std::strcmp(key, "angle") == 0) {
                    sscanf(val, "%f", &cur.rotation.y);
                } else if (std::strcmp(key, "angles") == 0) {
                    sscanf(val, "%f %f %f", &cur.rotation.x, &cur.rotation.y, &cur.rotation.z);
                } else if (std::strcmp(key, "targetname") == 0) {
                    std::strncpy(cur.targetname, val, 31);
                } else if (std::strcmp(key, "target") == 0) {
                    std::strncpy(cur.target, val, 31);
                } else if (std::strcmp(key, "model") == 0) {
                    std::strncpy(cur.model, val, 31);
                } else if (std::strcmp(key, "message") == 0) {
                    std::strncpy(cur.message, val, 63);
                } else if (std::strcmp(key, "spawnflags") == 0) {
                    cur.spawnflags = std::atoi(val);
                }
            }
        }
    }
    return true;
}

bool InjectBSPEntities(const std::string& src_bsp_filepath, const std::string& dst_bsp_filepath, const std::vector<EditorEntity>& entities) {
    std::ifstream in(src_bsp_filepath, std::ios::binary);
    if (!in) return false;

    std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    if (buffer.size() < sizeof(HL_BSPHeader)) return false;

    HL_BSPHeader* header = (HL_BSPHeader*)buffer.data();
    if (header->version != BSPVERSION_HL) return false;

    // Build new entity string
    std::ostringstream ss;
    // Worldspawn block
    ss << "{\n";
    ss << "\"classname\" \"worldspawn\"\n";
    ss << "\"message\" \"Modified via TIMEPIECE Universal Suite\"\n";
    if (g_active_profile == PROFILE_CLOCKSRC_DC) {
        ss << "\"engine\" \"ClockSource_DC\"\n";
        ss << "\"wad\" \"/cd/valve/halflife.wad;/cd/valve/decals.wad;/cd/valve/xeno.wad;\"\n";
    } else {
        ss << "\"wad\" \"\\valve\\halflife.wad;\\valve\\decals.wad;\\valve\\xeno.wad;\"\n";
    }
    ss << "}\n";

    // Point and brush entities
    for (const auto& e : entities) {
        if (std::strcmp(e.classname, "worldspawn") == 0) continue;
        ss << "{\n";
        ss << "\"classname\" \"" << ((e.classname[0] != '\0') ? e.classname : "info_null") << "\"\n";
        if (e.position.x != 0.0f || e.position.y != 0.0f || e.position.z != 0.0f) {
            ss << "\"origin\" \"" << e.position.x << " " << e.position.y << " " << e.position.z << "\"\n";
        }
        if (e.rotation.y != 0.0f) {
            ss << "\"angle\" \"" << e.rotation.y << "\"\n";
        }
        if (e.targetname[0] != '\0') ss << "\"targetname\" \"" << e.targetname << "\"\n";
        if (e.target[0] != '\0') ss << "\"target\" \"" << e.target << "\"\n";
        if (e.model[0] != '\0') ss << "\"model\" \"" << e.model << "\"\n";
        if (e.message[0] != '\0') ss << "\"message\" \"" << e.message << "\"\n";
        if (e.spawnflags != 0) ss << "\"spawnflags\" \"" << e.spawnflags << "\"\n";
        if (g_active_profile == PROFILE_CLOCKSRC_DC) {
            if (std::strstr(e.classname, "chrono") || std::strstr(e.classname, "trigger")) {
                ss << "\"clock_slave\" \"1\"\n";
            }
        }
        ss << "}\n";
    }

    std::string new_ent_data = ss.str();
    int32_t new_ent_len = (int32_t)new_ent_data.size() + 1; // includes null terminator
    int32_t orig_file_size = (int32_t)buffer.size();

    // Re-point Lump 0 to EOF and append new entity string
    header->lumps[LUMP_ENTITIES_HL].fileofs = orig_file_size;
    header->lumps[LUMP_ENTITIES_HL].filelen = new_ent_len;

    buffer.insert(buffer.end(), new_ent_data.begin(), new_ent_data.end());
    buffer.push_back('\0');

    try {
        fs::path p(dst_bsp_filepath);
        if (p.has_parent_path()) fs::create_directories(p.parent_path());
    } catch (...) {}

    std::ofstream out(dst_bsp_filepath, std::ios::binary);
    if (!out) return false;
    out.write((char*)buffer.data(), buffer.size());
    out.close();

    return true;
}

bool ConvertCurrentMapToTarget(EngineProfile target_profile, const std::string& output_path) {
    if (target_profile == PROFILE_GOLDSRC_PC) {
        return ExportValve220Map(output_path, g_brushes, g_entities);
    } else if (target_profile == PROFILE_CLOCKSRC_DC) {
        return ExportValve220Map(output_path, g_brushes, g_entities);
    } else {
        ExportLevelBinary(output_path.c_str(), g_brushes, g_entities);
        return true;
    }
}

bool OptimizeBSPTexturesForDreamcast(const std::string& src_bsp_filepath, const std::string& dst_bsp_filepath) {
    std::ifstream in(src_bsp_filepath, std::ios::binary);
    if (!in) return false;

    std::vector<uint8_t> buffer((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    if (buffer.size() < sizeof(HL_BSPHeader)) return false;

    HL_BSPHeader* header = (HL_BSPHeader*)buffer.data();
    if (header->version != BSPVERSION_HL) return false;

    int32_t tex_ofs = header->lumps[2].fileofs; // Lump 2: Textures
    int32_t tex_len = header->lumps[2].filelen;

    if (tex_ofs <= 0 || tex_len < 4 || (size_t)(tex_ofs + tex_len) > buffer.size()) return false;

    int32_t numtex = *(int32_t*)(buffer.data() + tex_ofs);
    if (numtex <= 0 || numtex > 4096) return false;

    int stripped_count = 0;
    for (int i = 0; i < numtex; ++i) {
        size_t ofs_entry = tex_ofs + 4 + i * sizeof(int32_t);
        if (ofs_entry + sizeof(int32_t) > buffer.size()) break;

        int32_t ofs = *(int32_t*)(buffer.data() + ofs_entry);
        if (ofs <= 0) continue;

        size_t mip_base = tex_ofs + ofs;
        if (mip_base + 40 > buffer.size()) continue;

        // Zero out mip offsets 0..3 (bytes 24-39) to externalize texture to WAD
        for (int m = 0; m < 4; ++m) {
            *(int32_t*)(buffer.data() + mip_base + 24 + m * sizeof(int32_t)) = 0;
        }
        stripped_count++;
    }

    try {
        fs::path p(dst_bsp_filepath);
        if (p.has_parent_path()) fs::create_directories(p.parent_path());
    } catch (...) {}

    std::ofstream out(dst_bsp_filepath, std::ios::binary);
    if (!out) return false;
    out.write((char*)buffer.data(), buffer.size());
    out.close();

    std::cout << "TIMEPIECE: Dreamcast Optimizer stripped & externalized " << stripped_count 
              << " embedded textures in " << dst_bsp_filepath << std::endl;
    return true;
}
