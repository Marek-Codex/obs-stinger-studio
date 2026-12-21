#include "StingerRenderer.h"
#include "stinger_ffi.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <util/base.h>
#include <obs.h>
#include <util/bmem.h>
#include <util/platform.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <sstream>
#include <thread>

namespace {

vec4 v4(float x, float y, float z, float w)
{
    vec4 v;
    vec4_set(&v, x, y, z, w);
    return v;
}

std::thread g_warmup;
std::atomic<bool> g_warmup_stop{false};
std::atomic<bool> g_warmup_done{false};
std::atomic<uint32_t> g_warm_styles{0};

void warmup_thread(std::string path, std::string module, uint32_t adapter)
{
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
    graphics_t *graphics = nullptr;
    if (gs_create(&graphics, module.c_str(), adapter) == GS_SUCCESS) {
        gs_enter_context(graphics);
        StingerRenderer renderer;
        if (renderer.load(path.c_str())) {
            for (uint32_t i = 0; i < StingerRenderer::kStyles && !g_warmup_stop; i++) {
                renderer.prepare(i);
                g_warm_styles |= 1u << i;
            }
        }
        renderer.release();
        gs_leave_context();
        gs_destroy(graphics);
    } else {
        blog(LOG_WARNING, "[obs-stinger-studio] Shader warm-up device unavailable; styles will compile on first use");
    }
    if (!g_warmup_stop) {
        g_warm_styles = ~0u;
        g_warmup_done = true;
    }
}

} // namespace

void stinger_shader_warmup_start(const char *effect_path)
{
    obs_video_info ovi{};
    if (!effect_path || !*effect_path || g_warmup_done.load() || g_warmup.joinable() ||
        !obs_get_video_info(&ovi))
        return;
    g_warmup_stop = false;
    g_warmup = std::thread(warmup_thread, std::string(effect_path), std::string(ovi.graphics_module), ovi.adapter);
}

void stinger_shader_warmup_stop()
{
    g_warmup_stop = true;
    if (g_warmup.joinable())
        g_warmup.join();
    if (g_warm_styles.load() != ~0u)
        g_warmup_done = false;
}

bool stinger_shader_is_warm(uint32_t style_id)
{
    return style_id < StingerRenderer::kStyles && ((g_warm_styles.load() >> style_id) & 1u);
}

bool StingerRenderer::load(const char *effect_path)
{
    if (!m_black) {
        const uint8_t zero[4] = {0, 0, 0, 0};
        const uint8_t *data = zero;
        m_black = gs_texture_create(1, 1, GS_RGBA, 1, &data, 0);
    }
    if (!effect_path) {
        blog(LOG_ERROR, "[obs-stinger-studio] Shader file effects/stinger_studio.effect not found");
        return false;
    }
    char *text = os_quick_read_utf8_file(effect_path);
    if (!text) {
        blog(LOG_ERROR, "[obs-stinger-studio] Could not read shader '%s'", effect_path);
        return false;
    }
    m_source = text;
    m_path = effect_path;
    bfree(text);
    return true;
}

bool StingerRenderer::prepare(uint32_t style_id)
{
    if (style_id >= kStyles || m_source.empty() || m_failed[style_id])
        return false;
    if (m_effects[style_id])
        return true;

    std::istringstream in(m_source);
    std::string line, text;
    text.reserve(m_source.size());
    const std::string keep = "/*@" + std::to_string(style_id) + "*/";
    while (std::getline(in, line)) {
        const size_t tag = line.find("/*@");
        if (tag == std::string::npos || line.compare(tag, keep.size(), keep) == 0)
            text += line;
        text += '\n';
    }
    char *err = nullptr;
    m_effects[style_id] = gs_effect_create(text.c_str(), m_path.c_str(), &err);
    if (!m_effects[style_id]) {
        m_failed[style_id] = true;
        blog(LOG_ERROR, "[obs-stinger-studio] Failed to compile style %u: %s", style_id,
             err ? err : "unknown error");
    }
    bfree(err);
    return m_effects[style_id] != nullptr;
}

