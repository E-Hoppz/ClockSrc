//## COPYRIGHT (C) 2026 FROGHOUSE GAMES Elisha Caez
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include <dc/sound/sound.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/stream.h>
#include <dc/spu.h>
#include <dc/g2bus.h>
#include <kos/fs.h>

#include "frog_audio.h"
#include "frog_util.h"
#include "frog_physics.h"
#include "frog_air_signal.h"
#include "frog_loader.h"
#include "world_clock.h"

volatile bool g_sound_initted = false;

static snd_stream_hnd_t stream_hnd = SND_STREAM_INVALID;
static file_t stream_file = FILEHND_INVALID;
static uint32_t master_sine_addr = 0;

static float tape_speed = 1.0f;
static float tape_target = 1.0f;

static FrogAirCrossover master_crossover = {0.0f, 0.0f, 0.0f, 0.0f};

static uint32_t ghost_envelopes[64] = {0};
static uint32_t envelope_decays[64] = {0};

// 128 KB Ring Buffer for zero-stutter GD-ROM / PC streaming
#define RING_BUFFER_SIZE   (128 * 1024)
// Hardware AICA circular stream buffer size:
// 32768 bytes per channel = 16384 16-bit samples per channel (~371.5 ms total / ~185.7 ms half-buffer)
#define SPU_STREAM_BYTES   32768
#define SPU_STREAM_SAMPLES 16384
#define SPU_SAMPLE_MASK    (SPU_STREAM_SAMPLES - 1)

static uint8_t stream_buffer[SND_STREAM_BUFFER_MAX] __attribute__((aligned(32)));
static uint8_t ring_buffer[RING_BUFFER_SIZE] __attribute__((aligned(32)));
static int16_t s_spu_pcm_mirror[SPU_STREAM_SAMPLES * 2] __attribute__((aligned(32)));
static uint8_t s_adpcm_io_buf[4096] __attribute__((aligned(32)));

static volatile uint32_t ring_head = 0;
static volatile uint32_t ring_tail = 0;
static volatile bool s_eof_reached = false;
static bool s_is_adpcm_stream = false;

static uint32_t s_spu_write_pos = 0;
static uint32_t s_last_hw_pos   = 0;
static volatile uint64_t g_stream_sample_counter = 0;

typedef struct {
    int16_t history;
    int16_t step_size;
} FrogAdpcmState;

static FrogAdpcmState s_adpcm_left  = {0, 127};
static FrogAdpcmState s_adpcm_right = {0, 127};

static inline int16_t frog_ymz_step(uint8_t step, FrogAdpcmState *st) {
    static const int step_table[8] = { 230, 230, 230, 230, 307, 409, 512, 614 };
    int sign  = step & 8;
    int delta = step & 7;
    int diff  = ((1 + (delta << 1)) * st->step_size) >> 3;
    if (diff > 32767) diff = 32767;
    int newval = ((int)st->history * 254) / 256;
    newval = sign ? (newval - diff) : (newval + diff);
    if (newval > 32767)  newval = 32767;
    if (newval < -32768) newval = -32768;
    int nstep = (step_table[delta] * st->step_size) >> 8;
    if (nstep < 127)   nstep = 127;
    if (nstep > 24576) nstep = 24576;
    st->step_size = (int16_t)nstep;
    st->history   = (int16_t)newval;
    return (int16_t)newval;
}

#define SPU_TELEMETRY_ADDR 0xa09f0000

typedef struct {
    uint32_t magic;
    float sub_bass;
    float mids;
    float treble;
    float mid_energy;
    float side_energy;
    float pan_bias;
} __attribute__((packed)) SpuTelemetry;

extern WorldClock wc;

uint64_t frog_audio_get_monotonic_samples(void) {
    return g_stream_sample_counter;
}

