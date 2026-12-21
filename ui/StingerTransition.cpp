#include "StingerTransition.h"
#include "stinger_ffi.h"

#include <graphics/graphics.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/platform.h>

#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPixmap>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct StingerContext {
    obs_source_t *source = nullptr;
    gs_effect_t *effect = nullptr;
    gs_texture_t *brand_tex = nullptr;
    gs_texture_t *empty_tex = nullptr;

    // Effect parameter handles
    gs_eparam_t *p_tex_a = nullptr;
    gs_eparam_t *p_tex_b = nullptr;
    gs_eparam_t *p_tex_brand = nullptr;
    gs_eparam_t *p_t_raw = nullptr;
    gs_eparam_t *p_t_eased = nullptr;
    gs_eparam_t *p_cut_point = nullptr;
    gs_eparam_t *p_style_id = nullptr;
    gs_eparam_t *p_angle_rad = nullptr;
    gs_eparam_t *p_layers = nullptr;
    gs_eparam_t *p_softness = nullptr;
    gs_eparam_t *p_iris_sides = nullptr;
    gs_eparam_t *p_col_primary = nullptr;
    gs_eparam_t *p_col_secondary = nullptr;
    gs_eparam_t *p_col_accent = nullptr;
    gs_eparam_t *p_fx_glitch = nullptr;
    gs_eparam_t *p_fx_vhs = nullptr;
    gs_eparam_t *p_fx_chromatic = nullptr;
    gs_eparam_t *p_fx_grunge = nullptr;
    gs_eparam_t *p_fx_glow = nullptr;
    gs_eparam_t *p_fx_env = nullptr;
    gs_eparam_t *p_cut_flash = nullptr;
    gs_eparam_t *p_brand_enabled = nullptr;
    gs_eparam_t *p_brand_opacity = nullptr;
    gs_eparam_t *p_brand_scale = nullptr;
    gs_eparam_t *p_brand_offset = nullptr;
    gs_eparam_t *p_brand_rot = nullptr;
    gs_eparam_t *p_brand_aspect = nullptr;
    gs_eparam_t *p_brand_glow = nullptr;
    gs_eparam_t *p_viewport_size = nullptr;

    // Recipe & cached GPU brand image
    std::mutex data_mutex;
    std::string recipe_json;
    QImage pending_brand;
    bool brand_dirty = false;
    bool brand_valid = false;
    float brand_aspect = 1.0f;

    // Lock-free audio fade params for OBS audio callbacks
    std::atomic<int> audio_fade_mode{0}; // 0=crossfade, 1=fade_out_fade_in, 2=cut_at_peak
    std::atomic<float> cut_point{0.5f};

    // Pre-synthesized SFX stereo PCM (swapped in update(), read via try_to_lock in audio_render)
    std::mutex sfx_mutex;
    std::vector<float> sfx_pcm;
    uint32_t sfx_sample_rate = 48000;
    size_t sfx_cursor = 0;
    std::atomic<bool> sfx_playing{false};
};

static std::string take_rust_string(char *ptr)
{
    if (!ptr)
        return "{}";
    std::string out(ptr);
    stinger_free_string(ptr);
    return out;
}

