//! True 3-phase broadcast stinger timing (`In -> Hold -> Out`), easing, logo choreography & shader uniforms.

use crate::recipe::{hex_to_rgba, AudioFadeMode, EasingCurve, LogoAnim, StingerRecipe};
use std::f32::consts::PI;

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
                1.0 - (-2.0 * t + 2.0).powi(3) * 0.5
            }
        }
        EasingCurve::SnappyExpo => {
            if t < 0.5 {
                (2.0_f32).powf(20.0 * t - 10.0) * 0.5
            } else {
                (2.0 - (2.0_f32).powf(-20.0 * t + 10.0)) * 0.5
            }
        }
        EasingCurve::BackOvershoot => {
            let c1 = 1.70158_f32;
            let c2 = c1 * 1.525;
            if t < 0.5 {
                ((2.0 * t).powi(2) * ((c2 + 1.0) * 2.0 * t - c2)) * 0.5
            } else {
                ((2.0 * t - 2.0).powi(2) * ((c2 + 1.0) * (2.0 * t - 2.0) + c2) + 2.0) * 0.5
            }
            .clamp(0.0, 1.0)
        }
        EasingCurve::Elastic => {
            let c4 = (2.0 * PI) / 3.0;
            if t < 0.5 {
                (-((2.0_f32).powf(20.0 * t - 10.0) * ((20.0 * t - 11.125) * c4).sin()) * 0.5)
                    .clamp(0.0, 1.0)
            } else {
                (((2.0_f32).powf(-20.0 * t + 10.0) * ((20.0 * t - 11.125) * c4).sin()) * 0.5 + 1.0)
                    .clamp(0.0, 1.0)
            }
        }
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

/// Smooth envelope peaking at `1.0` at `cut_point` and dropping to `0.0` at endpoints.
pub fn peak_envelope(t: f32, cut_point: f32) -> f32 {
    let cp = cut_point.clamp(0.25, 0.75);
    let tc = t.clamp(0.0, 1.0);
    if tc <= cp {
        smoothstep(0.0, cp, tc)
    } else {
        1.0 - smoothstep(cp, 1.0, tc)
    }
}

/// Tight flash spike centered on `cut_point` (wider subtly when holding).
pub fn cut_flash_envelope(t: f32, cut_point: f32, hold_span: f32) -> f32 {
    let width = (0.14 + hold_span * 0.25).clamp(0.12, 0.26);
    let d = ((t - cut_point) / width).abs();
    if d >= 1.0 {
        0.0
    } else {
        let s = 1.0 - d;
        s * s
    }
}

#[derive(Debug, Clone, Copy, Default)]
pub struct LogoFrame {
    pub opacity: f32,
    pub scale: f32,
    pub offset_x: f32,
    pub offset_y: f32,
    pub rotation_rad: f32,
    pub glitch_x: f32,
}