void StingerRenderer::release()
{
    gs_texrender_destroy(m_scene);
    m_scene = nullptr;
    for (auto *group : {&m_down, &m_up}) {
        for (auto &rt : *group) {
            gs_texrender_destroy(rt);
            rt = nullptr;
        }
    }
    for (auto &rt : m_streak) {
        gs_texrender_destroy(rt);
        rt = nullptr;
    }
    if (m_black)
        gs_texture_destroy(m_black);
    m_black = nullptr;
    for (auto &effect : m_effects) {
        if (effect)
            gs_effect_destroy(effect);
        effect = nullptr;
    }
    m_effect = nullptr;
}

gs_eparam_t *StingerRenderer::param(const char *name) const
{
    return gs_effect_get_param_by_name(m_effect, name);
}

void StingerRenderer::draw(const char *technique, uint32_t cx, uint32_t cy,
                           std::initializer_list<Inputs> textures, const vec4 &src_texel)
{
    for (const Constants &c : m_constants)
        gs_effect_set_vec4(param(c.name), &c.value);
    gs_effect_set_vec4(param("src_texel"), &src_texel);
    for (const Inputs &t : textures)
        gs_effect_set_texture(param(t.name), t.texture ? t.texture : m_black);
    while (gs_effect_loop(m_effect, technique))
        gs_draw_sprite(nullptr, 0, cx, cy);
}

bool StingerRenderer::pass(gs_texrender_t *&target, const char *technique, gs_texture_t *src, uint32_t cx,
                           uint32_t cy, float step, float mix, gs_texture_t *bloom)
{
    if (!target)
        target = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
    gs_texrender_reset(target);
    if (!gs_texrender_begin(target, cx, cy))
        return false;
    gs_ortho(0.0f, static_cast<float>(cx), 0.0f, static_cast<float>(cy), -100.0f, 100.0f);
    draw(technique, cx, cy, {{"tex_src", src}, {"tex_bloom", bloom}},
         v4(1.0f / gs_texture_get_width(src), 1.0f / gs_texture_get_height(src), step, mix));
    gs_texrender_end(target);
    return true;
}