static float smoothstep_f(float e0, float e1, float x)
{
    if (std::fabs(e1 - e0) < 1e-6f)
        return x >= e1 ? 1.0f : 0.0f;
    float u = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

static float mix_a_cb(void *data, float t)
{
    auto *ctx = static_cast<StingerContext *>(data);
    int mode = ctx->audio_fade_mode.load(std::memory_order_relaxed);
    float cp = ctx->cut_point.load(std::memory_order_relaxed);
    t = std::clamp(t, 0.0f, 1.0f);
    if (mode == 1)
        return t < cp ? (1.0f - smoothstep_f(0.0f, cp, t)) : 0.0f;
    if (mode == 2)
        return t < cp ? 1.0f : 0.0f;
    return std::cos(t * kPi * 0.5f);
}

static float mix_b_cb(void *data, float t)
{
    auto *ctx = static_cast<StingerContext *>(data);
    int mode = ctx->audio_fade_mode.load(std::memory_order_relaxed);
    float cp = ctx->cut_point.load(std::memory_order_relaxed);
    t = std::clamp(t, 0.0f, 1.0f);
    if (mode == 1)
        return t < cp ? 0.0f : smoothstep_f(cp, 1.0f, t);
    if (mode == 2)
        return t < cp ? 0.0f : 1.0f;
    return std::sin(t * kPi * 0.5f);
}

static void cache_effect_params(StingerContext *ctx)
{
    if (!ctx->effect)
        return;
    gs_effect_t *e = ctx->effect;
    ctx->p_tex_a = gs_effect_get_param_by_name(e, "tex_a");
    ctx->p_tex_b = gs_effect_get_param_by_name(e, "tex_b");
    ctx->p_tex_brand = gs_effect_get_param_by_name(e, "tex_brand");
    ctx->p_t_raw = gs_effect_get_param_by_name(e, "t_raw");
    ctx->p_t_eased = gs_effect_get_param_by_name(e, "t_eased");
    ctx->p_cut_point = gs_effect_get_param_by_name(e, "cut_point");
    ctx->p_style_id = gs_effect_get_param_by_name(e, "style_id");
    ctx->p_angle_rad = gs_effect_get_param_by_name(e, "angle_rad");
    ctx->p_layers = gs_effect_get_param_by_name(e, "layers");
    ctx->p_softness = gs_effect_get_param_by_name(e, "softness");
    ctx->p_iris_sides = gs_effect_get_param_by_name(e, "iris_sides");
    ctx->p_col_primary = gs_effect_get_param_by_name(e, "col_primary");
    ctx->p_col_secondary = gs_effect_get_param_by_name(e, "col_secondary");
    ctx->p_col_accent = gs_effect_get_param_by_name(e, "col_accent");
    ctx->p_fx_glitch = gs_effect_get_param_by_name(e, "fx_glitch");
    ctx->p_fx_vhs = gs_effect_get_param_by_name(e, "fx_vhs");
    ctx->p_fx_chromatic = gs_effect_get_param_by_name(e, "fx_chromatic");
    ctx->p_fx_grunge = gs_effect_get_param_by_name(e, "fx_grunge");
    ctx->p_fx_glow = gs_effect_get_param_by_name(e, "fx_glow");
    ctx->p_fx_env = gs_effect_get_param_by_name(e, "fx_env");
    ctx->p_cut_flash = gs_effect_get_param_by_name(e, "cut_flash");
    ctx->p_brand_enabled = gs_effect_get_param_by_name(e, "brand_enabled");
    ctx->p_brand_opacity = gs_effect_get_param_by_name(e, "brand_opacity");
    ctx->p_brand_scale = gs_effect_get_param_by_name(e, "brand_scale");
    ctx->p_brand_offset = gs_effect_get_param_by_name(e, "brand_offset");
    ctx->p_brand_rot = gs_effect_get_param_by_name(e, "brand_rot");
    ctx->p_brand_aspect = gs_effect_get_param_by_name(e, "brand_aspect");
    ctx->p_brand_glow = gs_effect_get_param_by_name(e, "brand_glow");
    ctx->p_viewport_size = gs_effect_get_param_by_name(e, "viewport_size");
}

static void init_graphics(StingerContext *ctx)
{
    obs_enter_graphics();
    if (!ctx->empty_tex) {
        uint8_t zero[4] = {0, 0, 0, 0};
        const uint8_t *data = zero;
        ctx->empty_tex = gs_texture_create(1, 1, GS_RGBA, 1, &data, 0);
    }
    char *effect_path = obs_module_file("effects/stinger_studio.effect");
    if (effect_path) {
        char *err = nullptr;
        ctx->effect = gs_effect_create_from_file(effect_path, &err);
        if (!ctx->effect) {
            blog(LOG_ERROR, "[obs-stinger-studio] Failed to load shader '%s': %s", effect_path,
                 err ? err : "unknown error");
        }
        bfree(err);
        bfree(effect_path);
    } else {
        blog(LOG_ERROR, "[obs-stinger-studio] Shader file effects/stinger_studio.effect not found");
    }
    cache_effect_params(ctx);
    obs_leave_graphics();
}

static void sync_brand_texture_on_gfx(StingerContext *ctx)
{
    QImage upload;
    {
        std::lock_guard<std::mutex> lk(ctx->data_mutex);
        if (!ctx->brand_dirty)
            return;
        upload = ctx->pending_brand;
        ctx->brand_dirty = false;
    }

    if (ctx->brand_tex) {
        gs_texture_destroy(ctx->brand_tex);
        ctx->brand_tex = nullptr;
    }
    if (!upload.isNull() && upload.width() > 0 && upload.height() > 0) {
        QImage rgba = upload.convertToFormat(QImage::Format_RGBA8888);
        const uint8_t *bits = rgba.constBits();
        ctx->brand_tex = gs_texture_create(
            static_cast<uint32_t>(rgba.width()), static_cast<uint32_t>(rgba.height()), GS_RGBA, 1,
            &bits, 0);
        ctx->brand_valid = (ctx->brand_tex != nullptr);
        ctx->brand_aspect = static_cast<float>(rgba.width()) / static_cast<float>(rgba.height());
    } else {
        ctx->brand_valid = false;
        ctx->brand_aspect = 1.0f;
    }
}

static void stinger_update(void *data, obs_data_t *settings)
{
    auto *ctx = static_cast<StingerContext *>(data);
    const char *raw_json = obs_data_get_string(settings, "recipe_json");
    std::string validated;
    if (raw_json && raw_json[0] != '\0') {
        validated = take_rust_string(stinger_validate_recipe_json(raw_json));
    } else {
        validated = take_rust_string(stinger_default_recipe_json());
    }

    QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(validated)).object();
    const QString logo_path = obj.value("logo_path").toString();
    const QString tagline = obj.value("tagline").toString();
    const QString fade_str = obj.value("audio_fade_mode").toString("crossfade");
    const float cp = static_cast<float>(obj.value("cut_point").toDouble(0.5));
    const uint32_t dur_ms =
        static_cast<uint32_t>(std::clamp(obj.value("recommended_duration_ms").toInt(850), 300, 2500));

    int fade_mode = 0;
    if (fade_str == "fade_out_fade_in")
        fade_mode = 1;
    else if (fade_str == "cut_at_peak")
        fade_mode = 2;

    ctx->audio_fade_mode.store(fade_mode, std::memory_order_relaxed);
    ctx->cut_point.store(std::clamp(cp, 0.25f, 0.75f), std::memory_order_relaxed);

    QImage brand = stinger_build_brand_image(logo_path, tagline);
    {
        std::lock_guard<std::mutex> lk(ctx->data_mutex);
        ctx->recipe_json = validated;
        ctx->pending_brand = std::move(brand);
        ctx->brand_dirty = true;
    }

    // Pre-synthesize stereo SFX PCM outside the audio callback.
    uint32_t sr = 48000;
    struct obs_audio_info oai{};
    if (obs_get_audio_info(&oai) && oai.samples_per_sec >= 8000) {
        sr = oai.samples_per_sec;
    }
    size_t frames = 0;
    float *pcm_ptr = stinger_synthesize_sfx_pcm(validated.c_str(), dur_ms, sr, &frames);
    std::vector<float> pcm;
    if (pcm_ptr && frames > 0) {
        pcm.assign(pcm_ptr, pcm_ptr + frames * 2);
        stinger_free_pcm(pcm_ptr, frames * 2);
    }
    {
        std::lock_guard<std::mutex> lk(ctx->sfx_mutex);
        ctx->sfx_pcm = std::move(pcm);
        ctx->sfx_sample_rate = sr;
        ctx->sfx_cursor = 0;
    }
}

