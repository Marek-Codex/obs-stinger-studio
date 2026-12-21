#include "StingerPreview.h"

#include <graphics/vec4.h>

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace {

gs_texture_t *upload(const QImage &image)
{
    if (image.isNull())
        return nullptr;
    const QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
    const uint8_t *bits = rgba.constBits();
    return gs_texture_create(static_cast<uint32_t>(rgba.width()), static_cast<uint32_t>(rgba.height()),
                             GS_RGBA, 1, &bits, 0);
}

void destroy(gs_texture_t *&tex)
{
    if (tex)
        gs_texture_destroy(tex);
    tex = nullptr;
}

gs_stagesurf_t *ensure_stage(gs_stagesurf_t *&s, uint32_t cx, uint32_t cy)
{
    if (s && (gs_stagesurface_get_width(s) != cx || gs_stagesurface_get_height(s) != cy)) {
        gs_stagesurface_destroy(s);
        s = nullptr;
    }
    if (!s)
        s = gs_stagesurface_create(cx, cy, GS_RGBA);
    return s;
}

} // namespace

// Scene A: a "starting soon" card at dusk. Scene B: a daylight racing game with a HUD.
// Deliberately opposite palettes so the swap is easy to read in the preview.
QImage stinger_sample_scene(bool second, int cx, int cy)
{
    QImage img(cx, cy, QImage::Format_RGBA8888);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(cx / 1280.0, cy / 720.0);
    p.setPen(Qt::NoPen);

    auto ridge = [&p](double base, double amp, double freq, double phase, const QColor &c) {
        QPainterPath path;
        path.moveTo(0, 720);
        for (int x = 0; x <= 1280; x += 16) {
            const double t = x * freq + phase;
            path.lineTo(x, base - amp * (0.6 * std::sin(t) + 0.3 * std::sin(t * 2.3 + 1.0) + 0.14 * std::sin(t * 5.1)));
        }
        path.lineTo(1280, 720);
        path.closeSubpath();
        p.fillPath(path, c);
    };

    if (!second) {
        QLinearGradient sky(0, 0, 0, 560);
        sky.setColorAt(0.0, QColor("#1B1440"));
        sky.setColorAt(0.45, QColor("#6B2C72"));
        sky.setColorAt(0.80, QColor("#E8705F"));
        sky.setColorAt(1.0, QColor("#FFC58A"));
        p.fillRect(0, 0, 1280, 720, sky);
        QRadialGradient sun(860, 430, 330);
        sun.setColorAt(0.0, QColor(255, 236, 190, 255));
        sun.setColorAt(0.22, QColor(255, 214, 150, 235));
        sun.setColorAt(0.24, QColor(255, 190, 130, 110));
        sun.setColorAt(1.0, QColor(255, 150, 110, 0));
        p.fillRect(0, 0, 1280, 720, sun);
        ridge(500, 70, 0.0060, 0.4, QColor("#8A3F72"));
        ridge(560, 60, 0.0085, 2.0, QColor("#57275F"));
        ridge(630, 48, 0.0110, 4.2, QColor("#2C1742"));
        p.setBrush(QColor(12, 8, 26, 165));
        p.drawRoundedRect(QRectF(80, 90, 520, 190), 18, 18);
        p.setPen(QColor("#FFF3E6"));
        p.setFont(QFont("Segoe UI", 40, QFont::Bold));
        p.drawText(QRectF(112, 108, 470, 80), Qt::AlignLeft | Qt::AlignVCenter, "Starting soon");
        p.setPen(QColor("#FFC9A8"));
        p.setFont(QFont("Segoe UI", 19));
        p.drawText(QRectF(114, 190, 470, 50), Qt::AlignLeft | Qt::AlignVCenter, "Scene A");
        return img;
    }

    QLinearGradient sky(0, 0, 0, 360);
    sky.setColorAt(0.0, QColor("#2D8FE0"));
    sky.setColorAt(1.0, QColor("#CDEBF7"));
    p.fillRect(0, 0, 1280, 720, sky);
    ridge(360, 55, 0.0070, 1.2, QColor("#8FB9C9"));
    ridge(400, 38, 0.0120, 3.0, QColor("#5E9A6E"));
    p.fillRect(0, 400, 1280, 320, QColor("#4C8A4E"));
    QPainterPath road;
    road.moveTo(590, 392);
    road.lineTo(690, 392);
    road.lineTo(1230, 720);
    road.lineTo(50, 720);
    road.closeSubpath();
    p.fillPath(road, QColor("#3B4048"));
    for (int i = 0; i < 6; i++) {
        const double a = std::pow(i / 6.0, 1.9), b = std::pow((i + 0.5) / 6.0, 1.9);
        const double y0 = 392 + 328 * a, y1 = 392 + 328 * b;
        QPainterPath dash;
        dash.moveTo(640 - 2 - 13 * a, y0);
        dash.lineTo(640 + 2 + 13 * a, y0);
        dash.lineTo(640 + 2 + 13 * b, y1);
        dash.lineTo(640 - 2 - 13 * b, y1);
        dash.closeSubpath();
        p.fillPath(dash, QColor("#F2F2EA"));
    }
    p.setBrush(QColor("#14161A"));
    p.drawRoundedRect(QRectF(520, 610, 60, 60), 10, 10);
    p.drawRoundedRect(QRectF(700, 610, 60, 60), 10, 10);
    p.setBrush(QColor("#D8322C"));
    p.drawRoundedRect(QRectF(510, 540, 260, 104), 26, 26);
    p.setBrush(QColor("#1E2733"));
    p.drawRoundedRect(QRectF(552, 500, 176, 74), 22, 22);
    p.setBrush(QColor("#FFD9A0"));
    p.drawRoundedRect(QRectF(526, 578, 50, 18), 8, 8);
    p.drawRoundedRect(QRectF(704, 578, 50, 18), 8, 8);
    p.setBrush(QColor(8, 14, 22, 170));
    p.drawRoundedRect(QRectF(40, 36, 250, 104), 14, 14);
    p.drawRoundedRect(QRectF(1010, 36, 230, 104), 14, 14);
    p.setPen(Qt::white);
    p.setFont(QFont("Segoe UI", 26, QFont::Bold));
    p.drawText(QRectF(62, 46, 220, 46), Qt::AlignLeft | Qt::AlignVCenter, "Lap 2 of 3");
    p.drawText(QRectF(1010, 46, 208, 46), Qt::AlignRight | Qt::AlignVCenter, "1st");
    p.setPen(QColor("#BFE3F5"));
    p.setFont(QFont("Segoe UI", 15));
    p.drawText(QRectF(62, 92, 220, 34), Qt::AlignLeft | Qt::AlignVCenter, "Scene B");
    p.drawText(QRectF(1010, 92, 208, 34), Qt::AlignRight | Qt::AlignVCenter, "214 km/h");
    return img;
}

