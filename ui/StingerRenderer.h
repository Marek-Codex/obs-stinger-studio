#pragma once

#include <graphics/graphics.h>
#include <graphics/vec4.h>

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string>

struct StingerFrameInput {
    const char *recipe_json = nullptr;
    float t = 0.0f;
    uint32_t duration_ms = 1400;
    gs_texture_t *scene_a = nullptr;
    gs_texture_t *scene_b = nullptr;
    gs_texture_t *brand = nullptr; // optional emblem
    float brand_aspect = 1.0f;
    uint32_t cx = 0;
    uint32_t cy = 0;
};

// Runs stinger_studio.effect: HDR scene pass, bloom pyramid, anamorphic streak, final grade.
// Shared by the OBS transition and the Studio preview, so what you design is what goes live.
// Every method must be called inside the graphics context.
class StingerRenderer {
public:
    StingerRenderer() = default;
    StingerRenderer(const StingerRenderer &) = delete;
    StingerRenderer &operator=(const StingerRenderer &) = delete;

    static constexpr int kStyles = 14;

    bool load(const char *effect_path);
    bool ready() const { return !m_source.empty(); }
    // Compiles a style's shader if it has not been used yet. Render does this on demand; call it
    // ahead of time to keep the cost away from the live transition.
    bool prepare(uint32_t style_id);
    void release();

    // Draws the finished frame to the current render target.
    bool render(const StingerFrameInput &in);

private:
    static constexpr int kLevels = 6;

    struct Inputs {
        const char *name;
        gs_texture_t *texture;
    };
    struct Constants {
        const char *name;
        struct vec4 value;
    };

    gs_eparam_t *param(const char *name) const;
    // libobs forgets every effect parameter when a technique ends, so each draw rebinds them all.
    void draw(const char *technique, uint32_t cx, uint32_t cy, std::initializer_list<Inputs> textures,
              const struct vec4 &src_texel);
    bool pass(gs_texrender_t *&target, const char *technique, gs_texture_t *src, uint32_t cx, uint32_t cy,
              float step = 1.0f, float mix = 0.0f, gs_texture_t *bloom = nullptr);

    std::array<Constants, 14> m_constants{};
    std::string m_source;
    std::string m_path;
    std::array<gs_effect_t *, kStyles> m_effects{};
    std::array<bool, kStyles> m_failed{};
    gs_effect_t *m_effect = nullptr; // the style being drawn
    gs_texture_t *m_black = nullptr;
    gs_texrender_t *m_scene = nullptr;
    std::array<gs_texrender_t *, kLevels> m_down{};
    std::array<gs_texrender_t *, kLevels> m_up{};
    std::array<gs_texrender_t *, 2> m_streak{};
};

// Compiles all styles on a private GPU device in the background. That fills libobs' on-disk shader
// cache, so the real device loads each one in milliseconds instead of stalling OBS.
void stinger_shader_warmup_start(const char *effect_path);
void stinger_shader_warmup_stop();
// True once a style can be loaded without a long compile.
bool stinger_shader_is_warm(uint32_t style_id);