void frog_audio_init_ghost_channels(void) {
    int16_t sine_table[1024];
    for (int i = 0; i < 1024; i++) {
        sine_table[i] = (int16_t)(sinf((float)i / 1024.0f * 6.28318f) * 32767.0f);
    }
    master_sine_addr = snd_mem_malloc(2048);
    if (!master_sine_addr) return;

    spu_memload(master_sine_addr, sine_table, 2048);
}

void frog_audio_effects_tape_stop(void) { tape_target = 0.0f; }
void frog_audio_effects_tape_start(void) { tape_target = 1.0f; wc.audio.is_paused = false; }
void frog_audio_effects_scratch(float amount) { tape_speed = 1.0f + (amount * 2.0f); }
void frog_audio_stream_pause(void) { wc.audio.is_paused = !wc.audio.is_paused; }

void frog_audio_set_volume(int vol) {
    if (stream_hnd != SND_STREAM_INVALID) snd_stream_volume(stream_hnd, vol);
}

void frog_audio_set_pitch(uint32_t channel, float pitch_multiplier) {
    (void)channel;
    (void)pitch_multiplier;
}

static void ring_buffer_push_bytes(const uint8_t *src, uint32_t count) {
    uint32_t head = ring_head;
    uint32_t space_to_end = RING_BUFFER_SIZE - head;
    if (count > space_to_end) {
        memcpy(&ring_buffer[head], src, space_to_end);
        memcpy(&ring_buffer[0], src + space_to_end, count - space_to_end);
        ring_head = count - space_to_end;
    } else {
        memcpy(&ring_buffer[head], src, count);
        ring_head = (head + count) % RING_BUFFER_SIZE;
    }
}

static void pump_file_to_ring(uint32_t target_pcm_bytes) {
    if (stream_file == FILEHND_INVALID || s_eof_reached) return;

    if (s_is_adpcm_stream) {
        uint32_t adpcm_bytes = target_pcm_bytes >> 2;
        if (adpcm_bytes > sizeof(s_adpcm_io_buf)) adpcm_bytes = sizeof(s_adpcm_io_buf);
        int got = fs_read(stream_file, s_adpcm_io_buf, adpcm_bytes);
        if (got <= 0) {
            s_eof_reached = true;
            return;
        }
        int16_t decoded_pair[2];
        for (int i = 0; i < got; i++) {
            uint8_t b = s_adpcm_io_buf[i];
            decoded_pair[0] = frog_ymz_step(b & 0x0F, &s_adpcm_left);
            decoded_pair[1] = frog_ymz_step((b >> 4) & 0x0F, &s_adpcm_right);
            ring_buffer_push_bytes((const uint8_t *)decoded_pair, 4);
        }
    } else {
        uint32_t head = ring_head;
        uint32_t space_to_end = RING_BUFFER_SIZE - head;
        if (target_pcm_bytes > space_to_end) {
            int read1 = fs_read(stream_file, &ring_buffer[head], space_to_end);
            if (read1 <= 0) {
                s_eof_reached = true;
            } else {
                head = (head + (uint32_t)read1) % RING_BUFFER_SIZE;
                ring_head = head;
                if ((uint32_t)read1 < space_to_end) {
                    s_eof_reached = true;
                } else {
                    int read2 = fs_read(stream_file, &ring_buffer[0], target_pcm_bytes - space_to_end);
                    if (read2 <= 0) {
                        s_eof_reached = true;
                    } else {
                        ring_head = (uint32_t)read2 % RING_BUFFER_SIZE;
                        if ((uint32_t)read2 < (target_pcm_bytes - space_to_end)) {
                            s_eof_reached = true;
                        }
                    }
                }
            }
        } else {
            int read = fs_read(stream_file, &ring_buffer[head], target_pcm_bytes);
            if (read <= 0) {
                s_eof_reached = true;
            } else {
                ring_head = (head + (uint32_t)read) % RING_BUFFER_SIZE;
                if ((uint32_t)read < target_pcm_bytes) {
                    s_eof_reached = true;
                }
            }
        }
    }
}

