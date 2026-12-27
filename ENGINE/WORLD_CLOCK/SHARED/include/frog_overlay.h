//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
#ifndef FROG_OVERLAY_H
#define FROG_OVERLAY_H

#include <stdint.h>
#include <stdbool.h>
#include "frog_input.h"

#ifdef __cplusplus
extern "C" {
#endif

struct WorldClock;

// Reserved static hardware ceilings for future 2D Flash / vector overlay layer (Stock 16MB RAM / 8MB VRAM target)
#define FROG_OVERLAY_MAX_RAM_BYTES  (2U * 1024U * 1024U) // 2.0 MB SDRAM ceiling
#define FROG_OVERLAY_MAX_VRAM_BYTES (512U * 1024U)       // 512 KB PowerVR VRAM ceiling

bool frog_overlay_init(uint32_t ram_budget_bytes, uint32_t vram_budget_bytes);
bool frog_overlay_load(const char *vfs_path);
void frog_overlay_tick(struct WorldClock *wc, uint64_t aica_monotonic_samples, float delta_time);
bool frog_overlay_input(const FrogInput *input, struct WorldClock *wc);
void frog_overlay_render_tr(struct WorldClock *wc);
void frog_overlay_shutdown(void);
void frog_overlay_get_budget(uint32_t *out_ram_used, uint32_t *out_ram_limit,
                             uint32_t *out_vram_used, uint32_t *out_vram_limit);

#ifdef __cplusplus
}
#endif

#endif // FROG_OVERLAY_H