StingerPreviewEngine::StingerPreviewEngine(const std::string &effect_path)
{
    const QImage a = stinger_sample_scene(false, 1280, 720);
    const QImage b = stinger_sample_scene(true, 1280, 720);
    obs_enter_graphics();
    m_renderer.load(effect_path.empty() ? nullptr : effect_path.c_str());
    m_sample_a = upload(a);
    m_sample_b = upload(b);
    obs_leave_graphics();
}

StingerPreviewEngine::~StingerPreviewEngine()
{
    set_sources(nullptr, nullptr);
    obs_enter_graphics();
    m_renderer.release();
    destroy(m_sample_a);
    destroy(m_sample_b);
    destroy(m_brand);
    gs_texrender_destroy(m_target);
    gs_texrender_destroy(m_live_a);
    gs_texrender_destroy(m_live_b);
    for (auto *s : {m_exact, m_ring[0], m_ring[1]}) {
        if (s)
            gs_stagesurface_destroy(s);
    }
    obs_leave_graphics();
}

void StingerPreviewEngine::set_brand(const QImage &image)
{
    obs_enter_graphics();
    destroy(m_brand);
    m_brand = upload(image);
    obs_leave_graphics();
    m_brand_aspect = image.isNull() ? 1.0f : static_cast<float>(image.width()) / image.height();
}

void StingerPreviewEngine::set_source(obs_source_t *&slot, obs_source_t *src)
{
    // "Showing" keeps capture sources running even when the scene is not on program.
    obs_source_t *next = src ? obs_source_get_ref(src) : nullptr;
    if (next)
        obs_source_inc_showing(next);
    if (slot) {
        obs_source_dec_showing(slot);
        obs_source_release(slot);
    }
    slot = next;
}