/* KOS snd_stream_fill passes smp_req and reads *smp_recv in BYTES, not frames. */
static void* frog_internal_stream_cb(snd_stream_hnd_t hnd, int smp_req, int *smp_recv) {
    (void)hnd;
    uint32_t bytes_req = (smp_req > 0) ? (uint32_t)smp_req : 0U;
    if (bytes_req > sizeof(stream_buffer)) {
        bytes_req = sizeof(stream_buffer);
    }
    bytes_req &= ~3U;
    *smp_recv = (int)bytes_req;

    if (bytes_req == 0) {
        return stream_buffer;
    }

    uint32_t stereo_frames = bytes_req >> 2;

    if (stream_file == FILEHND_INVALID || wc.audio.is_paused || wc.audio.is_done) {
        memset(stream_buffer, 0, bytes_req);
    } else {
        uint32_t head = ring_head;
        uint32_t tail = ring_tail;
        uint32_t fill = (head >= tail) ? (head - tail) : (RING_BUFFER_SIZE - tail + head);

        // If the ring buffer is momentarily low during a 32KB half-buffer callback, top it up on the spot
        while (fill < bytes_req && !s_eof_reached) {
            uint32_t free_space = RING_BUFFER_SIZE - fill - 1;
            uint32_t chunk = (free_space >= 16384U) ? 16384U : (free_space & ~3U);
            if (chunk == 0U) break;
            uint32_t prev_fill = fill;
            pump_file_to_ring(chunk);
            head = ring_head;
            fill = (head >= tail) ? (head - tail) : (RING_BUFFER_SIZE - tail + head);
            if (fill <= prev_fill) break;
        }

        if (fill < bytes_req) {
            if (s_eof_reached) {
                wc.audio.is_done = true;
            }
            if (fill > 0) {
                uint32_t space_to_end = RING_BUFFER_SIZE - tail;
                if (fill > space_to_end) {
                    memcpy(stream_buffer, &ring_buffer[tail], space_to_end);
                    memcpy(&stream_buffer[space_to_end], &ring_buffer[0], fill - space_to_end);
                } else {
                    memcpy(stream_buffer, &ring_buffer[tail], fill);
                }
                ring_tail = head;
                memset(&stream_buffer[fill], 0, bytes_req - fill);
            } else {
                memset(stream_buffer, 0, bytes_req);
            }
        } else {
            uint32_t space_to_end = RING_BUFFER_SIZE - tail;
            if (bytes_req > space_to_end) {
                memcpy(stream_buffer, &ring_buffer[tail], space_to_end);
                memcpy(&stream_buffer[space_to_end], &ring_buffer[0], bytes_req - space_to_end);
                ring_tail = bytes_req - space_to_end;
            } else {
                memcpy(stream_buffer, &ring_buffer[tail], bytes_req);
                ring_tail = (tail + bytes_req) % RING_BUFFER_SIZE;
            }
        }
    }

    const int16_t *pcm = (const int16_t *)stream_buffer;
    for (uint32_t i = 0; i < stereo_frames; i++) {
        uint32_t dst_idx = ((s_spu_write_pos + i) & SPU_SAMPLE_MASK) << 1;
        s_spu_pcm_mirror[dst_idx]     = pcm[i << 1];
        s_spu_pcm_mirror[dst_idx + 1] = pcm[(i << 1) + 1];
    }
    s_spu_write_pos = (s_spu_write_pos + stereo_frames) & SPU_SAMPLE_MASK;

    return stream_buffer;
}

