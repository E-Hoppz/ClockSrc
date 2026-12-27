//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
// Zero-overhead C no-op backend for WORLD_CLOCK post-3D 2D overlay interface (Work Order A).
#include "frog_overlay.h"

static uint32_t s_ram_limit = FROG_OVERLAY_MAX_RAM_BYTES;
static uint32_t s_vram_limit = FROG_OVERLAY_MAX_VRAM_BYTES;
static bool s_initted = false;

bool frog_overlay_init(uint32_t ram_budget_bytes, uint32_t vram_budget_bytes) {
    s_ram_limit = (ram_budget_bytes > 0U && ram_budget_bytes <= FROG_OVERLAY_MAX_RAM_BYTES)
                ? ram_budget_bytes
                : FROG_OVERLAY_MAX_RAM_BYTES;
    s_vram_limit = (vram_budget_bytes > 0U && vram_budget_bytes <= FROG_OVERLAY_MAX_VRAM_BYTES)
                 ? vram_budget_bytes
                 : FROG_OVERLAY_MAX_VRAM_BYTES;
    s_initted = true;
    return true;
}

bool frog_overlay_load(const char *vfs_path) {
    (void)vfs_path;
    return false;
}

void frog_overlay_tick(struct WorldClock *wc, uint64_t aica_monotonic_samples, float delta_time) {
    (void)wc;
    (void)aica_monotonic_samples;
    (void)delta_time;
}

bool frog_overlay_input(const FrogInput *input, struct WorldClock *wc) {
    (void)input;
    (void)wc;
    return false;
}

void frog_overlay_render_tr(struct WorldClock *wc) {
    (void)wc;
}

void frog_overlay_shutdown(void) {
    s_initted = false;
}

void frog_overlay_get_budget(uint32_t *out_ram_used, uint32_t *out_ram_limit,
                             uint32_t *out_vram_used, uint32_t *out_vram_limit) {
    if (out_ram_used)   *out_ram_used = 0U;
    if (out_ram_limit)  *out_ram_limit = s_initted ? s_ram_limit : FROG_OVERLAY_MAX_RAM_BYTES;
    if (out_vram_used)  *out_vram_used = 0U;
    if (out_vram_limit) *out_vram_limit = s_initted ? s_vram_limit : FROG_OVERLAY_MAX_VRAM_BYTES;
}
