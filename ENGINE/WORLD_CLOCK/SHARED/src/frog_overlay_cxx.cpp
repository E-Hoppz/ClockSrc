//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
// Optional C++ (-fno-exceptions -fno-rtti) link-rail no-op backend for WORLD_CLOCK 2D overlay (Work Order A).
#include "frog_overlay.h"

namespace {

class FrogOverlayHostStub {
public:
    FrogOverlayHostStub()
        : ram_limit_(FROG_OVERLAY_MAX_RAM_BYTES),
          vram_limit_(FROG_OVERLAY_MAX_VRAM_BYTES),
          initted_(false) {}

    bool init(uint32_t ram_budget_bytes, uint32_t vram_budget_bytes) {
        ram_limit_ = (ram_budget_bytes > 0U && ram_budget_bytes <= FROG_OVERLAY_MAX_RAM_BYTES)
                   ? ram_budget_bytes
                   : FROG_OVERLAY_MAX_RAM_BYTES;
        vram_limit_ = (vram_budget_bytes > 0U && vram_budget_bytes <= FROG_OVERLAY_MAX_VRAM_BYTES)
                    ? vram_budget_bytes
                    : FROG_OVERLAY_MAX_VRAM_BYTES;
        initted_ = true;
        return true;
    }

    void shutdown() {
        initted_ = false;
    }

    uint32_t ram_limit() const { return initted_ ? ram_limit_ : FROG_OVERLAY_MAX_RAM_BYTES; }
    uint32_t vram_limit() const { return initted_ ? vram_limit_ : FROG_OVERLAY_MAX_VRAM_BYTES; }

private:
    uint32_t ram_limit_;
    uint32_t vram_limit_;
    bool initted_;
};

FrogOverlayHostStub g_overlay_host;

} // namespace

extern "C" {

bool frog_overlay_init(uint32_t ram_budget_bytes, uint32_t vram_budget_bytes) {
    return g_overlay_host.init(ram_budget_bytes, vram_budget_bytes);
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
    g_overlay_host.shutdown();
}

void frog_overlay_get_budget(uint32_t *out_ram_used, uint32_t *out_ram_limit,
                             uint32_t *out_vram_used, uint32_t *out_vram_limit) {
    if (out_ram_used)   *out_ram_used = 0U;
    if (out_ram_limit)  *out_ram_limit = g_overlay_host.ram_limit();
    if (out_vram_used)  *out_vram_used = 0U;
    if (out_vram_limit) *out_vram_limit = g_overlay_host.vram_limit();
}

} // extern "C"