void frog_audio_stream_start(const char *filepath) {
    if (stream_file != FILEHND_INVALID) fs_close(stream_file);
    stream_file = fs_open(filepath, O_RDONLY);
    if (stream_file == FILEHND_INVALID) return;

    size_t len = strlen(filepath);
    s_is_adpcm_stream = (len > 6 && strcmp(filepath + len - 6, ".adpcm") == 0);
    s_adpcm_left.history = 0;  s_adpcm_left.step_size = 127;
    s_adpcm_right.history = 0; s_adpcm_right.step_size = 127;

    ring_head = 0;
    ring_tail = 0;
    s_eof_reached = false;
    memset(ring_buffer, 0, RING_BUFFER_SIZE);
    memset(s_spu_pcm_mirror, 0, sizeof(s_spu_pcm_mirror));

    // Prefill 96 KB of decoded PCM into the 128 KB ring_buffer so snd_stream_start's 64 KB prefill leaves 32 KB headroom
    for (int i = 0; i < 6; i++) {
        pump_file_to_ring(16384);
    }

    tape_speed = 1.0f;
    tape_target = 1.0f;
    wc.audio.is_done = false;
    wc.audio.is_paused = false;

    s_spu_write_pos = 0;
    s_last_hw_pos   = 0;
    if (stream_hnd != SND_STREAM_INVALID && !frog_loader_is_g2_locked()) {
        snd_stream_stop(stream_hnd);
        snd_stream_start(stream_hnd, 44100, 1);
        s_last_hw_pos = frog_audio_get_position(0) & SPU_SAMPLE_MASK;
    }
}

void frog_audio_stream_stop(void) {
    if (stream_file != FILEHND_INVALID) {
        fs_close(stream_file);
        stream_file = FILEHND_INVALID;
    }
    wc.audio.is_done = true;
}

