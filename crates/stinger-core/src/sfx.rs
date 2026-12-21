//! Deterministic pure-Rust stereo procedural SFX synthesizer, WAV loader & PCM16 encoder.

use crate::easing::compute_hold_window;
use crate::recipe::{SfxKind, StingerRecipe, TransitionStyle};
use std::f32::consts::PI;

#[inline]
fn next_noise(state: &mut u32) -> f32 {
    let mut x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    (x as f32 / u32::MAX as f32) * 2.0 - 1.0
}

#[inline]
fn soft_clip(x: f32) -> f32 {
    if !x.is_finite() {
        return 0.0;
    }
    (x.tanh() * 0.94).clamp(-0.94, 0.94)
}

#[inline]
fn db_to_linear(db: f32) -> f32 {
    10.0_f32.powf(db / 20.0)
}

/// Synthesizes interleaved stereo f32 PCM timed to the 3-phase `[hold_start, hold_end]` window.
pub fn synthesize_sfx_pcm(recipe: &StingerRecipe, duration_ms: u32, sample_rate: u32) -> Vec<f32> {
    let r = recipe.sanitized();
    let sr = sample_rate.clamp(8_000, 192_000);
    let dur = duration_ms.clamp(200, 5_000);
    let frames = ((sr as u64 * dur as u64) / 1000).max(1) as usize;

    if r.sfx_kind == SfxKind::None {
        return vec![0.0; frames * 2];
    }

    if r.sfx_kind == SfxKind::CustomWav && !r.sfx_custom_wav_path.trim().is_empty() {
        if let Ok(bytes) = std::fs::read(r.sfx_custom_wav_path.trim()) {
            if let Some(mut pcm) = decode_wav_to_stereo_f32(&bytes, sr) {
                let gain = db_to_linear(r.sfx_volume_db);
                for s in &mut pcm {
                    *s = soft_clip(*s * gain);
                }
                return pcm;
            }
        }
        return vec![0.0; frames * 2];
    }

    let gain = db_to_linear(r.sfx_volume_db);
    let pitch = r.sfx_pitch;
    let cp = r.cut_point;
    let (hs, he) = compute_hold_window(cp, r.hold_ms, dur);
    let hold_half = ((he - hs) * 0.5).max(0.0);

    let mut out = vec![0.0_f32; frames * 2];
    let mut rng_l = 0x9E37_79B9_u32;
    let mut rng_r = 0x85EB_CA6B_u32;
    let mut lp_l = 0.0_f32;
    let mut lp_r = 0.0_f32;
    let mut hp_l = 0.0_f32;
    let mut hp_r = 0.0_f32;
    let mut phase = 0.0_f32;
    let mut phase2 = 0.0_f32;
    let mut phase3 = 0.0_f32;

    let inv_sr = 1.0 / sr as f32;
    for i in 0..frames {
        let t = i as f32 / (frames.max(2) - 1) as f32;
        let dist = t - cp;
        let abs_d = dist.abs();
        let fade_edges = (t / 0.03).min(1.0) * ((1.0 - t) / 0.05).min(1.0);
        let nl = next_noise(&mut rng_l);
        let nr = next_noise(&mut rng_r);

        let (sl, sr_sample) = match r.sfx_kind {
            SfxKind::AirWhoosh => {
                let width = (0.24 + hold_half * 0.85).clamp(0.20, 0.42);
                let env = (-(abs_d / width).powi(2)).exp();
                let cutoff = (0.04 + env * 0.42 * pitch).clamp(0.02, 0.90);
                lp_l += (nl - lp_l) * cutoff;
                lp_r += (nr - lp_r) * cutoff;
                hp_l += (lp_l - hp_l) * 0.05;
                hp_r += (lp_r - hp_r) * 0.05;
                let pan = 0.35 + 0.65 * t;
                let l = (lp_l - hp_l) * env * (1.15 - pan * 0.45);
                let r_s = (lp_r - hp_r) * env * (0.70 + pan * 0.45);
                (l * 1.65, r_s * 1.65)
            }
            SfxKind::SubImpact => {
                let hit = hs.min(cp);
                let env = if t < hit {
                    (t / hit.max(0.05)).powi(3) * 0.38
                } else {
                    (-((t - hit) / (0.26 + hold_half * 0.6))).exp()
                };
                let freq = (if t < hit {
                    42.0 + 75.0 * (t / hit.max(0.05))
                } else {
                    122.0 * (-((t - hit) * 6.0)).exp() + 34.0
                }) * pitch;
                phase += 2.0 * PI * freq * inv_sr;
                let sub = phase.sin() * 0.88;
                let crack_d = (t - hit).abs();
                let crack = if crack_d < 0.05 {
                    let c_env = (-(crack_d / 0.018).powi(2)).exp();
                    (nl * 0.5 + nr * 0.5) * c_env * 0.72
                } else {
                    0.0
                };
                let w = (sub + crack) * env;
                (w, w * 0.98)
            }
            SfxKind::CyberZap => {
                let width = (0.20 + hold_half * 0.7).clamp(0.18, 0.38);
                let env = (-(abs_d / width).powi(2)).exp();
                let freq = (180.0 + (1.0 - t) * 920.0 + (t * 60.0).sin() * 140.0) * pitch;
                let mod_f = (freq * 1.5).min(sr as f32 * 0.4);
                phase += 2.0 * PI * freq * inv_sr;
                phase2 += 2.0 * PI * mod_f * inv_sr;
                let carrier = (phase + phase2.sin() * 2.1 * env).sin();
                let grit = if ((t * 140.0).floor() as i32) % 3 == 0 {
                    nl * 0.35
                } else {
                    0.0
                };
                let l = (carrier * 0.65 + grit) * env;
                let r_s = ((phase + 0.35).sin() * 0.65 - grit * 0.8) * env;
                (l, r_s)
            }
            SfxKind::VhsStatic => {
                let env = (-(abs_d / (0.32 + hold_half * 0.5)).powi(2)).exp();
                let crackle = if (i % 197 == 0) || (nl.abs() > 0.96) {
                    nl * 1.2
                } else {
                    0.0
                };
                let band_c = (0.28 * pitch).clamp(0.08, 0.85);
                lp_l += (nl - lp_l) * band_c;
                lp_r += (nr - lp_r) * band_c;
                phase += 2.0 * PI * (60.0 * pitch) * inv_sr;
                let hum = phase.sin() * 0.14;
                let warble = 0.75 + 0.25 * (t * 28.0).sin();
                let l = (lp_l * 0.70 + crackle * 0.4 + hum) * env * warble;
                let r_s = (lp_r * 0.70 - crackle * 0.3 + hum) * env * warble;
                (l, r_s)
            }
            SfxKind::ShutterClack => {
                // Two mechanical bulkhead hits aligned directly to hold_start & hold_end!
                let hit1 = (t - hs).abs();
                let hit2 = (t - he).abs();
                let e1 = (-hit1 / 0.016).exp();
                let e2 = (-hit2 / 0.016).exp();
                let env = e1 + e2 * 0.88;
                let ring_f = 420.0 * pitch;
                phase += 2.0 * PI * ring_f * inv_sr;
                phase2 += 2.0 * PI * (ring_f * 2.71) * inv_sr;
                let tone = (phase.sin() * 0.5 + phase2.sin() * 0.3) * 0.55;
                let click = (nl * 0.8 + nr * 0.2) * 0.95;
                let l = (click + tone) * env * 0.78;
                let r_s = ((nr * 0.8 + nl * 0.2) * 0.95 + tone) * env * 0.78;
                (l, r_s)
            }
            SfxKind::GrungeRumble => {
                let env = (-(abs_d / (0.36 + hold_half * 0.5)).powi(2)).exp();
                lp_l += (nl - lp_l) * (0.018 * pitch).clamp(0.008, 0.08);
                lp_r += (nr - lp_r) * (0.020 * pitch).clamp(0.008, 0.08);
                phase += 2.0 * PI * (48.0 * pitch) * inv_sr;
                let drone = (phase.sin() + (phase * 1.498).sin() * 0.4) * 0.34;
                let l = (lp_l * 3.8 + drone) * env;
                let r_s = (lp_r * 3.8 + drone * 0.95) * env;
                (l, r_s)
            }
            SfxKind::SoftSwish => {
                let width = (0.26 + hold_half * 0.75).clamp(0.22, 0.44);
                let env = (-(abs_d / width).powi(2)).exp().powf(1.3);
                let cutoff = (0.03 + env * 0.22 * pitch).clamp(0.02, 0.65);
                lp_l += (nl - lp_l) * cutoff;
                lp_r += (nr - lp_r) * cutoff;
                phase += 2.0 * PI * ((320.0 + 260.0 * env) * pitch) * inv_sr;
                let air = phase.sin() * 0.07;
                let l = (lp_l * 1.2 + air) * env;
                let r_s = (lp_r * 1.2 - air) * env;
                (l, r_s)
            }
            SfxKind::CrtZap => {
                // High-voltage CRT flyback whine collapsing into a power snap.
                let env = (-(abs_d / 0.24).powi(2)).exp();
                let whine_f = (3200.0 * (-t * 2.4).exp() + 260.0) * pitch;
                let hum_f = 120.0 * pitch;
                phase += 2.0 * PI * whine_f.min(sr as f32 * 0.4) * inv_sr;
                phase2 += 2.0 * PI * hum_f * inv_sr;
                let snap = (-(t - cp).powi(2) / 0.0005).exp() * (nl * 0.9 + nr * 0.9);
                let l = (phase.sin() * 0.28 + phase2.sin() * 0.22) * env + snap * 0.65;
                let r_s = ((phase + 0.4).sin() * 0.28 + phase2.sin() * 0.22) * env + snap * 0.65;
                (l, r_s)
            }
            SfxKind::GlassShatter => {
                // Crystalline multi-tap resonant chimes + sub thump. With the shatter style it
                // follows the picture: the first crack, then the cover bursting after the hold.
                // Any other style gets one hit as the cover lands.
                let follows_glass = r.style == TransitionStyle::ShatterGlass;
                let hit = if follows_glass { hs * 0.10 } else { hs.min(cp) };
                let second = follows_glass && t >= he;
                let d_hit = if second { t - he } else { t - hit };
                let level = if second { 0.7 } else { 1.0 };
                let burst = if d_hit >= 0.0 {
                    (-d_hit / 0.16).exp()
                } else {
                    (t / hit.max(0.05)).powi(3) * 0.18
                };
                phase += 2.0 * PI * (2420.0 * pitch) * inv_sr;
                phase2 += 2.0 * PI * (3890.0 * pitch) * inv_sr;
                phase3 += 2.0 * PI * (92.0 * (-d_hit.max(0.0) * 5.0).exp() * pitch + 35.0) * inv_sr;
                let shimmer = if (0.0..0.35).contains(&d_hit) {
                    let s_env = (-d_hit / 0.11).exp();
                    let sparkle =
                        (phase.sin() * 0.4 + phase2.sin() * 0.35) * (0.5 + 0.5 * nl.abs());
                    (sparkle + nl * 0.55) * s_env
                } else {
                    0.0
                };
                let l = shimmer * 0.85 + phase3.sin() * burst * 0.68;
                let r_s = (shimmer * 0.72 + nr * burst * 0.35) + phase3.sin() * burst * 0.68;
                (l * level, r_s * level)
            }
            SfxKind::None | SfxKind::CustomWav => (0.0, 0.0),
        };

        out[i * 2] = soft_clip(sl * fade_edges * gain);
        out[i * 2 + 1] = soft_clip(sr_sample * fade_edges * gain);
    }

    out
}

