#include "StingerTransition.h"
#include "StingerRenderer.h"
#include "stinger_ffi.h"

#include <graphics/graphics.h>
#include <obs-frontend-api.h>
#include <util/platform.h>

#include <QApplication>
#include <QColor>
#include <QDialog>
#include <QFont>
#include <QFontMetrics>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPainter>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int kLogoW = 1100, kLogoH = 860, kMaxW = 1800, kPad = 48, kGap = 40;

struct AsyncBuildJob {
    uint64_t gen = 0;
    std::string validated_json;
    StingerBrandSpec spec;
    uint32_t dur_ms = 1400;
    uint32_t sr = 48000;
};

struct StingerContext {
    obs_source_t *source = nullptr;
    std::string effect_path;
    StingerRenderer renderer;
    gs_texture_t *brand_tex = nullptr;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);

    std::atomic<int> wanted_style_id{-1};

    std::mutex data_mutex;
    std::string recipe_json;
    uint64_t brand_gen = 0;
    QImage pending_brand;
    bool brand_dirty = false;
    bool brand_valid = false;
    float brand_aspect = 1.0f;

    std::atomic<int> audio_fade_mode{0};
    std::atomic<float> cut_point{0.5f};
    std::atomic<uint32_t> duration_ms{1400};

    std::mutex sfx_mutex;
    std::vector<float> sfx_pcm;
    uint32_t sfx_sample_rate = 48000;
    size_t sfx_cursor = 0;
    std::atomic<bool> sfx_playing{false};

    std::mutex worker_mutex;
    std::condition_variable worker_cv;
    std::optional<AsyncBuildJob> pending_job;
    uint64_t latest_gen = 0;
    bool worker_stop = false;
    std::thread worker_thread;
};

