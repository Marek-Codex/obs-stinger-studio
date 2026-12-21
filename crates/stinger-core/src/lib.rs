//! Pure-Rust core for OBS Stinger Studio: recipes, presets, 3-phase timing & SFX synth.

pub mod easing;
pub mod presets;
pub mod recipe;
pub mod sfx;

pub use easing::{
    audio_mix_gains, compute_hold_window, evaluate_easing, logo_transform, FrameUniforms,
};
pub use presets::{builtin_presets, preset_by_id, PresetInfo};
pub use recipe::{
    hex_to_rgba, normalize_hex_color, AudioFadeMode, BrandFrame, EasingCurve, LogoAnim, SfxKind,
    StingerRecipe, TaglineFontSource, TaglineStyle, TransitionStyle,
};
pub use sfx::{decode_wav_to_stereo_f32, encode_wav_pcm16, synthesize_sfx_pcm};

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn glass_sound_follows_the_shatter_picture() {
        let peak_at = |style| {
            let r = StingerRecipe {
                style,
                sfx_kind: SfxKind::GlassShatter,
                ..Default::default()
            };
            let pcm = synthesize_sfx_pcm(&r, 1000, 48_000);
            let loudest = (0..pcm.len()).max_by(|a, b| pcm[*a].abs().total_cmp(&pcm[*b].abs()));
            loudest.unwrap() as f32 / pcm.len() as f32
        };
        assert!(peak_at(TransitionStyle::ShatterGlass) < 0.12);
        assert!(peak_at(TransitionStyle::RibbonSlash) > 0.25);
    }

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
        assert!((parsed.fx_motion_blur - 0.60).abs() < 1e-5);
        assert_eq!(parsed.recommended_duration_ms, 900);
        assert_eq!(parsed.tagline_font_source, TaglineFontSource::System);
        assert_eq!(parsed.tagline_style, TaglineStyle::Chrome);
        assert!((parsed.tagline_spacing - 104.0).abs() < 1e-4);
    }

    #[test]
    fn tagline_font_fields_round_trip_and_sanitize() {
        let r = StingerRecipe {
            tagline: "LIVE NOW".into(),
            tagline_font: "  Orbitron  ".into(),
            tagline_font_source: TaglineFontSource::Google,
            tagline_font_path: "  C:/fonts/orbitron.ttf  ".into(),
            tagline_style: TaglineStyle::AccentGradient,
            tagline_color: "#3ca0ff".into(),
            tagline_spacing: 122.0,
            ..Default::default()
        };
        let parsed = StingerRecipe::from_json_lossy(&r.to_json());
        assert_eq!(parsed.tagline_font, "Orbitron");
        assert_eq!(parsed.tagline_font_source, TaglineFontSource::Google);
        assert_eq!(parsed.tagline_font_path, "C:/fonts/orbitron.ttf");
        assert_eq!(parsed.tagline_style, TaglineStyle::AccentGradient);
        assert_eq!(parsed.tagline_color, "#3CA0FF");
        assert!((parsed.tagline_spacing - 122.0).abs() < 1e-4);

        let bad = StingerRecipe {
            tagline_color: "invalid".into(),
            tagline_spacing: 999.0,
            ..Default::default()
        }
        .sanitized();
        assert_eq!(bad.tagline_color, "#FFFFFF");
        assert_eq!(bad.tagline_spacing, 145.0);
        assert_eq!(
            StingerRecipe {
                tagline_spacing: f32::NAN,
                ..Default::default()
            }
            .sanitized()
            .tagline_spacing,
            104.0
        );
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
        let peak = |c| (0..100).fold(0.0_f32, |m, i| m.max(evaluate_easing(c, i as f32 / 100.0)));
        assert!(peak(EasingCurve::BackOvershoot) > 1.05);
        assert!(peak(EasingCurve::Elastic) > 1.05);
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
                assert!((-0.15..=1.25).contains(&y), "{c:?} left bounds: {y}");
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
            let start = logo_transform(0.0, 0.375, 0.625, 1.4, anim);
            let mid = logo_transform(0.5, 0.375, 0.625, 1.4, anim);
            let end = logo_transform(1.0, 0.375, 0.625, 1.4, anim);
            assert!(start.opacity < 0.05);
            assert!(mid.opacity > 0.99, "anim {anim:?} hidden at cut point");
            assert!(end.opacity < 0.05);
            assert!(
                (mid.scale - 1.0).abs() < 0.2,
                "anim {anim:?} unsettled: {mid:?}"
            );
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
