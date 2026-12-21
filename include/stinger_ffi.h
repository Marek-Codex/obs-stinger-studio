#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct StingerFrameUniforms {
    float t_raw;
    float phase_in;
    float phase_out;
    float hold_start;
    float hold_end;
    float hold_progress;
    float cut_point;
    uint32_t style_id;
    float angle_rad;
    uint32_t layers;
    float softness;
    uint32_t iris_sides;
    float primary_rgba[4];
    float secondary_rgba[4];
    float accent_rgba[4];
    float fx_glitch;
    float fx_vhs;
    float fx_chromatic;
    float fx_grunge;
    float fx_glow;
    float fx_anamorphic;
    float fx_halftone;
    float fx_particles;
    float fx_env;
    float cut_flash;
    float brand_opacity;
    float brand_scale;
    float brand_offset_x;
    float brand_offset_y;
    float brand_rotation_rad;
    float brand_glow;
    float brand_sheen;
    uint32_t brand_frame_id;
} StingerFrameUniforms;

void stinger_free_string(char *ptr);
void stinger_free_bytes(uint8_t *ptr, size_t len);
void stinger_free_pcm(float *ptr, size_t floats);

char *stinger_presets_json(void);
char *stinger_default_recipe_json(void);
char *stinger_validate_recipe_json(const char *recipe_json);

bool stinger_compute_uniforms(const char *recipe_json, float t, uint32_t duration_ms,
                              StingerFrameUniforms *out);
void stinger_audio_mix_gains(const char *recipe_json, float t, float *out_a, float *out_b);

float *stinger_synthesize_sfx_pcm(const char *recipe_json, uint32_t duration_ms,
                                  uint32_t sample_rate, size_t *out_frames);
uint8_t *stinger_synthesize_sfx_wav(const char *recipe_json, uint32_t duration_ms,
                                    size_t *out_len);

void stinger_render_preview_rgba(const char *recipe_json, float t, uint32_t width, uint32_t height,
                                 const uint8_t *brand_rgba, uint32_t brand_w, uint32_t brand_h,
                                 uint8_t *out_rgba);

#ifdef __cplusplus
}
#endif