// Thread-safe: pure QImage file decode + smooth scaling (no QFont / QFontDatabase).
static QImage load_and_scale_logo(const QString &logo_path)
{
    QImage logo;
    if (!logo_path.trimmed().isEmpty()) {
        logo.load(logo_path.trimmed());
        if (!logo.isNull()) {
            // Small artwork is scaled up too, so the tagline keeps the same proportion to it.
            logo = logo.convertToFormat(QImage::Format_ARGB32_Premultiplied)
                       .scaled(kLogoW, kLogoH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
    }
    return logo;
}

// Thread-safe: pads a pre-scaled logo without touching QFont.
static QImage pad_logo_only_rgba(const QImage &scaled_logo)
{
    if (scaled_logo.isNull())
        return QImage();
    QImage out(scaled_logo.width() + kPad * 2, scaled_logo.height() + kPad * 2,
               QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawImage(kPad, kPad, scaled_logo);
    p.end();
    return out.convertToFormat(QImage::Format_RGBA8888);
}

// Must run on the Qt GUI thread whenever spec.tagline is non-empty.
static QImage compose_brand_with_scaled_logo(const QImage &logo, const StingerBrandSpec &spec)
{
    const QString tag = spec.tagline.trimmed();
    if (tag.isEmpty())
        return pad_logo_only_rgba(logo);

    const ResolvedBrandFont rf = stinger_resolve_brand_font(spec);
    QFont font(rf.family);
    font.setPixelSize(logo.isNull() ? 220 : 128);
    // Single-weight downloaded TTF/OTF files already carry their real stroke weight; avoid faux-bold smudge.
    if (!rf.loaded_from_file)
        font.setWeight(rf.family == "Segoe UI Variable Display" ? QFont::Black : QFont::Bold);
    font.setLetterSpacing(QFont::PercentageSpacing, std::clamp(spec.tagline_spacing, 90.0, 145.0));

    auto measure_w = [&tag](const QFont &f) {
        const QFontMetrics fm(f);
        return std::max(fm.horizontalAdvance(tag), fm.boundingRect(tag).width()) + 48;
    };
    int text_w = measure_w(font);
    if (text_w > kMaxW - kPad * 2) {
        font.setPixelSize(std::max(24, font.pixelSize() * (kMaxW - kPad * 2) / text_w));
        text_w = measure_w(font);
    }
    const int text_h = QFontMetrics(font).height() + 24;
    const int gap = !logo.isNull() ? kGap : 0;

    QImage out(std::max(logo.width(), text_w) + kPad * 2, logo.height() + gap + text_h + kPad * 2,
               QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    if (!logo.isNull())
        p.drawImage((out.width() - logo.width()) / 2, kPad, logo);

    const QRect r(0, kPad + logo.height() + gap, out.width(), text_h);
    p.setFont(font);
    const QString style = spec.tagline_style.trimmed().toLower();
    if (style == "solid_white") {
        p.setPen(QColor("#FFFFFF"));
    } else if (style == "accent") {
        p.setPen(QColor(spec.accent_color.isEmpty() ? "#3CA0FF" : spec.accent_color));
    } else if (style == "accent_gradient") {
        const QColor ac(spec.accent_color.isEmpty() ? "#3CA0FF" : spec.accent_color);
        QLinearGradient grad(0, r.top() + text_h * 0.15, 0, r.bottom() - text_h * 0.15);
        grad.setColorAt(0.0, QColor("#FFFFFF"));
        grad.setColorAt(0.45, ac.lighter(135));
        grad.setColorAt(1.0, ac);
        p.setPen(QPen(QBrush(grad), 1));
    } else if (style == "custom") {
        p.setPen(QColor(spec.tagline_color.isEmpty() ? "#FFFFFF" : spec.tagline_color));
    } else {
        QLinearGradient face(0, r.top() + text_h * 0.2, 0, r.bottom() - text_h * 0.15);
        face.setColorAt(0.0, QColor("#FFFFFF"));
        face.setColorAt(0.52, QColor("#E3E7EE"));
        face.setColorAt(0.54, QColor("#BFC6D2"));
        face.setColorAt(1.0, QColor("#F1F3F7"));
        p.setPen(QPen(QBrush(face), 1));
    }
    p.drawText(r, Qt::AlignCenter, tag);
    p.end();
    return out.convertToFormat(QImage::Format_RGBA8888);
}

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

static void worker_loop(StingerContext *ctx)
{
    for (;;) {
        AsyncBuildJob job;
        {
            std::unique_lock<std::mutex> lk(ctx->worker_mutex);
            ctx->worker_cv.wait(lk, [ctx] { return ctx->worker_stop || ctx->pending_job.has_value(); });
            if (ctx->worker_stop)
                return;
            job = std::move(*ctx->pending_job);
            ctx->pending_job.reset();
        }

        // 1) Synthesize stereo SFX PCM off the UI thread.
        size_t frames = 0;
        float *pcm_ptr =
            stinger_synthesize_sfx_pcm(job.validated_json.c_str(), job.dur_ms, job.sr, &frames);
        std::vector<float> pcm;
        if (pcm_ptr && frames > 0) {
            pcm.assign(pcm_ptr, pcm_ptr + frames * 2);
            stinger_free_pcm(pcm_ptr, frames * 2);
        }
        {
            std::lock_guard<std::mutex> wlk(ctx->worker_mutex);
            if (ctx->worker_stop)
                return;
            if (job.gen == ctx->latest_gen) {
                std::lock_guard<std::mutex> slk(ctx->sfx_mutex);
                ctx->sfx_pcm = std::move(pcm);
                ctx->sfx_sample_rate = job.sr;
                ctx->sfx_cursor = 0;
            }
        }

        // 2) Decode & smooth-scale logo artwork off the UI thread (handles slow network drives like Y:/).
        QImage scaled_logo = load_and_scale_logo(job.spec.logo_path);
        {
            std::lock_guard<std::mutex> wlk(ctx->worker_mutex);
            if (ctx->worker_stop)
                return;
            if (job.gen != ctx->latest_gen)
                continue;
        }

        if (job.spec.tagline.trimmed().isEmpty()) {
            QImage brand = pad_logo_only_rgba(scaled_logo);
            std::lock_guard<std::mutex> dlk(ctx->data_mutex);
            if (job.gen >= ctx->brand_gen) {
                ctx->brand_gen = job.gen;
                ctx->pending_brand = std::move(brand);
                ctx->brand_dirty = true;
            }
        } else if (qApp) {
            std::weak_ptr<std::atomic<bool>> weak_alive = ctx->alive;
            QMetaObject::invokeMethod(
                qApp,
                [ctx, weak_alive, gen = job.gen, scaled_logo = std::move(scaled_logo),
                 spec = std::move(job.spec)]() {
                    auto alive = weak_alive.lock();
                    if (!alive || !alive->load(std::memory_order_acquire))
                        return;
                    QImage brand = compose_brand_with_scaled_logo(scaled_logo, spec);
                    {
                        std::lock_guard<std::mutex> dlk(ctx->data_mutex);
                        if (gen >= ctx->brand_gen) {
                            ctx->brand_gen = gen;
                            ctx->pending_brand = std::move(brand);
                            ctx->brand_dirty = true;
                        }
                    }
                    // If a recipe references an uncached Google Font, fetch it asynchronously and hot-swap once ready.
                    if (spec.font_source == "google" && !spec.font_family.trimmed().isEmpty() &&
                        !stinger_is_google_font_cached(spec.font_family)) {
                        stinger_ensure_google_font_async(
                            spec.font_family, 700, qApp,
                            [ctx, weak_alive, gen, scaled_logo, spec](QString, QString cached_path,
                                                                      QString err) {
                                auto alive2 = weak_alive.lock();
                                if (!alive2 || !alive2->load(std::memory_order_acquire) ||
                                    !err.isEmpty())
                                    return;
                                StingerBrandSpec updated = spec;
                                updated.font_path = cached_path;
                                QImage fresh = compose_brand_with_scaled_logo(scaled_logo, updated);
                                std::lock_guard<std::mutex> dlk(ctx->data_mutex);
                                if (gen >= ctx->brand_gen) {
                                    ctx->brand_gen = gen;
                                    ctx->pending_brand = std::move(fresh);
                                    ctx->brand_dirty = true;
                                }
                            });
                    }
                },
                Qt::QueuedConnection);
        }
    }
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
    std::string validated = (raw_json && raw_json[0] != '\0')
                                ? take_rust_string(stinger_validate_recipe_json(raw_json))
                                : take_rust_string(stinger_default_recipe_json());

    QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(validated)).object();
    const StingerBrandSpec spec = stinger_brand_spec_from_json(obj);
    const QString fade_str = obj.value("audio_fade_mode").toString("crossfade");
    const float cp = static_cast<float>(obj.value("cut_point").toDouble(0.5));
    const uint32_t dur_ms = static_cast<uint32_t>(
        std::clamp(obj.value("recommended_duration_ms").toInt(1400), 300, 3000));

    int fade_mode = 0;
    if (fade_str == "fade_out_fade_in")
        fade_mode = 1;
    else if (fade_str == "cut_at_peak")
        fade_mode = 2;

    ctx->audio_fade_mode.store(fade_mode, std::memory_order_relaxed);
    ctx->cut_point.store(std::clamp(cp, 0.25f, 0.75f), std::memory_order_relaxed);
    ctx->duration_ms.store(dur_ms, std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lk(ctx->data_mutex);
        ctx->recipe_json = validated;
    }

    // Schedule single-style shader prep lazily so startup never blocks on D3D11 compilation.
    StingerFrameUniforms uf{};
    if (stinger_compute_uniforms(validated.c_str(), 0.0f, dur_ms, &uf) &&
        uf.style_id < StingerRenderer::kStyles) {
        ctx->wanted_style_id.store(static_cast<int>(uf.style_id), std::memory_order_release);
        if (qApp) {
            std::weak_ptr<std::atomic<bool>> weak_alive = ctx->alive;
            const int delay_ms = stinger_is_frontend_loaded() ? 80 : 1500;
            QTimer::singleShot(delay_ms, qApp, [ctx, weak_alive]() {
                auto alive = weak_alive.lock();
                if (!alive || !alive->load(std::memory_order_acquire))
                    return;
                const int sid = ctx->wanted_style_id.load(std::memory_order_acquire);
                if (sid < 0)
                    return;
                obs_enter_graphics();
                if (!ctx->renderer.ready() && !ctx->effect_path.empty())
                    ctx->renderer.load(ctx->effect_path.c_str());
                ctx->renderer.prepare(static_cast<uint32_t>(sid));
                obs_leave_graphics();
            });
        }
    }

    uint32_t sr = 48000;
    struct obs_audio_info oai{};
    if (obs_get_audio_info(&oai) && oai.samples_per_sec >= 8000) {
        sr = oai.samples_per_sec;
    }

    {
        std::lock_guard<std::mutex> wlk(ctx->worker_mutex);
        const uint64_t gen = ++ctx->latest_gen;
        ctx->pending_job = AsyncBuildJob{gen, validated, spec, dur_ms, sr};
    }
    ctx->worker_cv.notify_one();
}

static void *stinger_create(obs_data_t *settings, obs_source_t *source)
{
    auto *ctx = new StingerContext();
    ctx->source = source;
    ctx->effect_path = stinger_effect_path();
    ctx->worker_thread = std::thread(worker_loop, ctx);
    stinger_update(ctx, settings);
    return ctx;
}

static void stinger_destroy(void *data)
{
    auto *ctx = static_cast<StingerContext *>(data);
    ctx->alive->store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> wlk(ctx->worker_mutex);
        ctx->worker_stop = true;
        ctx->pending_job.reset();
    }
    ctx->worker_cv.notify_all();
    if (ctx->worker_thread.joinable())
        ctx->worker_thread.join();

    obs_enter_graphics();
    if (ctx->brand_tex)
        gs_texture_destroy(ctx->brand_tex);
    ctx->renderer.release();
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

// If the stinger cannot be drawn, viewers get a clean cut at the cut point, never a black screen.
static void draw_plain_cut(gs_texture_t *a, gs_texture_t *b, float t, float cut, uint32_t cx, uint32_t cy)
{
    gs_texture_t *scene = t < cut ? a : b;
    if (!scene)
        return;
    gs_effect_t *effect = obs_get_base_effect(OBS_EFFECT_DEFAULT);
    gs_effect_set_texture(gs_effect_get_param_by_name(effect, "image"), scene);
    while (gs_effect_loop(effect, "Draw"))
        gs_draw_sprite(scene, 0, cx, cy);
}

static void stinger_callback(void *data, gs_texture_t *a, gs_texture_t *b, float t, uint32_t cx,
                             uint32_t cy)
{
    auto *ctx = static_cast<StingerContext *>(data);
    if (!ctx->renderer.ready() && !ctx->effect_path.empty())
        ctx->renderer.load(ctx->effect_path.c_str());
    sync_brand_texture_on_gfx(ctx);

    std::string recipe;
    {
        std::lock_guard<std::mutex> lk(ctx->data_mutex);
        recipe = ctx->recipe_json;
    }

    StingerFrameInput in;
    in.recipe_json = recipe.c_str();
    in.t = t;
    in.duration_ms = ctx->duration_ms.load(std::memory_order_relaxed);
    in.scene_a = a;
    in.scene_b = b;
    in.brand = ctx->brand_valid ? ctx->brand_tex : nullptr;
    in.brand_aspect = ctx->brand_aspect;
    in.cx = cx;
    in.cy = cy;
    if (!ctx->renderer.render(in))
        draw_plain_cut(a, b, t, ctx->cut_point.load(std::memory_order_relaxed), cx, cy);
}

static void stinger_video_render(void *data, gs_effect_t *)
{
    auto *ctx = static_cast<StingerContext *>(data);
    obs_transition_video_render(ctx->source, stinger_callback);
}

static enum gs_color_space stinger_video_get_color_space(void *data, size_t, const enum gs_color_space *)
{
    auto *ctx = static_cast<StingerContext *>(data);
    return obs_transition_video_get_color_space(ctx->source);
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
    obs_source_t *src = (ctx && ctx->source) ? obs_source_get_ref(ctx->source) : nullptr;
    if (!qApp) {
        stinger_open_studio_editor(src);
        if (src)
            obs_source_release(src);
        return false;
    }
    QTimer::singleShot(0, qApp, [src]() {
        stinger_accept_open_properties_dialogs(src);
        stinger_open_studio_editor(src);
        if (src)
            obs_source_release(src);
    });
    return false;
}

static obs_properties_t *stinger_get_properties(void *data)
{
    obs_properties_t *props = obs_properties_create();
    obs_properties_add_button2(props, "open_studio_editor", "Open Stinger Studio Editor...",
                               on_open_editor_clicked, data);
    obs_properties_add_text(props, "info_label",
                            "Create custom 3-phase stingers (up to 3000 ms with 0–1000 ms logo hold), "
                            "14 styles, 10 stackable effects, animated logos and synthesized sound.",
                            OBS_TEXT_INFO);
    return props;
}

} // namespace

StingerBrandSpec stinger_brand_spec_from_json(const QJsonObject &obj)
{
    StingerBrandSpec s;
    s.logo_path = obj.value("logo_path").toString();
    s.tagline = obj.value("tagline").toString();
    s.font_family = obj.value("tagline_font").toString();
    s.font_source = obj.value("tagline_font_source").toString("system");
    s.font_path = obj.value("tagline_font_path").toString();
    s.tagline_style = obj.value("tagline_style").toString("chrome");
    s.tagline_color = obj.value("tagline_color").toString("#FFFFFF");
    s.accent_color = obj.value("accent_color").toString("#3CA0FF");
    s.tagline_spacing = std::clamp(obj.value("tagline_spacing").toDouble(104.0), 90.0, 145.0);
    return s;
}

QImage stinger_build_brand_image(const StingerBrandSpec &spec)
{
    const QImage logo = load_and_scale_logo(spec.logo_path);
    if (logo.isNull() && spec.tagline.trimmed().isEmpty())
        return QImage();
    return compose_brand_with_scaled_logo(logo, spec);
}

QImage stinger_build_brand_image(const QString &logo_path, const QString &tagline)
{
    StingerBrandSpec spec;
    spec.logo_path = logo_path;
    spec.tagline = tagline;
    return stinger_build_brand_image(spec);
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

void stinger_accept_open_properties_dialogs(obs_source_t *transition)
{
    if (!qApp)
        return;
    const QString name =
        transition ? QString::fromUtf8(obs_source_get_name(transition) ? obs_source_get_name(transition) : "")
                   : QString();
    for (QWidget *w : QApplication::topLevelWidgets()) {
        auto *dlg = qobject_cast<QDialog *>(w);
        if (!dlg || !dlg->isVisible())
            continue;
        const char *cls = dlg->metaObject()->className();
        if (!cls || std::strcmp(cls, "StingerStudioDialog") == 0)
            continue;
        if (std::strstr(cls, "Properties") == nullptr)
            continue;
        const QString title = dlg->windowTitle();
        if ((!name.isEmpty() && title.contains(name)) || title.contains("Stinger Studio"))
            dlg->accept();
    }
}

void stinger_apply_recipe_to_source(obs_source_t *transition, const std::string &recipe_json)
{
    if (!transition)
        return;
    std::string validated = take_rust_string(stinger_validate_recipe_json(recipe_json.c_str()));
    obs_data_t *patch = obs_data_create();
    obs_data_set_string(patch, "recipe_json", validated.c_str());
    obs_source_update(transition, patch);
    obs_data_release(patch);

    const QJsonObject obj = QJsonDocument::fromJson(QByteArray::fromStdString(validated)).object();
    const QByteArray style = obj.value("style").toString().toUtf8();
    const uint32_t dur_ms = static_cast<uint32_t>(
        std::clamp(obj.value("recommended_duration_ms").toInt(1400), 300, 3000));
    const char *name = obs_source_get_name(transition);
    blog(LOG_INFO, "[obs-stinger-studio] Applied '%s' (%u ms) to transition '%s'", style.constData(),
         dur_ms, name ? name : "");
}

void stinger_register_transition()
{
    // CRITICAL: libobs automatically sets OBS_SOURCE_COMPOSITE on OBS_SOURCE_TYPE_TRANSITION
    // and rejects OBS_SOURCE_AUDIO ("Composite sources cannot be audio sources").
    // Do NOT pass OBS_SOURCE_AUDIO here; audio_render still runs automatically for transitions!
    static struct obs_source_info info{};
    info.id = STINGER_SOURCE_ID;
    info.type = OBS_SOURCE_TYPE_TRANSITION;
    info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW;
    info.get_name = stinger_get_name;
    info.create = stinger_create;
    info.destroy = stinger_destroy;
    info.get_defaults = stinger_get_defaults;
    info.get_properties = stinger_get_properties;
    info.update = stinger_update;
    info.video_render = stinger_video_render;
    info.video_get_color_space = stinger_video_get_color_space;
    info.audio_render = stinger_audio_render;
    info.transition_start = stinger_transition_start;
    info.transition_stop = stinger_transition_stop;
    obs_register_source(&info);
}
