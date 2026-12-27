//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
// Hardware-Safe PVR Diagnostic Router & World Clock AICA Signal Oscilloscope.
// Renders telemetry overlays, filled gauges, and wireframe boxes via the PowerVR2
// Translucent Pass while routing periodic heartbeat logs to SCIF serial console.

#include "frog_debug.h"
#include "frog_draw.h"
#include "world_clock.h"
#include <stdio.h>

static uint32_t s_last_serial_sample = 0;

void frog_debug_clear_screen(void) {
    // Draw translucent dark backdrop across viewport if requested during TR pass
    frog_draw_rect_tr(0.0f, 0.0f, 640.0f, 480.0f, 0x80000000);
}

void frog_debug_draw_text(int x, int y, const char *str) {
    if (!str) return;
    frog_draw_text((float)x, (float)y, str);
}

void frog_debug_draw_rect(int x1, int y1, int x2, int y2, uint32_t color) {
    float x = (float)((x1 < x2) ? x1 : x2);
    float y = (float)((y1 < y2) ? y1 : y2);
    float w = (float)((x2 > x1) ? (x2 - x1) : (x1 - x2));
    float h = (float)((y2 > y1) ? (y2 - y1) : (y1 - y2));
    if (w > 0.0f && h > 0.0f) {
        frog_draw_rect_tr(x, y, w, h, color);
    }
}

void frog_debug_draw_box(int x1, int y1, int x2, int y2, uint32_t color) {
    int left   = (x1 < x2) ? x1 : x2;
    int right  = (x2 > x1) ? x2 : x1;
    int top    = (y1 < y2) ? y1 : y2;
    int bottom = (y2 > y1) ? y2 : y1;
    int thick  = 2;

    // Top & Bottom horizontal rails
    frog_debug_draw_rect(left, top, right, top + thick, color);
    frog_debug_draw_rect(left, bottom - thick, right, bottom, color);
    // Left & Right vertical rails
    frog_debug_draw_rect(left, top, left + thick, bottom, color);
    frog_debug_draw_rect(right - thick, top, right, bottom, color);
}

void frog_debug_draw_clock_telemetry(int x, int y, struct WorldClock *wc) {
    if (!wc) return;

    // Outer translucent panel + metallic pink wireframe border
    frog_debug_draw_rect(x, y, x + 268, y + 66, 0x990A0014);
    frog_debug_draw_box(x, y, x + 268, y + 66, 0xFFFF69B4);

    // 3-Band AICA Frequency Energy Bars (SUB / MID / TRB)
    int sub_w = (int)(wc->sub_bass * 180.0f);
    int mid_w = (int)(wc->mids     * 180.0f);
    int trb_w = (int)(wc->treble   * 180.0f);
    if (sub_w > 180) sub_w = 180;
    if (mid_w > 180) mid_w = 180;
    if (trb_w > 180) trb_w = 180;

    // Bar tracks
    frog_debug_draw_rect(x + 12, y + 10, x + 192, y + 20, 0x66220022);
    frog_debug_draw_rect(x + 12, y + 26, x + 192, y + 36, 0x66002222);
    frog_debug_draw_rect(x + 12, y + 42, x + 192, y + 52, 0x66222200);

    // Live audio-reactive fills
    if (sub_w > 0) frog_debug_draw_rect(x + 12, y + 10, x + 12 + sub_w, y + 20, 0xFFFF1493);
    if (mid_w > 0) frog_debug_draw_rect(x + 12, y + 26, x + 12 + mid_w, y + 36, 0xFF00FFFF);
    if (trb_w > 0) frog_debug_draw_rect(x + 12, y + 42, x + 12 + trb_w, y + 52, 0xFFFFD700);

    // Stereo Pan Phase Scope on right side of telemetry box
    int pan_cx = x + 230;
    int pan_cy = y + 32;
    frog_debug_draw_box(pan_cx - 26, pan_cy - 18, pan_cx + 26, pan_cy + 18, 0xAAFF69B4);
    int pan_off = (int)(wc->pan_bias * 20.0f);
    if (pan_off < -20) pan_off = -20;
    if (pan_off >  20) pan_off =  20;
    frog_debug_draw_rect(pan_cx + pan_off - 4, pan_cy - 12, pan_cx + pan_off + 4, pan_cy + 12, 0xFF00FFFF);

    // Periodic 1Hz non-blocking serial telemetry log (every 44,100 AICA samples)
    if (wc->audio.sample_count - s_last_serial_sample >= 44100) {
        s_last_serial_sample = wc->audio.sample_count;
        printf("[FROG_DEBUG] AICA SMP:%u | SUB:%d%% MID:%d%% TRB:%d%%\n",
               (unsigned int)wc->audio.sample_count,
               (int)(wc->sub_bass * 100.0f),
               (int)(wc->mids * 100.0f),
               (int)(wc->treble * 100.0f));
    }
}