/// Broadcast logo choreography: enters smoothly before `hold_start`, hangs rock-solid
/// at `opacity = 1.0` across the entire `[hold_start, hold_end]` plateau, then exits cleanly.
pub fn logo_transform(
    t_raw: f32,
    hold_start: f32,
    hold_end: f32,
    cut_point: f32,
    anim: LogoAnim,
) -> LogoFrame {
    let t = t_raw.clamp(0.0, 1.0);
    let hs = hold_start.clamp(0.05, cut_point);
    let he = hold_end.clamp(cut_point, 0.95);
    let has_hold = (he - hs) > 0.02;

    let (enter, exit, vis) = if has_hold {
        let e = smoothstep((hs - 0.14).max(0.02), hs + 0.005, t);
        let x = 1.0 - smoothstep(he - 0.005, (he + 0.14).min(0.98), t);
        (e, x, (e * x).clamp(0.0, 1.0))
    } else {
        let e = smoothstep(cut_point - 0.26, cut_point - 0.04, t);
        let x = 1.0 - smoothstep(cut_point + 0.04, cut_point + 0.26, t);
        (e, x, (e * x).clamp(0.0, 1.0))
    };

    match anim {
        LogoAnim::None => LogoFrame {
            opacity: vis,
            scale: 1.0,
            ..Default::default()
        },
        LogoAnim::Pop => {
            let pop_in = if enter > 0.0 && enter < 1.0 {
                0.65 + 0.35 * enter + 0.10 * (enter * PI).sin()
            } else {
                0.65 + 0.35 * enter
            };
            let s = pop_in * (0.86 + 0.14 * exit);
            LogoFrame {
                opacity: vis,
                scale: s.max(0.1),
                ..Default::default()
            }
        }
        LogoAnim::Slide => LogoFrame {
            opacity: vis,
            scale: 1.0,
            offset_y: (1.0 - enter) * 0.14 - (1.0 - exit) * 0.10,
            ..Default::default()
        },
        LogoAnim::Spin => LogoFrame {
            opacity: vis,
            scale: (0.72 + 0.28 * vis).max(0.1),
            rotation_rad: (1.0 - enter) * -0.55 + (1.0 - exit) * 0.45,
            ..Default::default()
        },
        LogoAnim::GlitchIn => {
            let jitter = ((t * 97.0).sin() * 0.6 + (t * 213.0).cos() * 0.4) * (1.0 - vis * 0.92);
            LogoFrame {
                opacity: if vis > 0.04 { vis } else { 0.0 },
                scale: 0.95 + 0.05 * vis,
                glitch_x: jitter * 0.045,
                ..Default::default()
            }
        }
        LogoAnim::FadePulse => {
            let breath = if t >= hs && t <= he && has_hold {
                let hp = (t - hs) / (he - hs);
                1.0 + 0.035 * (hp * PI).sin()
            } else {
                0.92 + 0.08 * vis
            };
            LogoFrame {
                opacity: vis,
                scale: breath,
                ..Default::default()
            }
        }
        LogoAnim::ZoomImpact => {
            let s = if t < hs {
                1.48 - 0.48 * enter
            } else if t <= he {
                1.0
            } else {
                1.0 + 0.18 * (1.0 - exit)
            };
            LogoFrame {
                opacity: vis,
                scale: s.max(0.1),
                ..Default::default()
            }
        }
    }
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
    pub phase_in: f32,
    pub phase_out: f32,
    pub hold_start: f32,
    pub hold_end: f32,
    pub hold_progress: f32,
    pub cut_point: f32,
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
    pub fx_env: f32,
    pub cut_flash: f32,
    pub brand_opacity: f32,
    pub brand_scale: f32,
    pub brand_offset_x: f32,
    pub brand_offset_y: f32,
    pub brand_rotation_rad: f32,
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
        let t = t_raw.clamp(0.0, 1.0);
        let (hold_start, hold_end) = compute_hold_window(r.cut_point, r.hold_ms, active_dur);
        let hold_span = (hold_end - hold_start).max(0.0);

        let phase_in_raw = if hold_start > 1e-4 {
            (t / hold_start).clamp(0.0, 1.0)
        } else {
            1.0
        };
        let phase_out_raw = if 1.0 - hold_end > 1e-4 {
            ((t - hold_end) / (1.0 - hold_end)).clamp(0.0, 1.0)
        } else {
            0.0
        };

        let phase_in = evaluate_easing(r.easing, phase_in_raw);
        let phase_out = evaluate_easing(r.easing, phase_out_raw);

        let cover_env = if t < hold_start {
            phase_in
        } else if t <= hold_end {
            1.0
        } else {
            (1.0 - phase_out).clamp(0.0, 1.0)
        };

        let hold_progress = if hold_span > 1e-4 {
            ((t - hold_start) / hold_span).clamp(0.0, 1.0)
        } else {
            (t >= r.cut_point) as u8 as f32
        };

        let lf = logo_transform(t, hold_start, hold_end, r.cut_point, r.logo_anim);
        Self {
            t_raw: t,
            phase_in,
            phase_out,
            hold_start,
            hold_end,
            hold_progress,
            cut_point: r.cut_point,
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
            fx_env: cover_env,
            cut_flash: cut_flash_envelope(t, r.cut_point, hold_span),
            brand_opacity: lf.opacity,
            brand_scale: (r.logo_scale * lf.scale).max(0.05),
            brand_offset_x: lf.offset_x + lf.glitch_x,
            brand_offset_y: lf.offset_y,
            brand_rotation_rad: lf.rotation_rad,
            brand_glow: r.logo_glow,
            brand_sheen: r.logo_sheen,
            brand_frame_id: r.brand_frame.id(),
        }
    }
}
