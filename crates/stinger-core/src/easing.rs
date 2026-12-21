//! True 3-phase broadcast stinger timing (`In -> Hold -> Out`), easing, logo choreography & shader uniforms.

use crate::recipe::{hex_to_rgba, AudioFadeMode, EasingCurve, LogoAnim, StingerRecipe};
use std::f32::consts::PI;

/// Easing for a panel travelling into place: quick departure, controlled landing.
///
/// `BackOvershoot` and `Elastic` deliberately exceed `1.0` before settling. Mirrored by `ease()`
/// in `data/effects/stinger_studio.effect`, which applies it per layer / tile / shard.
pub fn evaluate_easing(curve: EasingCurve, raw_t: f32) -> f32 {
    let t = raw_t.clamp(0.0, 1.0);
    if t == 0.0 || t == 1.0 {
        return t;
    }
    match curve {
        EasingCurve::Linear => t,
        EasingCurve::SmoothCubic => {
            if t < 0.5 {
                4.0 * t * t * t
            } else {
                1.0 - 4.0 * (1.0 - t).powi(3)
            }
        }
        EasingCurve::SnappyExpo => 1.0 - (1.0 - t.powf(2.1)).powi(3),
        EasingCurve::BackOvershoot => {
            let u = t.powf(1.35) - 1.0;
            1.0 + 2.70158 * u * u * u + 1.70158 * u * u
        }
        EasingCurve::Elastic => 1.0 - (-6.5 * t).exp() * (t * 14.137).cos() * (1.0 - t),
    }
}

pub fn smoothstep(edge0: f32, edge1: f32, x: f32) -> f32 {
    if (edge1 - edge0).abs() < 1e-6 {
        return if x >= edge1 { 1.0 } else { 0.0 };
    }
    let u = ((x - edge0) / (edge1 - edge0)).clamp(0.0, 1.0);
    u * u * (3.0 - 2.0 * u)
}

/// Computes `(hold_start, hold_end)` normalized in `[0, 1]` around `cut_point`.
/// Caps hold plateau at `55%` of total duration so sweep-in and sweep-out never collapse.
pub fn compute_hold_window(cut_point: f32, hold_ms: u32, duration_ms: u32) -> (f32, f32) {
    let cp = cut_point.clamp(0.25, 0.75);
    let dur = duration_ms.clamp(300, 3000) as f32;
    let hold_frac = (hold_ms as f32 / dur).clamp(0.0, 0.55);
    let half = hold_frac * 0.5;
    let hs = (cp - half).clamp(0.12, cp);
    let he = (cp + half).clamp(cp, 0.88);
    (hs, he)
}

#[derive(Debug, Clone, Copy, Default)]
pub struct LogoFrame {
    pub opacity: f32,
    pub scale: f32,
    pub offset_x: f32,
    pub offset_y: f32,
    pub rotation_rad: f32,
    /// How badly the artwork itself is torn into slices, `0..=1`.
    pub glitch: f32,
}

/// Emblem choreography. Opacity reaches `1.0` by `hold_start` and stays there until `hold_end`;
/// movement is driven in seconds by damped springs, so it settles at the same natural speed
/// whatever the transition length and keeps a slow drift through the hold.
pub fn logo_transform(
    t_raw: f32,
    hold_start: f32,
    hold_end: f32,
    duration_s: f32,
    anim: LogoAnim,
) -> LogoFrame {
    let t = t_raw.clamp(0.0, 1.0);
    let hs = hold_start.clamp(0.05, 0.95);
    let he = hold_end.clamp(hs, 0.95);
    let t0 = (hs - 0.10).max(0.02);
    let t1 = (he + 0.12).min(0.98);

    let enter = smoothstep(t0, t0 + (hs - t0) * 0.85, t);
    let exit = smoothstep(he + 0.005, t1, t);
    let opacity = enter * (1.0 - exit);
    if opacity <= 0.0 {
        return LogoFrame {
            scale: 1.0,
            ..Default::default()
        };
    }

    let age = ((t - t0) * duration_s).max(0.0);
    let left = ((t - he) * duration_s).max(0.0);
    let spring = |freq: f32, damp: f32| (-damp * age).exp() * (freq * age).cos();
    let drift = 1.0 + 0.035 * age;

    let mut f = LogoFrame {
        opacity,
        scale: drift,
        ..Default::default()
    };
    match anim {
        LogoAnim::None => f.scale = 1.0,
        LogoAnim::Pop => f.scale = drift * (1.0 - 0.72 * spring(17.0, 9.0)) * (1.0 - 0.35 * exit),
        LogoAnim::Slide => {
            f.offset_y = 0.34 * spring(11.0, 9.5) - 3.2 * left * left;
        }
        LogoAnim::Spin => {
            f.rotation_rad = -2.4 * spring(8.0, 12.0) + 9.0 * left * left;
            f.scale = drift * (1.0 - 0.55 * spring(9.0, 9.0)) * (1.0 - 0.5 * exit);
        }
        LogoAnim::GlitchIn => {
            f.glitch = ((-6.5 * age).exp() * 1.3 + exit * 1.2).min(1.0);
        }
        LogoAnim::FadePulse => {
            f.scale = 0.94 + 0.06 * enter + 0.028 * (age * 4.2).sin() + 0.05 * exit;
        }
        LogoAnim::ZoomImpact => {
            f.scale = drift * (1.0 + 2.1 * (-17.0 * age).exp() - 0.10 * spring(24.0, 7.0))
                + 6.0 * left * left;
        }
    }
    f.scale = f.scale.max(0.05);
    f
}