/// Encodes interleaved stereo f32 PCM into an in-memory RIFF WAVE PCM16 buffer.
pub fn encode_wav_pcm16(stereo_pcm: &[f32], sample_rate: u32) -> Vec<u8> {
    let frames = stereo_pcm.len() / 2;
    let data_bytes = (frames * 4) as u32;
    let byte_rate = sample_rate * 4;
    let mut buf = Vec::with_capacity(44 + data_bytes as usize);
    buf.extend_from_slice(b"RIFF");
    buf.extend_from_slice(&(36 + data_bytes).to_le_bytes());
    buf.extend_from_slice(b"WAVE");
    buf.extend_from_slice(b"fmt ");
    buf.extend_from_slice(&16u32.to_le_bytes());
    buf.extend_from_slice(&1u16.to_le_bytes());
    buf.extend_from_slice(&2u16.to_le_bytes());
    buf.extend_from_slice(&sample_rate.to_le_bytes());
    buf.extend_from_slice(&byte_rate.to_le_bytes());
    buf.extend_from_slice(&4u16.to_le_bytes());
    buf.extend_from_slice(&16u16.to_le_bytes());
    buf.extend_from_slice(b"data");
    buf.extend_from_slice(&data_bytes.to_le_bytes());
    for &s in &stereo_pcm[..frames * 2] {
        let clamped = if s.is_finite() {
            s.clamp(-1.0, 1.0)
        } else {
            0.0
        };
        let v = (clamped * 32767.0).round() as i16;
        buf.extend_from_slice(&v.to_le_bytes());
    }
    buf
}

