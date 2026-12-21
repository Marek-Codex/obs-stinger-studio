//! Pure-Rust core for OBS Stinger Studio: recipes, presets, easing, SFX synth & CPU preview.

pub mod easing;
pub mod presets;
pub mod preview;
pub mod recipe;
pub mod sfx;

pub use easing::{audio_mix_gains, evaluate_easing, logo_transform, peak_envelope, FrameUniforms};
pub use presets::{builtin_presets, preset_by_id, PresetInfo};
pub use preview::render_preview_rgba;
pub use recipe::{
    hex_to_rgba, normalize_hex_color, AudioFadeMode, EasingCurve, LogoAnim, SfxKind, StingerRecipe,
    TransitionStyle,
};
pub use sfx::{decode_wav_to_stereo_f32, encode_wav_pcm16, synthesize_sfx_pcm};

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn recipe_json_round_trip_preserves_fields() {
        let r = StingerRecipe {
            style: TransitionStyle::CyberTear,
            easing: EasingCurve::BackOvershoot,
            accent_color: "#a03cff".into(),
            fx_glitch: 0.77,
            fx_vhs: 0.44,
            tagline: "LIVE NOW".into(),
            sfx_kind: SfxKind::CyberZap,
            ..Default::default()
        };
        let json = r.to_json();
        let parsed = StingerRecipe::from_json_lossy(&json);
        assert_eq!(parsed.style, TransitionStyle::CyberTear);
        assert_eq!(parsed.easing, EasingCurve::BackOvershoot);
        assert_eq!(parsed.accent_color, "#A03CFF");
        assert!((parsed.fx_glitch - 0.77).abs() < 1e-5);
        assert!((parsed.fx_vhs - 0.44).abs() < 1e-5);
        assert_eq!(parsed.tagline, "LIVE NOW");
        assert_eq!(parsed.sfx_kind, SfxKind::CyberZap);
    }

    #[test]
    fn recipe_sanitizer_clamps_out_of_range_and_nan() {
        let bad = StingerRecipe {
            angle_deg: f32::NAN,
            layers: 99,
            softness: 4.5,
            cut_point: 0.05,
            iris_sides: 5,
            fx_glitch: -3.0,
            fx_vhs: f32::INFINITY,
            fx_chromatic: 2.0,
            fx_grunge: -0.5,
            fx_glow: 9.0,
            logo_scale: 0.01,
            sfx_volume_db: 12.0,
            sfx_pitch: 9.0,
            recommended_duration_ms: 99999,
            primary_color: "not_a_color".into(),
            ..Default::default()
        };
        let s = bad.sanitized();
        assert_eq!(s.angle_deg, 24.0);
        assert_eq!(s.layers, 5);
        assert_eq!(s.softness, 1.0);
        assert_eq!(s.cut_point, 0.25);
        assert_eq!(s.iris_sides, 6);
        assert_eq!(s.fx_glitch, 0.0);
        assert_eq!(s.fx_vhs, 0.0);
        assert_eq!(s.fx_chromatic, 1.0);
        assert_eq!(s.fx_grunge, 0.0);
        assert_eq!(s.fx_glow, 1.0);
        assert_eq!(s.logo_scale, 0.15);
        assert_eq!(s.sfx_volume_db, 0.0);
        assert_eq!(s.sfx_pitch, 1.6);
        assert_eq!(s.recommended_duration_ms, 2500);
        assert_eq!(s.primary_color, "#0B0C0E");
    }

    #[test]
    fn hex_to_rgba_parses_valid_and_falls_back() {
        let c = hex_to_rgba("#3CA0FF", [0.0, 0.0, 0.0, 1.0]);
        assert!((c[0] - 0x3C as f32 / 255.0).abs() < 1e-4);
        assert!((c[1] - 0xA0 as f32 / 255.0).abs() < 1e-4);
        assert!((c[2] - 1.0).abs() < 1e-4);
        assert_eq!(c[3], 1.0);
        assert_eq!(
            hex_to_rgba("xyz", [0.1, 0.2, 0.3, 1.0]),
            [0.1, 0.2, 0.3, 1.0]
        );
    }

    #[test]
    fn builtin_presets_are_ten_distinct_and_sanitized() {
        let presets = builtin_presets();
        assert_eq!(presets.len(), 10);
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
        assert!(preset_by_id("plexus_smoke").is_some());
        assert!(preset_by_id("vhs_tape").is_some());
        assert!(preset_by_id("grunge_emblem").is_some());
    }

    #[test]
    fn easing_curves_hit_endpoints_and_stay_bounded() {
        let curves = [
            EasingCurve::SnappyExpo,
            EasingCurve::BackOvershoot,
            EasingCurve::SmoothCubic,
            EasingCurve::Elastic,
            EasingCurve::Linear,
        ];
        for c in curves {
            assert_eq!(evaluate_easing(c, 0.0), 0.0);
            assert_eq!(evaluate_easing(c, 1.0), 1.0);
            for i in 0..=20 {
                let y = evaluate_easing(c, i as f32 / 20.0);
                assert!(y.is_finite() && (0.0..=1.0).contains(&y));
            }
        }
    }

    #[test]
    fn peak_envelope_peaks_at_cut_point() {
        assert_eq!(peak_envelope(0.0, 0.5), 0.0);
        assert!((peak_envelope(0.5, 0.5) - 1.0).abs() < 1e-4);
        assert_eq!(peak_envelope(1.0, 0.5), 0.0);
        assert!((peak_envelope(0.35, 0.35) - 1.0).abs() < 1e-4);
    }

    #[test]
    fn logo_animations_peak_visible_at_cut_point() {
        let anims = [
            LogoAnim::None,
            LogoAnim::Pop,
            LogoAnim::Slide,
            LogoAnim::Spin,
            LogoAnim::GlitchIn,
            LogoAnim::FadePulse,
            LogoAnim::ZoomImpact,
        ];
        for anim in anims {
            let start = logo_transform(0.0, 0.5, anim);
            let mid = logo_transform(0.5, 0.5, anim);
            let end = logo_transform(1.0, 0.5, anim);
            assert!(start.opacity < 0.05);
            assert!(mid.opacity > 0.95, "anim {anim:?} hidden at cut point");
            assert!(end.opacity < 0.05);
        }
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
        let (a_pre, b_pre) = audio_mix_gains(AudioFadeMode::CutAtPeak, 0.49, 0.5);
        let (a_post, b_post) = audio_mix_gains(AudioFadeMode::CutAtPeak, 0.51, 0.5);
        assert_eq!((a_pre, b_pre), (1.0, 0.0));
        assert_eq!((a_post, b_post), (0.0, 1.0));
    }

    #[test]
    fn all_seven_synth_sfx_produce_bounded_nonzero_stereo_audio() {
        for kind in SfxKind::SYNTH_KINDS {
            let r = StingerRecipe {
                sfx_kind: kind,
                sfx_volume_db: -3.0,
                ..Default::default()
            };
            let pcm = synthesize_sfx_pcm(&r, 800, 48_000);
            assert_eq!(pcm.len(), 38_400 * 2);
            let peak = pcm.iter().copied().fold(0.0_f32, |m, s| {
                assert!(s.is_finite(), "NaN/Inf in {kind:?}");
                assert!(s.abs() <= 0.95, "unclipped peak {s} in {kind:?}");
                m.max(s.abs())
            });
            assert!(peak > 0.05, "SFX {kind:?} was too quiet: {peak}");
        }
    }

    #[test]
    fn sfx_none_is_silent() {
        let r = StingerRecipe {
            sfx_kind: SfxKind::None,
            ..Default::default()
        };
        let pcm = synthesize_sfx_pcm(&r, 500, 48_000);
        assert!(pcm.iter().all(|&s| s == 0.0));
    }

    #[test]
    fn wav_encode_decode_round_trip_preserves_length_and_signal() {
        let r = StingerRecipe {
            sfx_kind: SfxKind::AirWhoosh,
            ..Default::default()
        };
        let src = synthesize_sfx_pcm(&r, 400, 48_000);
        let wav = encode_wav_pcm16(&src, 48_000);
        assert_eq!(&wav[0..4], b"RIFF");
        let decoded = decode_wav_to_stereo_f32(&wav, 48_000).expect("decode failed");
        assert_eq!(decoded.len(), src.len());
        let max_err = src
            .iter()
            .zip(decoded.iter())
            .fold(0.0_f32, |m, (a, b)| m.max((a - b).abs()));
        assert!(max_err < 0.002, "wav round-trip error too large: {max_err}");
    }

    #[test]
    fn preview_renderer_works_for_all_styles_and_swaps_scenes() {
        let w = 96u32;
        let h = 54u32;
        let mut buf_start = vec![0u8; (w * h * 4) as usize];
        let mut buf_mid = vec![0u8; (w * h * 4) as usize];
        let mut buf_end = vec![0u8; (w * h * 4) as usize];

        for style in TransitionStyle::ALL {
            let r = StingerRecipe {
                style,
                fx_glitch: 0.35,
                fx_vhs: 0.30,
                fx_chromatic: 0.25,
                fx_grunge: 0.30,
                fx_glow: 0.65,
                ..Default::default()
            };
            render_preview_rgba(&r, 0.0, w, h, None, 0, 0, &mut buf_start);
            render_preview_rgba(&r, 0.5, w, h, None, 0, 0, &mut buf_mid);
            render_preview_rgba(&r, 1.0, w, h, None, 0, 0, &mut buf_end);

            assert_ne!(
                buf_start, buf_end,
                "style {style:?} did not switch from Scene A to Scene B"
            );
            assert_ne!(
                buf_start, buf_mid,
                "style {style:?} did not visually animate at midpoint"
            );
            assert!(buf_mid.as_chunks::<4>().0.iter().all(|px| px[3] == 255));
        }
    }

    #[test]
    fn preview_renderer_composites_brand_overlay_at_cut_point() {
        let w = 64u32;
        let h = 36u32;
        let r = StingerRecipe {
            style: TransitionStyle::GrungeMatte,
            logo_scale: 0.50,
            logo_anim: LogoAnim::Pop,
            ..Default::default()
        };
        let brand = vec![255u8; 8 * 8 * 4]; // bright white square logo
        let mut without = vec![0u8; (w * h * 4) as usize];
        let mut with = vec![0u8; (w * h * 4) as usize];
        render_preview_rgba(&r, 0.5, w, h, None, 0, 0, &mut without);
        render_preview_rgba(&r, 0.5, w, h, Some(&brand), 8, 8, &mut with);
        assert_ne!(without, with, "brand overlay did not composite onto center");
    }

    #[test]
    fn frame_uniforms_are_valid_and_lossy_json_recovers() {
        let r = StingerRecipe::from_json_lossy("{invalid json");
        assert_eq!(r.style, TransitionStyle::RibbonSlash);
        let u = FrameUniforms::compute(&r, 0.5);
        assert!((u.fx_env - 1.0).abs() < 1e-4);
        assert!((u.cut_flash - 1.0).abs() < 1e-4);
        assert!(u.brand_opacity > 0.95);
    }

    #[test]
    fn tagline_truncation_respects_utf8_boundaries() {
        let r = StingerRecipe {
            tagline: "✦".repeat(50), // 150 bytes
            ..Default::default()
        };
        let s = r.sanitized();
        assert!(s.tagline.len() <= 80);
        assert!(std::str::from_utf8(s.tagline.as_bytes()).is_ok());
    }

    #[test]
    fn custom_wav_missing_path_returns_silence_gracefully() {
        let r = StingerRecipe {
            sfx_kind: SfxKind::CustomWav,
            sfx_custom_wav_path: "Z:\\does\\not\\exist.wav".into(),
            ..Default::default()
        };
        let pcm = synthesize_sfx_pcm(&r, 300, 48_000);
        assert!(!pcm.is_empty());
        assert!(pcm.iter().all(|&s| s == 0.0));
    }

    #[test]
    fn wav_resampler_handles_44100_to_48000() {
        let src = vec![0.25_f32; 4410 * 2];
        let wav = encode_wav_pcm16(&src, 44_100);
        let resampled = decode_wav_to_stereo_f32(&wav, 48_000).expect("resample failed");
        let frames = resampled.len() / 2;
        assert!((frames as i32 - 4800).abs() <= 2);
        assert!((resampled[100] - 0.25).abs() < 0.01);
    }

    #[test]
    fn preset_styles_cover_distinct_visual_categories() {
        let presets = builtin_presets();
        let styles: std::collections::HashSet<u32> =
            presets.iter().map(|p| p.recipe.style.id()).collect();
        assert!(
            styles.len() >= 9,
            "expected broad style diversity across presets"
        );
    }
}