static void *stinger_create(obs_data_t *settings, obs_source_t *source)
{
    auto *ctx = new StingerContext();
    ctx->source = source;
    init_graphics(ctx);
    stinger_update(ctx, settings);
    return ctx;
}

static void stinger_destroy(void *data)
{
    auto *ctx = static_cast<StingerContext *>(data);
    obs_enter_graphics();
    if (ctx->brand_tex)
        gs_texture_destroy(ctx->brand_tex);
    if (ctx->empty_tex)
        gs_texture_destroy(ctx->empty_tex);
    if (ctx->effect)
        gs_effect_destroy(ctx->effect);
    obs_leave_graphics();
    delete ctx;
}

static const char *stinger_get_name(void *)
{
    return "Stinger Studio";
}

static void stinger_get_defaults(obs_data_t *settings)
{
    std::string def = take_rust_string(stinger_default_recipe_json());
    obs_data_set_default_string(settings, "recipe_json", def.c_str());
}

static void stinger_callback(void *data, gs_texture_t *a, gs_texture_t *b, float t, uint32_t cx,
                             uint32_t cy)
{
    auto *ctx = static_cast<StingerContext *>(data);
    if (!ctx->effect)
        return;

    sync_brand_texture_on_gfx(ctx);

    std::string json_copy;
    {
        std::lock_guard<std::mutex> lk(ctx->data_mutex);
        json_copy = ctx->recipe_json;
    }

    StingerFrameUniforms uf{};
    if (!stinger_compute_uniforms(json_copy.c_str(), t, &uf))
        return;

    const bool previous = gs_set_linear_srgb(false);
    gs_texture_t *brand = (ctx->brand_valid && ctx->brand_tex) ? ctx->brand_tex : ctx->empty_tex;

    gs_effect_set_texture(ctx->p_tex_a, a);
    gs_effect_set_texture(ctx->p_tex_b, b);
    gs_effect_set_texture(ctx->p_tex_brand, brand);
    gs_effect_set_float(ctx->p_t_raw, uf.t_raw);
    gs_effect_set_float(ctx->p_t_eased, uf.t_eased);
    gs_effect_set_float(ctx->p_cut_point, uf.cut_point);
    gs_effect_set_float(ctx->p_style_id, static_cast<float>(uf.style_id));
    gs_effect_set_float(ctx->p_angle_rad, uf.angle_rad);
    gs_effect_set_float(ctx->p_layers, static_cast<float>(uf.layers));
    gs_effect_set_float(ctx->p_softness, uf.softness);
    gs_effect_set_float(ctx->p_iris_sides, static_cast<float>(uf.iris_sides));

    struct vec4 v_pri{uf.primary_rgba[0], uf.primary_rgba[1], uf.primary_rgba[2],
                      uf.primary_rgba[3]};
    struct vec4 v_sec{uf.secondary_rgba[0], uf.secondary_rgba[1], uf.secondary_rgba[2],
                      uf.secondary_rgba[3]};
    struct vec4 v_acc{uf.accent_rgba[0], uf.accent_rgba[1], uf.accent_rgba[2],
                      uf.accent_rgba[3]};
    gs_effect_set_vec4(ctx->p_col_primary, &v_pri);
    gs_effect_set_vec4(ctx->p_col_secondary, &v_sec);
    gs_effect_set_vec4(ctx->p_col_accent, &v_acc);

    gs_effect_set_float(ctx->p_fx_glitch, uf.fx_glitch);
    gs_effect_set_float(ctx->p_fx_vhs, uf.fx_vhs);
    gs_effect_set_float(ctx->p_fx_chromatic, uf.fx_chromatic);
    gs_effect_set_float(ctx->p_fx_grunge, uf.fx_grunge);
    gs_effect_set_float(ctx->p_fx_glow, uf.fx_glow);
    gs_effect_set_float(ctx->p_fx_env, uf.fx_env);
    gs_effect_set_float(ctx->p_cut_flash, uf.cut_flash);

    gs_effect_set_float(ctx->p_brand_enabled, ctx->brand_valid ? 1.0f : 0.0f);
    gs_effect_set_float(ctx->p_brand_opacity, uf.brand_opacity);
    gs_effect_set_float(ctx->p_brand_scale, uf.brand_scale);
    struct vec2 v_off{uf.brand_offset_x, uf.brand_offset_y};
    gs_effect_set_vec2(ctx->p_brand_offset, &v_off);
    gs_effect_set_float(ctx->p_brand_rot, uf.brand_rotation_rad);
    gs_effect_set_float(ctx->p_brand_aspect, ctx->brand_aspect);
    gs_effect_set_float(ctx->p_brand_glow, uf.brand_glow);

    struct vec2 v_vp{static_cast<float>(cx), static_cast<float>(cy)};
    gs_effect_set_vec2(ctx->p_viewport_size, &v_vp);

    gs_blend_state_push();
    gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);

    while (gs_effect_loop(ctx->effect, "Draw")) {
        gs_draw_sprite(nullptr, 0, cx, cy);
    }

    gs_blend_state_pop();
    gs_set_linear_srgb(previous);
}