/// Decodes PCM16, PCM24, or IEEE-float32 WAV bytes into resampled stereo f32 PCM (capped at 10s).
pub fn decode_wav_to_stereo_f32(bytes: &[u8], target_sr: u32) -> Option<Vec<f32>> {
    if bytes.len() < 44 || &bytes[0..4] != b"RIFF" || &bytes[8..12] != b"WAVE" {
        return None;
    }
    let mut pos = 12usize;
    let mut audio_format = 0u16;
    let mut channels = 0u16;
    let mut src_sr = 0u32;
    let mut bits = 0u16;
    let mut data_slice: Option<&[u8]> = None;

    while pos + 8 <= bytes.len() {
        let id = &bytes[pos..pos + 4];
        let size = u32::from_le_bytes([
            bytes[pos + 4],
            bytes[pos + 5],
            bytes[pos + 6],
            bytes[pos + 7],
        ]) as usize;
        pos += 8;
        if pos + size > bytes.len() {
            break;
        }
        let chunk = &bytes[pos..pos + size];
        if id == b"fmt " && chunk.len() >= 16 {
            audio_format = u16::from_le_bytes([chunk[0], chunk[1]]);
            channels = u16::from_le_bytes([chunk[2], chunk[3]]);
            src_sr = u32::from_le_bytes([chunk[4], chunk[5], chunk[6], chunk[7]]);
            bits = u16::from_le_bytes([chunk[14], chunk[15]]);
        } else if id == b"data" {
            data_slice = Some(chunk);
        }
        pos += size + (size & 1);
    }

    let data = data_slice?;
    if channels == 0 || !(4_000..=384_000).contains(&src_sr) {
        return None;
    }
    let ch = channels as usize;
    let bps = (bits / 8) as usize;
    if bps == 0 {
        return None;
    }
    let stride = ch * bps;
    let max_src_frames = (src_sr as usize) * 10;
    let src_frames = (data.len() / stride).min(max_src_frames);
    if src_frames == 0 {
        return None;
    }

    if !matches!((audio_format, bits), (1, 16) | (1, 24) | (3, 32)) {
        return None;
    }

    let read_sample = |off: usize| -> f32 {
        match (audio_format, bits) {
            (1, 16) => i16::from_le_bytes([data[off], data[off + 1]]) as f32 / 32768.0,
            (1, 24) => {
                let raw = (data[off] as i32)
                    | ((data[off + 1] as i32) << 8)
                    | ((data[off + 2] as i32) << 16);
                let signed = if raw & 0x0080_0000 != 0 {
                    raw | !0x00FF_FFFF
                } else {
                    raw
                };
                signed as f32 / 8_388_608.0
            }
            (3, 32) => {
                let v =
                    f32::from_le_bytes([data[off], data[off + 1], data[off + 2], data[off + 3]]);
                if v.is_finite() {
                    v.clamp(-1.0, 1.0)
                } else {
                    0.0
                }
            }
            _ => 0.0,
        }
    };

    let mut stereo_src = vec![0.0_f32; src_frames * 2];
    for f in 0..src_frames {
        let base = f * stride;
        let l = read_sample(base);
        let r = if ch >= 2 { read_sample(base + bps) } else { l };
        stereo_src[f * 2] = l;
        stereo_src[f * 2 + 1] = r;
    }

    if src_sr == target_sr {
        return Some(stereo_src);
    }

    let ratio = src_sr as f64 / target_sr as f64;
    let dst_frames = ((src_frames as f64) / ratio).round().max(1.0) as usize;
    let mut dst = vec![0.0_f32; dst_frames * 2];
    for i in 0..dst_frames {
        let src_pos = (i as f64 * ratio).min((src_frames - 1) as f64);
        let i0 = src_pos.floor() as usize;
        let i1 = (i0 + 1).min(src_frames - 1);
        let frac = (src_pos - i0 as f64) as f32;
        for c in 0..2 {
            let a = stereo_src[i0 * 2 + c];
            let b = stereo_src[i1 * 2 + c];
            dst[i * 2 + c] = a + (b - a) * frac;
        }
    }
    Some(dst)
}