pub fn audio_mix_gains(mode: AudioFadeMode, t_raw: f32, cut_point: f32) -> (f32, f32) {
    let t = t_raw.clamp(0.0, 1.0);
    let cp = cut_point.clamp(0.25, 0.75);
    match mode {
        AudioFadeMode::Crossfade => {
            let angle = t * PI * 0.5;
            (angle.cos(), angle.sin())
        }
        AudioFadeMode::FadeOutFadeIn => {
            if t < cp {
                (1.0 - smoothstep(0.0, cp, t), 0.0)
            } else {
                (0.0, smoothstep(cp, 1.0, t))
            }
        }
        AudioFadeMode::CutAtPeak => {
            if t < cp {
                (1.0, 0.0)
            } else {
                (0.0, 1.0)
            }
        }
    }
}

/// C-ABI compatible GPU uniform payload computed once per rendered frame.
#[repr(C)]
#[derive(Debug, Clone, Copy, Default)]
pub struct FrameUniforms {
    pub t_raw: f32,
    pub duration_s: f32,
    pub hold_start: f32,
    pub hold_end: f32,
    pub cut_point: f32,
    pub easing_id: u32,
    pub style_id: u32,
    pub angle_rad: f32,
    pub layers: u32,
    pub softness: f32,
    pub iris_sides: u32,
    pub primary_rgba: [f32; 4],
    pub secondary_rgba: [f32; 4],
    pub accent_rgba: [f32; 4],
    pub fx_glitch: f32,
    pub fx_vhs: f32,
    pub fx_chromatic: f32,
    pub fx_grunge: f32,
    pub fx_glow: f32,
    pub fx_anamorphic: f32,
    pub fx_halftone: f32,
    pub fx_particles: f32,
    pub fx_motion_blur: f32,
    pub fx_camera: f32,
    /// `0` at both ends of the transition, `1` across the hold.
    pub fx_env: f32,
    pub brand_opacity: f32,
    pub brand_scale: f32,
    pub brand_offset_x: f32,
    pub brand_offset_y: f32,
    pub brand_rotation_rad: f32,
    pub brand_glitch: f32,
    pub brand_glow: f32,
    pub brand_sheen: f32,
    pub brand_frame_id: u32,
}

impl FrameUniforms {
    pub fn compute(recipe: &StingerRecipe, t_raw: f32, duration_ms: u32) -> Self {
        let r = recipe.sanitized();
        let active_dur = if duration_ms > 0 {
            duration_ms.clamp(300, 3000)
        } else {
            r.recommended_duration_ms
        };
        let duration_s = active_dur as f32 / 1000.0;
        let t = t_raw.clamp(0.0, 1.0);
        let (hold_start, hold_end) = compute_hold_window(r.cut_point, r.hold_ms, active_dur);
        let fx_env = if t < hold_start {
            smoothstep(0.0, hold_start, t)
        } else {
            1.0 - smoothstep(hold_end, 1.0, t)
        };

        let lf = logo_transform(t, hold_start, hold_end, duration_s, r.logo_anim);
        Self {
            t_raw: t,
            duration_s,
            hold_start,
            hold_end,
            cut_point: r.cut_point,
            easing_id: r.easing.id(),
            style_id: r.style.id(),
            angle_rad: r.angle_deg.to_radians(),
            layers: r.layers,
            softness: r.softness,
            iris_sides: r.iris_sides,
            primary_rgba: hex_to_rgba(&r.primary_color, [0.043, 0.047, 0.055, 1.0]),
            secondary_rgba: hex_to_rgba(&r.secondary_color, [0.090, 0.094, 0.110, 1.0]),
            accent_rgba: hex_to_rgba(&r.accent_color, [0.235, 0.627, 1.0, 1.0]),
            fx_glitch: r.fx_glitch,
            fx_vhs: r.fx_vhs,
            fx_chromatic: r.fx_chromatic,
            fx_grunge: r.fx_grunge,
            fx_glow: r.fx_glow,
            fx_anamorphic: r.fx_anamorphic,
            fx_halftone: r.fx_halftone,
            fx_particles: r.fx_particles,
            fx_motion_blur: r.fx_motion_blur,
            fx_camera: r.fx_camera,
            fx_env,
            brand_opacity: lf.opacity,
            brand_scale: r.logo_scale * lf.scale,
            brand_offset_x: lf.offset_x,
            brand_offset_y: lf.offset_y,
            brand_rotation_rad: lf.rotation_rad,
            brand_glitch: lf.glitch,
            brand_glow: r.logo_glow,
            brand_sheen: r.logo_sheen,
            brand_frame_id: r.brand_frame.id(),
        }
    }
}