static void stinger_video_render(void *data, gs_effect_t *)
{
    auto *ctx = static_cast<StingerContext *>(data);
    obs_transition_video_render(ctx->source, stinger_callback);
}

static bool stinger_audio_render(void *data, uint64_t *ts_out,
                                 struct obs_source_audio_mix *audio, uint32_t mixers,
                                 size_t channels, size_t sample_rate)
{
    auto *ctx = static_cast<StingerContext *>(data);
    const bool ok = obs_transition_audio_render(ctx->source, ts_out, audio, mixers, channels,
                                                sample_rate, mix_a_cb, mix_b_cb);
    if (!ok || !ctx->sfx_playing.load(std::memory_order_relaxed))
        return ok;

    // Non-blocking try_lock on real-time audio thread.
    std::unique_lock<std::mutex> lk(ctx->sfx_mutex, std::try_to_lock);
    if (!lk.owns_lock() || ctx->sfx_pcm.empty())
        return ok;

    const size_t total_frames = ctx->sfx_pcm.size() / 2;
    size_t cur = ctx->sfx_cursor;
    if (cur >= total_frames) {
        ctx->sfx_playing.store(false, std::memory_order_relaxed);
        return ok;
    }

    const size_t copy_frames = std::min(static_cast<size_t>(AUDIO_OUTPUT_FRAMES), total_frames - cur);
    for (size_t m = 0; m < MAX_AUDIO_MIXES; m++) {
        if ((mixers & (1u << m)) == 0)
            continue;
        struct audio_output_data *mix = &audio->output[m];
        for (size_t i = 0; i < copy_frames; i++) {
            const float l = ctx->sfx_pcm[(cur + i) * 2];
            const float r = ctx->sfx_pcm[(cur + i) * 2 + 1];
            if (channels == 1 && mix->data[0]) {
                mix->data[0][i] = std::clamp(mix->data[0][i] + 0.5f * (l + r), -1.0f, 1.0f);
            } else {
                if (mix->data[0])
                    mix->data[0][i] = std::clamp(mix->data[0][i] + l, -1.0f, 1.0f);
                if (channels >= 2 && mix->data[1])
                    mix->data[1][i] = std::clamp(mix->data[1][i] + r, -1.0f, 1.0f);
            }
        }
    }
    ctx->sfx_cursor = cur + copy_frames;
    if (ctx->sfx_cursor >= total_frames) {
        ctx->sfx_playing.store(false, std::memory_order_relaxed);
    }
    return ok;
}