void frog_audio_stream_update(void) {
    if (stream_file != FILEHND_INVALID && !wc.audio.is_paused && !wc.audio.is_done && !s_eof_reached) {
        uint32_t head = ring_head;
        uint32_t tail = ring_tail;
        uint32_t fill = (head >= tail) ? (head - tail) : (RING_BUFFER_SIZE - tail + head);
        uint32_t free_space = RING_BUFFER_SIZE - fill - 1;

        if (fill < 65536U && free_space >= 16384U) {
            pump_file_to_ring(16384U);
        } else if (free_space >= 8192U) {
            pump_file_to_ring(8192U);
        }
    }

    if (!g_sound_initted || stream_hnd == SND_STREAM_INVALID || frog_loader_is_g2_locked()) {
        return;
    }

    snd_stream_poll(stream_hnd);

    uint32_t hw_pos = frog_audio_get_position(0) & SPU_SAMPLE_MASK;
    uint32_t delta_samples = (hw_pos - s_last_hw_pos) & SPU_SAMPLE_MASK;
    g_stream_sample_counter += delta_samples;

    if (stream_file == FILEHND_INVALID || wc.audio.is_paused || wc.audio.is_done) {
        wc.sub_bass    *= 0.85f;
        wc.mids        *= 0.85f;
        wc.treble      *= 0.85f;
        wc.master_peak *= 0.85f;
        wc.mid_energy  *= 0.85f;
        wc.side_energy *= 0.85f;
    } else if (delta_samples > 0) {
        volatile SpuTelemetry *telemetry = (volatile SpuTelemetry *)SPU_TELEMETRY_ADDR;
        if (telemetry->magic == 0x46524f47) {
            wc.sub_bass    = telemetry->sub_bass;
            wc.mids        = telemetry->mids;
            wc.treble      = telemetry->treble;
            wc.mid_energy  = telemetry->mid_energy;
            wc.side_energy = telemetry->side_energy;
            wc.pan_bias    = telemetry->pan_bias;
            wc.master_peak = (wc.sub_bass + wc.mids + wc.treble) * 0.333333f;
        } else {
            float peak_l = 0.0f, peak_m = 0.0f, peak_h = 0.0f;
            float left_accum = 0.0f, right_accum = 0.0f;
            float peak_mid = 0.0f, peak_side = 0.0f;

            uint32_t analyze_count = (delta_samples > 1024U) ? 1024U : delta_samples;
            for (uint32_t s = 0; s < analyze_count; s++) {
                uint32_t idx = ((s_last_hw_pos + s) & SPU_SAMPLE_MASK) << 1;
                float left_sample  = (float)s_spu_pcm_mirror[idx]     * 0.000030517578125f;
                float right_sample = (float)s_spu_pcm_mirror[idx + 1] * 0.000030517578125f;

                float abs_l = fabsf(left_sample);
                float abs_r = fabsf(right_sample);
                left_accum  += abs_l;
                right_accum += abs_r;

                float mid  = (left_sample + right_sample) * 0.5f;
                float side = (left_sample - right_sample) * 0.5f;
                if (fabsf(mid)  > peak_mid)  peak_mid  = fabsf(mid);
                if (fabsf(side) > peak_side) peak_side = fabsf(side);

                float l, m, h;
                frog_air_isolate_bands(&master_crossover, mid, &l, &m, &h);

                float al = fabsf(l) * 1.25f;
                float am = fabsf(m) * 1.40f;
                float ah = fabsf(h) * 2.20f;
                if (al > 1.0f) al = 1.0f;
                if (am > 1.0f) am = 1.0f;
                if (ah > 1.0f) ah = 1.0f;

                if (al > peak_l) peak_l = al;
                if (am > peak_m) peak_m = am;
                if (ah > peak_h) peak_h = ah;
            }

            wc.sub_bass    = (peak_l > wc.sub_bass) ? (wc.sub_bass * 0.35f + peak_l * 0.65f) : (wc.sub_bass * 0.80f + peak_l * 0.20f);
            wc.mids        = (peak_m > wc.mids)     ? (wc.mids * 0.35f + peak_m * 0.65f)     : (wc.mids * 0.80f + peak_m * 0.20f);
            wc.treble      = (peak_h > wc.treble)   ? (wc.treble * 0.35f + peak_h * 0.65f)   : (wc.treble * 0.78f + peak_h * 0.22f);
            wc.master_peak = (wc.sub_bass + wc.mids + wc.treble) * 0.333333f;

            wc.mid_energy  = (wc.mid_energy  * 0.60f) + (peak_mid  * 0.40f);
            wc.side_energy = (wc.side_energy * 0.60f) + (peak_side * 0.40f);

            float total_energy = left_accum + right_accum;
            if (total_energy > 0.001f) {
                float raw_pan = (right_accum - left_accum) / total_energy;
                wc.pan_bias = (wc.pan_bias * 0.65f) + (raw_pan * 0.35f);
            }
        }
    }

    s_last_hw_pos = hw_pos;
}

uint32_t frog_audio_get_position(uint32_t channel) {
    g2_fifo_wait();
    return (uint32_t)snd_get_pos(channel);
}

void frog_audio_init(void) {
    if (g_sound_initted) return;

    if (snd_init() < 0) {
        frog_util_log("AUDIO ERROR: SPU hardware initialization failed.");
        return;
    }
    if (snd_stream_init() < 0) return;

    g_sound_initted = true;

    // Tuned 3-band crossover: Sub-Bass (~105Hz low-pass) & Treble (~2.1kHz high-pass)
    frog_air_crossover_init(&master_crossover, 0.015f, 0.30f);
    frog_audio_init_ghost_channels();

    s_spu_write_pos = 0;
    s_last_hw_pos   = 0;
    stream_hnd = snd_stream_alloc(frog_internal_stream_cb, SPU_STREAM_BYTES);
    if (stream_hnd != SND_STREAM_INVALID) {
        snd_stream_start(stream_hnd, 44100, 1);
        g2_fifo_wait();
        s_last_hw_pos = (uint32_t)(snd_get_pos(0) & SPU_SAMPLE_MASK);
        g_stream_sample_counter = 0;
    }

    printf("FROG_AUDIO: 'World Clock' Hardware AICA Playhead Flywheel Spinning at 44.1kHz.\n");
}

