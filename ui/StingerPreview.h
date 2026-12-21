#pragma once

#include "StingerRenderer.h"

#include <obs.h>

#include <QImage>
#include <string>

// Offscreen player: runs the real transition renderer and reads frames back as QImages.
class StingerPreviewEngine {
public:
    explicit StingerPreviewEngine(const std::string &effect_path);
    ~StingerPreviewEngine();
    StingerPreviewEngine(const StingerPreviewEngine &) = delete;
    StingerPreviewEngine &operator=(const StingerPreviewEngine &) = delete;

    bool ready() const { return m_renderer.ready(); }
    void set_brand(const QImage &image);
    // Live OBS scenes to transition between; null falls back to the bundled sample art.
    void set_sources(obs_source_t *a, obs_source_t *b);

    // Blocking: returns exactly the requested frame.
    QImage render(const std::string &recipe, float t, uint32_t duration_ms, uint32_t cx, uint32_t cy,
                  bool with_brand = true, bool with_sources = true);
    // Non-blocking playback: queues this frame and returns the previous one, so the GPU is never
    // stalled while OBS may be live. Null on the first call after a size change.
    QImage render_queued(const std::string &recipe, float t, uint32_t duration_ms, uint32_t cx, uint32_t cy);

    // Draws without reading back (timing).
    bool draw(const std::string &recipe, float t, uint32_t duration_ms, uint32_t cx, uint32_t cy,
              bool with_brand, bool with_sources);

private:
    gs_texture_t *source_texture(obs_source_t *src, gs_texrender_t *&target, gs_texture_t *fallback,
                                 uint32_t cx, uint32_t cy);
    QImage read(gs_stagesurf_t *surface) const;
    void set_source(obs_source_t *&slot, obs_source_t *src);

    StingerRenderer m_renderer;
    gs_texture_t *m_sample_a = nullptr;
    gs_texture_t *m_sample_b = nullptr;
    gs_texture_t *m_brand = nullptr;
    float m_brand_aspect = 1.0f;
    gs_texrender_t *m_target = nullptr;
    gs_texrender_t *m_live_a = nullptr;
    gs_texrender_t *m_live_b = nullptr;
    gs_stagesurf_t *m_exact = nullptr;
    gs_stagesurf_t *m_ring[2] = {};
    int m_ring_pos = 0;
    int m_ring_filled = 0;
    obs_source_t *m_src_a = nullptr;
    obs_source_t *m_src_b = nullptr;
};

QImage stinger_sample_scene(bool second, int cx, int cy);