static void stinger_transition_start(void *data)
{
    auto *ctx = static_cast<StingerContext *>(data);
    std::unique_lock<std::mutex> lk(ctx->sfx_mutex, std::try_to_lock);
    if (lk.owns_lock()) {
        ctx->sfx_cursor = 0;
        ctx->sfx_playing.store(!ctx->sfx_pcm.empty(), std::memory_order_relaxed);
    }
}

static void stinger_transition_stop(void *data)
{
    auto *ctx = static_cast<StingerContext *>(data);
    ctx->sfx_playing.store(false, std::memory_order_relaxed);
}

static bool on_open_editor_clicked(obs_properties_t *, obs_property_t *, void *data)
{
    auto *ctx = static_cast<StingerContext *>(data);
    stinger_open_studio_editor(ctx ? ctx->source : nullptr);
    return false;
}

static obs_properties_t *stinger_get_properties(void *data)
{
    obs_properties_t *props = obs_properties_create();
    obs_properties_add_button2(props, "open_studio_editor", "Open Stinger Studio Editor...",
                               on_open_editor_clicked, data);
    obs_properties_add_text(props, "info_label",
                            "Use the Stinger Studio Editor for live preview, 10 styles, Glitch/VHS/Grunge FX, logos, colors, and synthesized SFX.",
                            OBS_TEXT_INFO);
    return props;
}

} // namespace