void StingerPreviewEngine::set_sources(obs_source_t *a, obs_source_t *b)
{
    set_source(m_src_a, a);
    set_source(m_src_b, b);
}

gs_texture_t *StingerPreviewEngine::source_texture(obs_source_t *src, gs_texrender_t *&target,
                                                   gs_texture_t *fallback, uint32_t cx, uint32_t cy)
{
    const uint32_t sw = src ? obs_source_get_width(src) : 0;
    const uint32_t sh = src ? obs_source_get_height(src) : 0;
    if (!sw || !sh)
        return fallback;
    if (!target)
        target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    gs_texrender_reset(target);
    if (!gs_texrender_begin(target, cx, cy))
        return fallback;
    vec4 black;
    vec4_set(&black, 0.0f, 0.0f, 0.0f, 1.0f);
    gs_clear(GS_CLEAR_COLOR, &black, 0.0f, 0);
    gs_ortho(0.0f, static_cast<float>(sw), 0.0f, static_cast<float>(sh), -100.0f, 100.0f);
    obs_source_video_render(src);
    gs_texrender_end(target);
    return gs_texrender_get_texture(target);
}

bool StingerPreviewEngine::draw(const std::string &recipe, float t, uint32_t duration_ms, uint32_t cx,
                                uint32_t cy, bool with_brand, bool with_sources)
{
    StingerFrameInput in;
    in.recipe_json = recipe.c_str();
    in.t = t;
    in.duration_ms = duration_ms;
    in.scene_a = source_texture(with_sources ? m_src_a : nullptr, m_live_a, m_sample_a, cx, cy);
    in.scene_b = source_texture(with_sources ? m_src_b : nullptr, m_live_b, m_sample_b, cx, cy);
    in.brand = with_brand ? m_brand : nullptr;
    in.brand_aspect = m_brand_aspect;
    in.cx = cx;
    in.cy = cy;

    if (!m_target)
        m_target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
    gs_texrender_reset(m_target);
    if (!gs_texrender_begin(m_target, cx, cy))
        return false;
    gs_ortho(0.0f, static_cast<float>(cx), 0.0f, static_cast<float>(cy), -100.0f, 100.0f);
    const bool ok = m_renderer.render(in);
    gs_texrender_end(m_target);
    return ok;
}

QImage StingerPreviewEngine::read(gs_stagesurf_t *surface) const
{
    uint8_t *data = nullptr;
    uint32_t linesize = 0;
    if (!surface || !gs_stagesurface_map(surface, &data, &linesize))
        return QImage();
    const QImage view(data, static_cast<int>(gs_stagesurface_get_width(surface)),
                      static_cast<int>(gs_stagesurface_get_height(surface)), static_cast<int>(linesize),
                      QImage::Format_RGBX8888);
    QImage out = view.copy();
    gs_stagesurface_unmap(surface);
    return out;
}

QImage StingerPreviewEngine::render(const std::string &recipe, float t, uint32_t duration_ms, uint32_t cx,
                                    uint32_t cy, bool with_brand, bool with_sources)
{
    QImage out;
    obs_enter_graphics();
    if (draw(recipe, t, duration_ms, cx, cy, with_brand, with_sources) && ensure_stage(m_exact, cx, cy)) {
        gs_stage_texture(m_exact, gs_texrender_get_texture(m_target));
        out = read(m_exact);
    }
    m_ring_filled = 0;
    obs_leave_graphics();
    return out;
}

QImage StingerPreviewEngine::render_queued(const std::string &recipe, float t, uint32_t duration_ms,
                                           uint32_t cx, uint32_t cy)
{
    QImage out;
    obs_enter_graphics();
    gs_stagesurf_t *previous = m_ring[m_ring_pos];
    if (m_ring_filled > 0 && previous && gs_stagesurface_get_width(previous) == cx &&
        gs_stagesurface_get_height(previous) == cy)
        out = read(previous);
    if (draw(recipe, t, duration_ms, cx, cy, true, true)) {
        m_ring_pos ^= 1;
        if (ensure_stage(m_ring[m_ring_pos], cx, cy)) {
            gs_stage_texture(m_ring[m_ring_pos], gs_texrender_get_texture(m_target));
            m_ring_filled = 1;
        }
    }
    obs_leave_graphics();
    return out;
}