void frog_audio_stream_rewind(void) {
    if (stream_file == FILEHND_INVALID) return;
    fs_seek(stream_file, 0, SEEK_SET);

    s_adpcm_left.history = 0;  s_adpcm_left.step_size = 127;
    s_adpcm_right.history = 0; s_adpcm_right.step_size = 127;
    ring_head = 0;
    ring_tail = 0;
    s_eof_reached = false;
    memset(ring_buffer, 0, RING_BUFFER_SIZE);
    memset(s_spu_pcm_mirror, 0, sizeof(s_spu_pcm_mirror));

    // Prefill 96 KB of decoded PCM into the 128 KB ring_buffer so snd_stream_start's 64 KB prefill leaves 32 KB headroom
    for (int i = 0; i < 6; i++) {
        pump_file_to_ring(16384);
    }

    wc.audio.is_done = false;
    wc.audio.is_paused = false;

    s_spu_write_pos = 0;
    s_last_hw_pos   = 0;
    if (stream_hnd != SND_STREAM_INVALID && !frog_loader_is_g2_locked()) {
        snd_stream_stop(stream_hnd);
        snd_stream_start(stream_hnd, 44100, 1);
        s_last_hw_pos = frog_audio_get_position(0) & SPU_SAMPLE_MASK;
    }
    frog_util_log("AUDIO: Deck Rewound to Start.");
}

void frog_audio_trigger_momentum(uint32_t channel, uint32_t decay_rate) {
    if (channel < 64) {
        ghost_envelopes[channel] = 255;
        envelope_decays[channel] = decay_rate;
    }
}

uint32_t frog_audio_get_envelope_vol(uint32_t channel) {
    if (channel < 64) {
        uint32_t decay = envelope_decays[channel] ? envelope_decays[channel] : 2;
        if (ghost_envelopes[channel] > decay) {
            ghost_envelopes[channel] -= decay;
        } else {
            ghost_envelopes[channel] = 0;
        }
        return ghost_envelopes[channel];
    }
    return 0;
}

void frog_audio_set_crossovers(float low_coeff, float high_coeff) {
    master_crossover.lp_coeff = low_coeff;
    master_crossover.hp_coeff = high_coeff;
}

void frog_audio_set_pan(uint32_t channel, int pan) {
    (void)channel;
    (void)pan;
}

void frog_audio_play_spatial_sfx(uint32_t channel, vec3_t sfx_pos, vec3_t cam_pos, vec3_t cam_target, vec3_t cam_up, float max_radius) {
    (void)channel;
    (void)sfx_pos;
    (void)cam_pos;
    (void)cam_target;
    (void)cam_up;
    (void)max_radius;
}

void frog_audio_queue_cmd(uint32_t cmd, uint32_t ch, uint32_t val1, uint32_t val2) {
    (void)cmd;
    (void)ch;
    (void)val1;
    (void)val2;
}

void frog_audio_mailbox_flush(void) {
}

void frog_audio_set_granular_loop(uint32_t channel, uint32_t start_addr, uint32_t loop_start, uint32_t loop_end) {
    (void)channel;
    (void)start_addr;
    (void)loop_start;
    (void)loop_end;
}

void frog_audio_set_format(uint32_t channel, uint32_t format) {
    (void)channel;
    (void)format;
}

void frog_audio_set_effect_send(uint32_t channel, uint32_t dsp_level) {
    (void)channel;
    (void)dsp_level;
}

void frog_audio_apply_environmental_acoustics(uint64_t active_channels_mask, FrogEnvZone zone) {
    (void)active_channels_mask;
    (void)zone;
}

void frog_audio_set_wavetable_synth(uint32_t channel, uint32_t wave_type, float frequency, float modulation_depth) {
    (void)channel;
    (void)wave_type;
    (void)frequency;
    (void)modulation_depth;
}