QImage stinger_build_brand_image(const QString &logo_path, const QString &tagline)
{
    QImage logo;
    if (!logo_path.trimmed().isEmpty()) {
        QImage loaded(logo_path.trimmed());
        if (!loaded.isNull()) {
            logo = loaded.convertToFormat(QImage::Format_RGBA8888);
            if (logo.width() > 420 || logo.height() > 360) {
                logo = logo.scaled(420, 360, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
        }
    }

    const QString tag = tagline.trimmed();
    if (logo.isNull() && tag.isEmpty())
        return QImage();

    QFont font("Segoe UI Variable Display", 34, QFont::Bold);
    font.setLetterSpacing(QFont::PercentageSpacing, 108.0);
    QFontMetrics fm(font);

    const int pad = 28;
    const int gap = (!logo.isNull() && !tag.isEmpty()) ? 16 : 0;
    const int text_w = tag.isEmpty() ? 0 : fm.horizontalAdvance(tag) + 12;
    const int text_h = tag.isEmpty() ? 0 : fm.height() + 8;

    const int canvas_w = std::clamp(std::max(logo.width(), text_w) + pad * 2, 64, 720);
    const int canvas_h = std::clamp(logo.height() + gap + text_h + pad * 2, 64, 512);

    QImage out(canvas_w, canvas_h, QImage::Format_RGBA8888);
    out.fill(Qt::transparent);

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    int y = (canvas_h - (logo.height() + gap + text_h)) / 2;
    if (!logo.isNull()) {
        int lx = (canvas_w - logo.width()) / 2;
        p.drawImage(lx, y, logo);
        y += logo.height() + gap;
    }
    if (!tag.isEmpty()) {
        QRect text_rect(0, y, canvas_w, text_h);
        p.setFont(font);
        // Subtle drop shadow
        p.setPen(QColor(0, 0, 0, 175));
        p.drawText(text_rect.translated(0, 3), Qt::AlignCenter, tag);
        // Crisp ivory text
        p.setPen(QColor(0xEC, 0xED, 0xEF, 255));
        p.drawText(text_rect, Qt::AlignCenter, tag);
    }
    p.end();
    return out;
}

std::string stinger_get_source_recipe_json(obs_source_t *transition)
{
    if (!transition)
        return take_rust_string(stinger_default_recipe_json());
    obs_data_t *settings = obs_source_get_settings(transition);
    const char *raw = settings ? obs_data_get_string(settings, "recipe_json") : nullptr;
    std::string out = (raw && raw[0] != '\0')
                          ? take_rust_string(stinger_validate_recipe_json(raw))
                          : take_rust_string(stinger_default_recipe_json());
    if (settings)
        obs_data_release(settings);
    return out;
}

void stinger_apply_recipe_to_source(obs_source_t *transition, const std::string &recipe_json)
{
    if (!transition)
        return;
    std::string validated = take_rust_string(stinger_validate_recipe_json(recipe_json.c_str()));
    obs_data_t *settings = obs_source_get_settings(transition);
    if (!settings)
        settings = obs_data_create();
    obs_data_set_string(settings, "recipe_json", validated.c_str());
    obs_source_update(transition, settings);
    obs_data_release(settings);
}

void stinger_register_transition()
{
    static struct obs_source_info info{};
    info.id = STINGER_SOURCE_ID;
    info.type = OBS_SOURCE_TYPE_TRANSITION;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_AUDIO;
    info.get_name = stinger_get_name;
    info.create = stinger_create;
    info.destroy = stinger_destroy;
    info.get_defaults = stinger_get_defaults;
    info.get_properties = stinger_get_properties;
    info.update = stinger_update;
    info.video_render = stinger_video_render;
    info.audio_render = stinger_audio_render;
    info.transition_start = stinger_transition_start;
    info.transition_stop = stinger_transition_stop;
    obs_register_source(&info);
}
