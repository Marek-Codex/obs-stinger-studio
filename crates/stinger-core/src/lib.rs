//! Pure-Rust core for OBS Stinger Studio: recipes, presets, 3-phase timing, SFX synth & preview.

pub mod easing;
pub mod presets;
pub mod preview;
pub mod recipe;
pub mod sfx;

pub use easing::{
    audio_mix_gains, compute_hold_window, evaluate_easing, logo_transform, peak_envelope,
    FrameUniforms,
};
pub use presets::{builtin_presets, preset_by_id, PresetInfo};
pub use preview::render_preview_rgba;
pub use recipe::{
    hex_to_rgba, normalize_hex_color, AudioFadeMode, BrandFrame, EasingCurve, LogoAnim, SfxKind,
    StingerRecipe, TransitionStyle,
};
pub use sfx::{decode_wav_to_stereo_f32, encode_wav_pcm16, synthesize_sfx_pcm};

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn recipe_json_round_trip_preserves_fields() {
        let r = StingerRecipe {
            style: TransitionStyle::ShatterGlass,
            easing: EasingCurve::BackOvershoot,
            accent_color: "#a03cff".into(),
            hold_ms: 500,
            fx_glitch: 0.77,
            fx_vhs: 0.44,
            fx_anamorphic: 0.62,
            fx_halftone: 0.30,
            fx_particles: 0.55,
            brand_frame: BrandFrame::TechBrackets,
            logo_sheen: 0.80,
            tagline: "LIVE NOW".into(),
            sfx_kind: SfxKind::GlassShatter,
            recommended_duration_ms: 2400,
            ..Default::default()
        };
        let json = r.to_json();
        let parsed = StingerRecipe::from_json_lossy(&json);
        assert_eq!(parsed.style, TransitionStyle::ShatterGlass);
        assert_eq!(parsed.hold_ms, 500);
        assert_eq!(parsed.accent_color, "#A03CFF");
        assert_eq!(parsed.brand_frame, BrandFrame::TechBrackets);
        assert!((parsed.fx_anamorphic - 0.62).abs() < 1e-5);
        assert!((parsed.fx_halftone - 0.30).abs() < 1e-5);
        assert!((parsed.fx_particles - 0.55).abs() < 1e-5);
        assert_eq!(parsed.sfx_kind, SfxKind::GlassShatter);
        assert_eq!(parsed.recommended_duration_ms, 2400);
    }

    #[test]
    fn legacy_v1_json_deserializes_with_sensible_defaults() {
        let v1 =
            r##"{"style":"cyber_tear","accent_color":"#ff00aa","recommended_duration_ms":900}"##;
        let parsed = StingerRecipe::from_json_lossy(v1);
        assert_eq!(parsed.style, TransitionStyle::CyberTear);
        assert_eq!(parsed.hold_ms, 350);
        assert_eq!(parsed.recommended_duration_ms, 900);
    }

    #[test]
    fn recipe_sanitizer_clamps_3000ms_and_hold_bounds() {
        let bad = StingerRecipe {
            angle_deg: f32::NAN,
            layers: 99,
            softness: 4.5,
            cut_point: 0.05,
            iris_sides: 5,
            hold_ms: 5000,
            fx_glitch: -3.0,
            fx_vhs: f32::INFINITY,
            fx_chromatic: 2.0,
            fx_grunge: -0.5,
            fx_glow: 9.0,
            fx_anamorphic: 2.0,
            fx_halftone: -1.0,
            fx_particles: f32::NAN,
            logo_scale: 0.01,
            logo_sheen: 4.0,
            sfx_volume_db: 12.0,
            sfx_pitch: 9.0,
            recommended_duration_ms: 99999,
            primary_color: "not_a_color".into(),
            ..Default::default()
        };
        let s = bad.sanitized();
        assert_eq!(s.angle_deg, 24.0);
        assert_eq!(s.layers, 5);
        assert_eq!(s.hold_ms, 1000);
        assert_eq!(s.fx_anamorphic, 1.0);
        assert_eq!(s.fx_halftone, 0.0);
        assert_eq!(s.fx_particles, 0.0);
        assert_eq!(s.logo_sheen, 1.0);
        assert_eq!(s.recommended_duration_ms, 3000);
        assert_eq!(s.primary_color, "#0B0C0E");
    }

    #[test]
    fn three_phase_hold_locks_cover_env_and_logo_opacity() {
        let r = StingerRecipe {
            recommended_duration_ms: 2000,
            hold_ms: 500,
            cut_point: 0.50,
            ..Default::default()
        };
        let (hs, he) = compute_hold_window(0.50, 500, 2000);
        assert!((hs - 0.375).abs() < 1e-4);
        assert!((he - 0.625).abs() < 1e-4);

        for k in 0..=10 {
            let t = hs + (he - hs) * (k as f32 / 10.0);
            let uf = FrameUniforms::compute(&r, t, 2000);
            assert_eq!(uf.fx_env, 1.0, "cover_env dropped during hold at t={t}");
            assert!(
                uf.brand_opacity > 0.99,
                "logo faded during 500ms hold at t={t}: {}",
                uf.brand_opacity
            );
        }
    }

    #[test]
    fn hex_to_rgba_parses_valid_and_falls_back() {
        let c = hex_to_rgba("#3CA0FF", [0.0, 0.0, 0.0, 1.0]);
        assert!((c[0] - 0x3C as f32 / 255.0).abs() < 1e-4);
        assert!((c[1] - 0xA0 as f32 / 255.0).abs() < 1e-4);
        assert!((c[2] - 1.0).abs() < 1e-4);
        assert_eq!(
            hex_to_rgba("xyz", [0.1, 0.2, 0.3, 1.0]),
            [0.1, 0.2, 0.3, 1.0]
        );
    }

    #[test]
    fn builtin_presets_are_fourteen_distinct_and_sanitized() {
        let presets = builtin_presets();
        assert_eq!(presets.len(), 14);
        let mut ids = std::collections::HashSet::new();
        for p in &presets {
            assert!(ids.insert(p.id.as_str()), "duplicate preset id: {}", p.id);
            assert_eq!(
                p.recipe.sanitized(),
                p.recipe,
                "preset {} not pre-sanitized",
                p.id
            );
        }
        assert!(preset_by_id("shatter_strike").is_some());
        assert!(preset_by_id("crt_shutdown").is_some());
        assert!(preset_by_id("ink_bloom").is_some());
        assert!(preset_by_id("radar_lock").is_some());
    }

    #[test]
    fn easing_curves_hit_endpoints_and_stay_bounded() {
        for c in [
            EasingCurve::SnappyExpo,
            EasingCurve::BackOvershoot,
            EasingCurve::SmoothCubic,
            EasingCurve::Elastic,
            EasingCurve::Linear,
        ] {
            assert_eq!(evaluate_easing(c, 0.0), 0.0);
            assert_eq!(evaluate_easing(c, 1.0), 1.0);
            for i in 0..=20 {
                let y = evaluate_easing(c, i as f32 / 20.0);
                assert!(y.is_finite() && (0.0..=1.0).contains(&y));
            }
        }
    }

    #[test]
    fn logo_animations_peak_visible_throughout_hold() {
        for anim in [
            LogoAnim::None,
            LogoAnim::Pop,
            LogoAnim::Slide,
            LogoAnim::Spin,
            LogoAnim::GlitchIn,
            LogoAnim::FadePulse,
            LogoAnim::ZoomImpact,
        ] {
            let start = logo_transform(0.0, 0.375, 0.625, 0.5, anim);
            let mid = logo_transform(0.5, 0.375, 0.625, 0.5, anim);
            let end = logo_transform(1.0, 0.375, 0.625, 0.5, anim);
            assert!(start.opacity < 0.05);
            assert!(mid.opacity > 0.99, "anim {anim:?} hidden at cut point");
            assert!(end.opacity < 0.05);
        }
    }

    #[test]
    fn all_nine_synth_sfx_produce_bounded_nonzero_stereo_audio() {
        for kind in SfxKind::SYNTH_KINDS {
            let r = StingerRecipe {
                sfx_kind: kind,
                sfx_volume_db: -3.0,
                hold_ms: 400,
                ..Default::default()
            };
            let pcm = synthesize_sfx_pcm(&r, 1500, 48_000);
            assert_eq!(pcm.len(), 72_000 * 2);
            let peak = pcm.iter().copied().fold(0.0_f32, |m, s| {
                assert!(s.is_finite(), "NaN/Inf in {kind:?}");
                assert!(s.abs() <= 0.95, "unclipped peak {s} in {kind:?}");
                m.max(s.abs())
            });
            assert!(peak > 0.05, "SFX {kind:?} was too quiet: {peak}");
        }
    }

    #[test]
    fn preview_renderer_works_for_all_fourteen_styles() {
        let w = 80u32;
        let h = 45u32;
        let mut buf_start = vec![0u8; (w * h * 4) as usize];
        let mut buf_mid = vec![0u8; (w * h * 4) as usize];
        let mut buf_end = vec![0u8; (w * h * 4) as usize];

        for style in TransitionStyle::ALL {
            let r = StingerRecipe {
                style,
                fx_glitch: 0.25,
                fx_vhs: 0.20,
                fx_chromatic: 0.22,
                fx_grunge: 0.25,
                fx_glow: 0.72,
                fx_anamorphic: 0.40,
                fx_halftone: 0.20,
                fx_particles: 0.35,
                brand_frame: BrandFrame::TechBrackets,
                ..Default::default()
            };
            render_preview_rgba(&r, 0.0, w, h, None, 0, 0, &mut buf_start);
            render_preview_rgba(&r, 0.5, w, h, None, 0, 0, &mut buf_mid);
            render_preview_rgba(&r, 1.0, w, h, None, 0, 0, &mut buf_end);

            assert_ne!(buf_start, buf_end, "style {style:?} failed scene swap");
            assert_ne!(buf_start, buf_mid, "style {style:?} static at midpoint");
            assert!(buf_mid.as_chunks::<4>().0.iter().all(|px| px[3] == 255));
        }
    }

    #[test]
    fn preview_renderer_composites_brand_overlay_and_sheen() {
        let w = 64u32;
        let h = 36u32;
        let r = StingerRecipe {
            style: TransitionStyle::GrungeMatte,
            logo_scale: 0.50,
            logo_anim: LogoAnim::Pop,
            logo_sheen: 0.85,
            hold_ms: 500,
            recommended_duration_ms: 2000,
            ..Default::default()
        };
        let brand = vec![200u8; 8 * 8 * 4];
        let mut without = vec![0u8; (w * h * 4) as usize];
        let mut with = vec![0u8; (w * h * 4) as usize];
        render_preview_rgba(&r, 0.5, w, h, None, 0, 0, &mut without);
        render_preview_rgba(&r, 0.5, w, h, Some(&brand), 8, 8, &mut with);
        assert_ne!(without, with);
    }

    #[test]
    fn three_second_transition_sfx_synthesizes_full_length() {
        let r = StingerRecipe {
            sfx_kind: SfxKind::AirWhoosh,
            recommended_duration_ms: 3000,
            hold_ms: 500,
            ..Default::default()
        };
        let pcm = synthesize_sfx_pcm(&r, 3000, 48_000);
        assert_eq!(pcm.len(), 144_000 * 2);
    }

    #[test]
    fn wav_encode_decode_round_trip_and_resample() {
        let src = vec![0.25_f32; 4410 * 2];
        let wav = encode_wav_pcm16(&src, 44_100);
        let dec = decode_wav_to_stereo_f32(&wav, 48_000).expect("resample failed");
        assert!(((dec.len() / 2) as i32 - 4800).abs() <= 2);
    }

    #[test]
    fn audio_mix_gains_cover_all_three_modes() {
        for mode in [
            AudioFadeMode::Crossfade,
            AudioFadeMode::FadeOutFadeIn,
            AudioFadeMode::CutAtPeak,
        ] {
            let (a0, b0) = audio_mix_gains(mode, 0.0, 0.5);
            let (a1, b1) = audio_mix_gains(mode, 1.0, 0.5);
            assert!((a0 - 1.0).abs() < 1e-4 && b0.abs() < 1e-4);
            assert!(a1.abs() < 1e-4 && (b1 - 1.0).abs() < 1e-4);
        }
    }
}