bool StingerRenderer::render(const StingerFrameInput &in)
{
    if (!in.cx || !in.cy)
        return false;

    StingerFrameUniforms u{};
    if (!stinger_compute_uniforms(in.recipe_json, in.t, in.duration_ms, &u) || !prepare(u.style_id))
        return false;
    m_effect = m_effects[u.style_id];

    // Virtual shutter, wide open at 100 %. The emblem moves by the difference between its pose
    // at shutter open and shutter close.
    const float shutter = u.fx_motion_blur * 0.022f / std::max(u.duration_s, 0.1f);
    const bool in_motion = u.t_raw > 0.0f && u.t_raw < 1.0f &&
                           (u.t_raw < u.hold_start + 0.12f / u.duration_s || u.t_raw > u.hold_end);
    // Shards and blades travel far per frame and are cheap to draw, so they get a denser shutter.
    const bool dense = u.style_id == 5 || u.style_id == 10;
    const float samples = (in_motion && u.fx_motion_blur > 0.02f)
                              ? std::min(8.0f, 2.0f + std::round(u.fx_motion_blur * (dense ? 10.0f : 4.0f)))
                              : 1.0f;
    vec4 delta = v4(0.0f, 0.0f, 0.0f, 0.0f);
    if (samples > 1.0f) {
        StingerFrameUniforms u0{}, u1{};
        stinger_compute_uniforms(in.recipe_json, in.t - shutter * 0.5f, in.duration_ms, &u0);
        stinger_compute_uniforms(in.recipe_json, in.t + shutter * 0.5f, in.duration_ms, &u1);
        if (u0.brand_opacity > 0.0f && u1.brand_opacity > 0.0f)
            delta = v4(u1.brand_scale - u0.brand_scale, u1.brand_rotation_rad - u0.brand_rotation_rad,
                       u1.brand_offset_x - u0.brand_offset_x, u1.brand_offset_y - u0.brand_offset_y);
    }

    const float w = static_cast<float>(in.cx);
    const float h = static_cast<float>(in.cy);
    m_constants = {{
        {"timing_a", v4(u.t_raw, shutter, u.hold_start, u.hold_end)},
        {"timing_b", v4(u.cut_point, u.t_raw * u.duration_s, static_cast<float>(u.easing_id), u.duration_s)},
        {"shape_a", v4(static_cast<float>(u.style_id), u.angle_rad, static_cast<float>(u.layers), u.softness)},
        {"shape_b", v4(static_cast<float>(u.iris_sides), w, h, in.brand ? 1.0f : 0.0f)},
        {"fx_a", v4(u.fx_glitch, u.fx_vhs, u.fx_chromatic, u.fx_grunge)},
        {"fx_b", v4(u.fx_glow, u.fx_anamorphic, u.fx_halftone, u.fx_particles)},
        {"fx_c", v4(0.0f, u.fx_camera, u.fx_env, samples)},
        {"brand_a", v4(u.brand_opacity, u.brand_scale, u.brand_rotation_rad, in.brand_aspect)},
        {"brand_b", v4(u.brand_offset_x, u.brand_offset_y, u.brand_glow, u.brand_sheen)},
        {"brand_c", v4(static_cast<float>(u.brand_frame_id), u.brand_glitch, 0.0f, 0.0f)},
        {"brand_d", delta},
        {"col_primary", v4(u.primary_rgba[0], u.primary_rgba[1], u.primary_rgba[2], 1.0f)},
        {"col_secondary", v4(u.secondary_rgba[0], u.secondary_rgba[1], u.secondary_rgba[2], 1.0f)},
        {"col_accent", v4(u.accent_rgba[0], u.accent_rgba[1], u.accent_rgba[2], 1.0f)},
    }};

    // Work on the encoded values OBS hands us, exactly as they come in.
    const bool prev_linear = gs_set_linear_srgb(false);
    const bool prev_fb = gs_framebuffer_srgb_enabled();
    gs_enable_framebuffer_srgb(false);
    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);

    if (!m_scene)
        m_scene = gs_texrender_create(GS_RGBA16F, GS_ZS_NONE);
    gs_texture_t *scene = nullptr;
    gs_texrender_reset(m_scene);
    if (gs_texrender_begin(m_scene, in.cx, in.cy)) {
        gs_ortho(0.0f, w, 0.0f, h, -100.0f, 100.0f);
        draw("Scene", in.cx, in.cy, {{"tex_a", in.scene_a}, {"tex_b", in.scene_b}, {"tex_brand", in.brand}},
             v4(0.0f, 0.0f, 0.0f, 0.0f));
        gs_texrender_end(m_scene);
        scene = gs_texrender_get_texture(m_scene);
    }
    gs_texture_t *bloom = m_black;
    gs_texture_t *streak = m_black;

    if (scene && u.fx_env > 0.0f) {
        gs_texture_t *levels[kLevels] = {};
        uint32_t lw[kLevels], lh[kLevels];
        gs_texture_t *src = scene;
        int count = 0;
        for (int i = 0; i < kLevels; i++) {
            lw[i] = std::max(in.cx >> (i + 1), 4u);
            lh[i] = std::max(in.cy >> (i + 1), 4u);
            if (!pass(m_down[i], i == 0 ? "Bright" : "Down", src, lw[i], lh[i]))
                break;
            src = levels[i] = gs_texrender_get_texture(m_down[i]);
            count++;
        }
        if (count == kLevels) {
            bloom = levels[kLevels - 1];
            for (int i = kLevels - 2; i >= 0; i--) {
                if (!pass(m_up[i], "Up", bloom, lw[i], lh[i], 1.0f, 0.88f, levels[i]))
                    break;
                bloom = gs_texrender_get_texture(m_up[i]);
            }
            if (u.fx_anamorphic > 0.01f &&
                pass(m_streak[0], "Streak", levels[1], lw[1], lh[1], 1.6f, 1.0f) &&
                pass(m_streak[1], "Streak", gs_texrender_get_texture(m_streak[0]), lw[1], lh[1],
                     lw[1] / 48.0f, 0.0f))
                streak = gs_texrender_get_texture(m_streak[1]);
        }
    }

    if (scene)
        draw("Final", in.cx, in.cy, {{"tex_src", scene}, {"tex_bloom", bloom}, {"tex_streak", streak}},
             v4(1.0f / w, 1.0f / h, 1.0f, 0.0f));

    gs_blend_state_pop();
    gs_enable_framebuffer_srgb(prev_fb);
    gs_set_linear_srgb(prev_linear);
    return scene != nullptr;
}
