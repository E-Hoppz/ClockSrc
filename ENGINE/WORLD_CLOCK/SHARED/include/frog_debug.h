//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
#ifndef FROG_DEBUG_H
#define FROG_DEBUG_H

#include <stdint.h>

struct WorldClock;

void frog_debug_draw_text(int x, int y, const char *str);
void frog_debug_clear_screen(void);
void frog_debug_draw_rect(int x1, int y1, int x2, int y2, uint32_t color);
void frog_debug_draw_box(int x1, int y1, int x2, int y2, uint32_t color);
void frog_debug_draw_clock_telemetry(int x, int y, struct WorldClock *wc);

#endif
