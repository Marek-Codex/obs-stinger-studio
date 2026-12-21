//! Fast CPU preview renderer mirroring `data/effects/stinger_studio.effect` v1.1.0 1:1.

use crate::easing::{smoothstep, FrameUniforms};
use crate::recipe::StingerRecipe;
use std::f32::consts::PI;

#[inline]
fn hash2(x: f32, y: f32) -> f32 {
    let h = (x * 127.1 + y * 311.7).sin() * 43_758.547;
    h.fract().abs()
}

#[inline]
fn value_noise(x: f32, y: f32) -> f32 {
    let ix = x.floor();
    let iy = y.floor();
    let fx = x - ix;
    let fy = y - iy;
    let ux = fx * fx * (3.0 - 2.0 * fx);
    let uy = fy * fy * (3.0 - 2.0 * fy);
    let a = hash2(ix, iy);
    let b = hash2(ix + 1.0, iy);
    let c = hash2(ix, iy + 1.0);
    let d = hash2(ix + 1.0, iy + 1.0);
    let ab = a + (b - a) * ux;
    let cd = c + (d - c) * ux;
    ab + (cd - ab) * uy
}

#[inline]
fn fbm3(x: f32, y: f32) -> f32 {
    value_noise(x, y) * 0.55
        + value_noise(x * 2.03 + 11.3, y * 2.01 + 7.1) * 0.30
        + value_noise(x * 4.07 + 23.7, y * 4.03 + 19.2) * 0.15
}

#[inline]
fn gauss(x: f32, w: f32) -> f32 {
    let d = x / w.max(0.001);
    (-(d * d)).exp()
}

#[inline]
fn mix3(a: [f32; 3], b: [f32; 3], t: f32) -> [f32; 3] {
    let k = t.clamp(0.0, 1.0);
    [
        a[0] + (b[0] - a[0]) * k,
        a[1] + (b[1] - a[1]) * k,
        a[2] + (b[2] - a[2]) * k,
    ]
}

#[inline]
fn add3(a: [f32; 3], b: [f32; 3]) -> [f32; 3] {
    [a[0] + b[0], a[1] + b[1], a[2] + b[2]]
}

#[inline]
fn mul3(a: [f32; 3], s: f32) -> [f32; 3] {
    [a[0] * s, a[1] * s, a[2] * s]
}

fn sample_mock_scene_a(u: f32, v: f32) -> [f32; 3] {
    let mut c = mix3([0.05, 0.10, 0.16], [0.09, 0.24, 0.32], v);
    let horizon = gauss(v - 0.62, 0.10);
    c = add3(c, mul3([0.06, 0.42, 0.48], horizon * 0.55));
    let gx = ((u * 12.0).fract() - 0.5).abs();
    let gy = ((v * 7.0).fract() - 0.5).abs();
    if v > 0.62 && (gx > 0.47 || gy > 0.46) {
        c = add3(c, [0.05, 0.28, 0.34]);
    }
    if u > 0.05 && u < 0.26 && v > 0.08 && v < 0.18 {
        c = mix3(c, [0.10, 0.62, 0.55], 0.65);
    }
    let dx = u - 0.5;
    let dy = v - 0.48;
    if dx * dx + dy * dy < 0.0012 {
        c = add3(c, [0.25, 0.70, 0.85]);
    }
    c
}

fn sample_mock_scene_b(u: f32, v: f32) -> [f32; 3] {
    let mut c = mix3([0.11, 0.07, 0.18], [0.24, 0.12, 0.28], u * 0.6 + v * 0.4);
    let bokeh1 = (-(((u - 0.25).powi(2) + (v - 0.35).powi(2)) / 0.055)).exp();
    let bokeh2 = (-(((u - 0.78).powi(2) + (v - 0.64).powi(2)) / 0.075)).exp();
    c = add3(c, mul3([0.55, 0.22, 0.75], bokeh1 * 0.38));
    c = add3(c, mul3([0.92, 0.45, 0.32], bokeh2 * 0.32));
    if u > 0.72 && u < 0.95 && v > 0.10 && v < 0.88 {
        c = mix3(c, [0.07, 0.05, 0.11], 0.72);
        let row = (v * 14.0).fract();
        if row > 0.25 && row < 0.58 && u > 0.75 && u < 0.91 {
            c = add3(c, [0.16, 0.10, 0.22]);
        }
    }
    if u > 0.05 && u < 0.28 && v > 0.08 && v < 0.18 {
        c = mix3(c, [0.78, 0.35, 0.95], 0.65);
    }
    c
}

#[inline]
fn polygon_sdf(px: f32, py: f32, sides: u32) -> f32 {
    let r = (px * px + py * py).sqrt();
    if sides < 3 {
        return r;
    }
    let n = sides as f32;
    let a = py.atan2(px) + PI;
    let sector = (2.0 * PI) / n;
    let half = sector * 0.5;
    let d = ((a % sector) - half).abs();
    r * d.cos() / half.cos().max(0.25)
}

/// Evaluates Voronoi cellular shard `(cell_hash, edge_dist)` for `ShatterGlass`.
fn voronoi_glass(px: f32, py: f32) -> (f32, f32) {
    let ix = px.floor();
    let iy = py.floor();
    let fx = px - ix;
    let fy = py - iy;
    let mut d1 = 9.0_f32;
    let mut d2 = 9.0_f32;
    let mut cell_h = 0.0_f32;
    for oy in -1..=1 {
        for ox in -1..=1 {
            let cx = ox as f32;
            let cy = oy as f32;
            let jx = hash2(ix + cx, iy + cy) * 0.78 + 0.11;
            let jy = hash2(ix + cx + 17.3, iy + cy + 31.7) * 0.78 + 0.11;
            let dx = cx + jx - fx;
            let dy = cy + jy - fy;
            let d = (dx * dx + dy * dy).sqrt();
            if d < d1 {
                d2 = d1;
                d1 = d;
                cell_h = hash2(ix + cx + 5.1, iy + cy + 9.7);
            } else if d < d2 {
                d2 = d;
            }
        }
    }
    (cell_h, (d2 - d1).max(0.0))
}

/// Evaluates `(cover, layer_idx, edge_glow, bevel_shadow)` using the 3-phase `In -> Hold -> Out` timeline.
fn eval_style(u: f32, v: f32, uf: &FrameUniforms, aspect: f32) -> (f32, f32, f32, f32) {
    let ca = uf.angle_rad.cos();
    let sa = uf.angle_rad.sin();
    let cx = u - 0.5;
    let cy = v - 0.5;
    let rot_p = cx * ca + cy * sa + 0.5;
    let soft = 0.012 + uf.softness * 0.17;
    let n_layers = uf.layers.clamp(1, 5) as f32;
    let is_in = uf.t_raw < uf.hold_start;
    let is_hold = uf.t_raw >= uf.hold_start && uf.t_raw <= uf.hold_end;
    let amt = uf.fx_env;

    let mut cover = 0.0_f32;
    let mut layer_idx = 0.0_f32;
    let mut edge = 0.0_f32;
    let mut shadow = 0.0_f32;

    match uf.style_id {
        // 0: Ribbon Slash
        0 => {
            if is_hold {
                cover = 1.0;
                layer_idx = ((rot_p * n_layers).fract() * 0.65).clamp(0.0, 0.85);
                edge = (gauss(rot_p - 0.03, 0.06) + gauss(rot_p - 0.97, 0.06)) * 0.5;
            } else {
                for li in 0..uf.layers.clamp(1, 5) {
                    let lf = li as f32 / n_layers;
                    let stagger = lf * 0.22;
                    let head = if is_in {
                        ((uf.phase_in - stagger) / (1.0 - stagger * 0.5).max(0.25)).clamp(0.0, 1.35)
                            * 1.48
                            - 0.22
                    } else {
                        1.35
                    };
                    let tail = if is_in {
                        -0.38
                    } else {
                        ((uf.phase_out - stagger * 0.8) / (1.0 - stagger * 0.4).max(0.25))
                            .clamp(0.0, 1.35)
                            * 1.56
                            - 0.22
                    };
                    let m = smoothstep(tail - soft, tail + soft, rot_p)
                        * (1.0 - smoothstep(head - soft, head + soft, rot_p));
                    if m > cover {
                        cover = m;
                        layer_idx = lf * 0.85 + 0.1 * smoothstep(head - 0.10, head, rot_p);
                    }
                    let ew = 0.022 + soft * 0.35;
                    edge = edge
                        .max((gauss(rot_p - head, ew) + gauss(rot_p - tail, ew)) * amt.max(0.2));
                    shadow = shadow.max(
                        (gauss(rot_p - (head + 0.035), 0.045)
                            + gauss(rot_p - (tail - 0.035), 0.045))
                            * (1.0 - m),
                    );
                }
            }
        }
        // 1: Blast Doors
        1 => {
            let dist = cx.abs() * 2.0;
            let thresh = 1.0 - amt * 1.12;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(thresh - soft, thresh + soft, dist)
            };
            layer_idx = if dist > thresh + 0.16 {
                0.08
            } else {
                0.72 * (1.0 - (cy.abs() * 0.4))
            };
            let seam = if is_hold {
                gauss(cx.abs(), 0.008) * 0.9
            } else {
                gauss(dist - thresh, 0.026 + soft * 0.3) * amt.min(1.0)
            };
            edge = seam;
            shadow = gauss(dist - (thresh - 0.04), 0.055) * (1.0 - cover);
        }
        // 2: Kinetic Chevrons
        2 => {
            if is_hold {
                cover = 1.0;
                let chev = rot_p + cx.abs() * 0.0 + cy.abs() * 0.55;
                layer_idx = (chev * n_layers * 0.8).fract() * 0.6;
                edge = gauss(cy.abs() - 0.46, 0.05) * 0.5;
            } else {
                let chev = rot_p + cy.abs() * 0.65;
                for li in 0..uf.layers.clamp(1, 5) {
                    let lf = li as f32 / n_layers;
                    let stagger = lf * 0.20;
                    let head = if is_in {
                        ((uf.phase_in - stagger) / 0.80).clamp(0.0, 1.35) * 1.68 - 0.18
                    } else {
                        1.70
                    };
                    let tail = if is_in {
                        -0.25
                    } else {
                        ((uf.phase_out - stagger * 0.7) / 0.80).clamp(0.0, 1.35) * 1.78 - 0.18
                    };
                    let m = smoothstep(tail - soft, tail + soft, chev)
                        * (1.0 - smoothstep(head - soft, head + soft, chev));
                    if m > cover {
                        cover = m;
                        layer_idx = lf;
                    }
                    edge = edge.max(
                        (gauss(chev - head, 0.030) + gauss(chev - tail, 0.030)) * amt.max(0.15),
                    );
                    shadow = shadow.max(gauss(chev - (head + 0.03), 0.045) * (1.0 - m));
                }
            }
        }
        // 3: Cyber Tear
        3 => {
            let band = (v * (10.0 + n_layers * 4.0)).floor();
            let j = hash2(band, (uf.t_raw * 18.0).floor()) - 0.5;
            let thresh = 1.0 - amt * 1.38 + j * 0.55;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(
                    thresh - soft * 0.4,
                    thresh + soft * 0.4,
                    cx.abs() * 2.0 + 0.05,
                )
                .max(smoothstep(0.72, 0.96, amt))
            };
            layer_idx = hash2(band, 3.7);
            edge = gauss(cx.abs() * 2.0 - thresh, 0.04) * amt;
        }
        // 4: Liquid Wave
        4 => {
            if is_hold {
                cover = 1.0;
                let w = (u * 5.0 + v * 3.0 + uf.hold_progress * PI).sin() * 0.5 + 0.5;
                layer_idx = 0.25 + w * 0.45;
                edge = gauss((v - 0.5).abs() - 0.45, 0.05) * 0.4;
            } else {
                let wave = (v * (6.0 + n_layers * 1.5) + uf.t_raw * 5.0).sin() * 0.08
                    + (v * 13.0 - uf.t_raw * 3.5).cos() * 0.035;
                let p = rot_p + wave;
                let head = if is_in {
                    uf.phase_in * 1.42 - 0.18
                } else {
                    1.45
                };
                let tail = if is_in {
                    -0.25
                } else {
                    uf.phase_out * 1.48 - 0.18
                };
                cover = smoothstep(tail - soft, tail + soft, p)
                    * (1.0 - smoothstep(head - soft, head + soft, p));
                layer_idx = smoothstep(0.0, 0.35, (p - tail).min(head - p));
                let ew = 0.028 + soft * 0.35;
                edge = (gauss(p - head, ew) + gauss(p - tail, ew)) * amt.max(0.2);
                shadow = gauss(p - (head + 0.035), 0.055) * (1.0 - cover);
            }
        }
        // 5: Geometric Iris
        5 => {
            let d = polygon_sdf(cx * aspect, cy, uf.iris_sides);
            let max_r = (0.5 * aspect).hypot(0.5) + 0.16;
            let r_open = (1.0 - amt) * max_r;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(r_open - soft, r_open + soft, d)
            };
            layer_idx = if d > r_open + 0.14 { 0.12 } else { 0.72 };
            edge = if is_hold {
                gauss(d - 0.28, 0.015) * 0.55
            } else {
                gauss(d - r_open, 0.028 + soft * 0.3) * amt
            };
            shadow = gauss(d - (r_open - 0.035), 0.05) * (1.0 - cover);
        }
        // 6: Venetian Slats
        6 => {
            let slats = 4.0 + n_layers * 2.0;
            let local = (v * slats).fract();
            let slat_fill = amt * 1.12;
            let d = (local - 0.5).abs() * 2.0;
            cover = if is_hold {
                1.0
            } else {
                1.0 - smoothstep(slat_fill - soft * 0.5, slat_fill + soft * 0.5, d)
            };
            layer_idx = ((v * slats).floor() % 3.0) * 0.32;
            edge = gauss(d - slat_fill, 0.08) * amt;
        }
        // 7: Whip Pan + Directional Motion Blur
        7 => {
            cover = if is_hold {
                1.0
            } else {
                smoothstep(0.22, 0.92, amt)
            };
            layer_idx = (u * 0.6 + v * 0.4).clamp(0.0, 1.0) * 0.65;
            edge = gauss(uf.t_raw - uf.cut_point, 0.18);
        }
        // 8: Pixel Mosaic
        8 => {
            let cols = 16.0 + n_layers * 4.0;
            let rows = (cols / aspect).max(6.0);
            let cell_x = (u * cols).floor() / cols;
            let cell_y = (v * rows).floor() / rows;
            let n = hash2(cell_x * 17.0, cell_y * 31.0);
            let thresh = n * 0.72 + cell_x * 0.28;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(thresh - 0.05, thresh + 0.05, amt * 1.28)
            };
            layer_idx = n;
            edge = gauss(amt * 1.28 - thresh, 0.07) * amt * 0.85;
        }
        // 9: Grunge Matte
        9 => {
            let n = fbm3(u * 4.8 + 1.3, v * 4.8 + 2.7);
            let vig = ((cx * cx + cy * cy) * 1.8).clamp(0.0, 1.0);
            let val = n * 0.68 + vig * 0.32;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(1.0 - amt * 1.48 - soft, 1.0 - amt * 1.48 + soft, val)
                    .max(smoothstep(0.80, 0.98, amt))
            };
            layer_idx = n;
            edge = gauss(val - (1.0 - amt * 1.48), 0.08) * amt * 0.7;
        }
        // 10: Shatter Glass (Voronoi cellular burst)
        10 => {
            let scale = 3.2 + n_layers * 0.9;
            let (cell_h, border) = voronoi_glass(u * scale * aspect, v * scale);
            let dist = ((cx * aspect).powi(2) + cy * cy).sqrt();
            let thresh = cell_h * 0.55 + (1.0 - (dist * 0.65).min(1.0)) * 0.45;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(thresh - 0.06, thresh + 0.06, amt * 1.32)
            };
            layer_idx = cell_h * 0.9;
            let crack_glow = gauss(border, 0.032) * (if is_hold { 0.7 } else { amt });
            edge = crack_glow.max(gauss(amt * 1.32 - thresh, 0.07) * amt * 0.9);
            shadow = gauss(border - 0.04, 0.03) * 0.45 * cover;
        }
        // 11: CRT Power Off (vertical collapse into bright phosphor horizontal beam)
        11 => {
            let beam_h = (1.0 - amt * 0.985).max(0.008);
            let inside = cy.abs() * 2.0;
            cover = if is_hold {
                1.0
            } else {
                smoothstep(beam_h - 0.025, beam_h + 0.025, inside)
            };
            layer_idx = 0.25 * gauss(cy, 0.05);
            let horz_beam = gauss(cy, 0.012 + (1.0 - amt) * 0.02) * amt;
            let dot_flash = gauss(cx * aspect, 0.09) * gauss(cy, 0.04) * uf.cut_flash;
            edge = (horz_beam * 0.95 + dot_flash * 1.4).min(1.0);
        }
        // 12: Ink Bloom (multi-seed organic splatter)
        12 => {
            let mut blob = 0.0_f32;
            let seeds = [
                (0.28_f32, 0.36_f32, 0.0_f32),
                (0.72, 0.42, 0.08),
                (0.50, 0.66, 0.04),
                (0.22, 0.72, 0.14),
                (0.78, 0.70, 0.12),
                (0.50, 0.32, 0.02),
            ];
            let noise = fbm3(u * 6.5 + 4.1, v * 6.5 + 2.3) * 0.32;
            for &(sx, sy, delay) in &seeds {
                let d = ((u - sx) * aspect).hypot(v - sy);
                let radius = ((amt - delay) / (1.0 - delay)).clamp(0.0, 1.0) * 1.15 + noise * amt;
                let m = 1.0 - smoothstep(radius - soft, radius + soft, d);
                blob = blob.max(m);
            }
            cover = if is_hold { 1.0 } else { blob };
            layer_idx = (noise * 2.5).clamp(0.0, 1.0);
            edge = gauss(blob - 0.5, 0.18) * amt * 0.85;
        }
        // 13: Radial Radar (rotating radar sweep wipe + HUD rings)
        _ => {
            let ang =
                ((cy.atan2(cx * aspect) + PI) / (2.0 * PI) + uf.angle_rad / (2.0 * PI)).fract();
            cover = if is_hold {
                1.0
            } else {
                smoothstep(amt - soft * 0.6, amt + soft * 0.6, 1.0 - ang)
            };
            let r = (cx * aspect).hypot(cy);
            let rings = gauss(((r * 4.0).fract() - 0.5).abs(), 0.03) * 0.55;
            let lead = gauss(ang - (1.0 - amt), 0.025) * (if is_hold { 0.0 } else { 1.0 });
            layer_idx = 0.25 + rings * 0.55;
            edge = (lead + rings * amt * 0.7).min(1.0);
        }
    }

    (
        cover.clamp(0.0, 1.0),
        layer_idx.clamp(0.0, 1.0),
        edge.clamp(0.0, 1.0),
        shadow.clamp(0.0, 1.0),
    )
}

/// Evaluates optional procedural emblem frame behind the centered logo (`0=None, 1=Line, 2=Brackets, 3=Halo, 4=Pulse`).
fn eval_brand_frame(u: f32, v: f32, aspect: f32, uf: &FrameUniforms) -> f32 {
    if uf.brand_frame_id == 0 || uf.brand_opacity <= 0.01 {
        return 0.0;
    }
    let dx = (u - (0.5 + uf.brand_offset_x)) * aspect;
    let dy = v - (0.5 + uf.brand_offset_y);
    let r = (dx * dx + dy * dy).sqrt();
    let half = (uf.brand_scale * 0.56).max(0.08);
    let hw = half * 1.18;
    let hh = half * 0.92;
    let f = match uf.brand_frame_id {
        // 1: Minimal horizontal underline bar
        1 => gauss(dy - hh * 0.85, 0.005) * (1.0 - smoothstep(hw * 0.75, hw * 0.82, dx.abs())),
        // 2: Sci-Fi corner brackets
        2 => {
            let ax = dx.abs();
            let ay = dy.abs();
            let in_x = ax < hw + 0.015 && ax > hw - 0.075;
            let in_y = ay < hh + 0.015 && ay > hh - 0.075;
            let edge_h = gauss(ay - hh, 0.005) * if in_x { 1.0 } else { 0.0 };
            let edge_v = gauss(ax - hw, 0.005) * if in_y { 1.0 } else { 0.0 };
            edge_h.max(edge_v)
        }
        // 3: Soft radial glow halo
        3 => gauss(r, half * 1.15) * 0.52,
        // 4: Expanding pulse ring
        _ => {
            let ring_r = half * (0.95 + uf.hold_progress * 0.35);
            gauss(r - ring_r, 0.008) * (1.0 - uf.hold_progress * 0.45)
        }
    };
    (f * uf.brand_opacity).clamp(0.0, 1.0)
}

#[allow(clippy::too_many_arguments)]
pub fn render_preview_rgba(
    recipe: &StingerRecipe,
    t_raw: f32,
    width: u32,
    height: u32,
    brand_rgba: Option<&[u8]>,
    brand_w: u32,
    brand_h: u32,
    out_rgba: &mut [u8],
) {
    let w = width.max(1) as usize;
    let h = height.max(1) as usize;
    if out_rgba.len() < w * h * 4 {
        return;
    }

    let uf = FrameUniforms::compute(recipe, t_raw, recipe.recommended_duration_ms);
    let aspect = w as f32 / h as f32;
    let c_pri = [uf.primary_rgba[0], uf.primary_rgba[1], uf.primary_rgba[2]];
    let c_sec = [
        uf.secondary_rgba[0],
        uf.secondary_rgba[1],
        uf.secondary_rgba[2],
    ];
    let c_acc = [uf.accent_rgba[0], uf.accent_rgba[1], uf.accent_rgba[2]];
    let show_b = uf.t_raw >= uf.cut_point;

    let has_brand = brand_rgba
        .map(|b| brand_w > 0 && brand_h > 0 && b.len() >= (brand_w as usize * brand_h as usize * 4))
        .unwrap_or(false);
    let brand_aspect = if has_brand {
        brand_w as f32 / brand_h as f32
    } else {
        1.0
    };
    let brand_cos = uf.brand_rotation_rad.cos();
    let brand_sin = uf.brand_rotation_rad.sin();
    let vhs_bar_y = (uf.t_raw * 2.4).fract();

    for py in 0..h {
        let v = (py as f32 + 0.5) / h as f32;
        let band_idx = (v * 22.0).floor();
        let glitch_row = hash2(band_idx, (uf.t_raw * 28.0).floor());
        let row_tear = if glitch_row > 0.72 {
            (glitch_row - 0.86) * 0.28 * uf.fx_glitch * uf.fx_env
        } else {
            0.0
        };
        let vhs_wobble = ((v * 34.0 + uf.t_raw * 22.0).sin() * 0.012
            + gauss(v - vhs_bar_y, 0.06) * 0.032)
            * uf.fx_vhs
            * uf.fx_env;
        let scanline = 1.0 - (0.22 * uf.fx_vhs * uf.fx_env * if py % 2 == 0 { 1.0 } else { 0.0 });
        let ca_off = 0.018 * uf.fx_chromatic * uf.fx_env;

        // Horizontal anamorphic flare across center during peak/hold.
        let flare_y = if uf.fx_anamorphic > 0.01 {
            gauss(v - 0.5, 0.022 + uf.fx_anamorphic * 0.028)
                * uf.fx_anamorphic
                * (uf.cut_flash * 0.8 + uf.fx_env * 0.35)
        } else {
            0.0
        };

        for px in 0..w {
            let u = (px as f32 + 0.5) / w as f32;
            let su = (u + row_tear + vhs_wobble).clamp(0.0, 1.0);

            let sample_scene = |sx: f32, sy: f32| {
                if show_b {
                    sample_mock_scene_b(sx, sy)
                } else {
                    sample_mock_scene_a(sx, sy)
                }
            };

            // Directional motion blur for WhipPan style.
            let mut col = if uf.style_id == 7 && uf.fx_env > 0.05 {
                let spread = 0.045 * uf.fx_env;
                let s0 = sample_scene((su - spread).clamp(0.0, 1.0), v);
                let s1 = sample_scene((su - spread * 0.5).clamp(0.0, 1.0), v);
                let s2 = sample_scene(su, v);
                let s3 = sample_scene((su + spread * 0.5).clamp(0.0, 1.0), v);
                let s4 = sample_scene((su + spread).clamp(0.0, 1.0), v);
                mul3(add3(add3(add3(s0, s1), add3(s2, s3)), s4), 0.2)
            } else if ca_off > 0.0005 {
                [
                    sample_scene((su + ca_off).clamp(0.0, 1.0), v)[0],
                    sample_scene(su, v)[1],
                    sample_scene((su - ca_off).clamp(0.0, 1.0), v)[2],
                ]
            } else {
                sample_scene(su, v)
            };

            let (cover, layer_idx, edge_glow, drop_shadow) = eval_style(u, v, &uf, aspect);

            // 2.5D cast drop shadow on underlying scene edges.
            if drop_shadow > 0.01 && cover < 0.99 {
                col = mul3(col, (1.0 - drop_shadow * 0.55).max(0.2));
            }

            if cover > 0.001 {
                let mut layer_col = mix3(c_pri, c_sec, layer_idx * 0.85);
                if uf.fx_halftone > 0.01 {
                    let gx = ((u * 48.0 * aspect).fract() - 0.5).abs();
                    let gy = ((v * 48.0).fract() - 0.5).abs();
                    let dot = 1.0 - smoothstep(0.18, 0.30, (gx * gx + gy * gy).sqrt());
                    layer_col = add3(layer_col, mul3(c_acc, dot * uf.fx_halftone * 0.14));
                }
                if uf.fx_grunge > 0.01 {
                    let g = fbm3(u * 9.0 + 3.1, v * 9.0 + 1.9);
                    let grain = (hash2(u * 320.0 + uf.t_raw * 60.0, v * 180.0) - 0.5) * 0.18;
                    let vig = ((u - 0.5).powi(2) + (v - 0.5).powi(2)) * 1.4;
                    layer_col = mix3(layer_col, mul3(c_sec, 0.55 + g * 0.9), uf.fx_grunge * 0.72);
                    layer_col = add3(
                        layer_col,
                        mul3([1.0, 1.0, 1.0], grain * uf.fx_grunge * 0.55),
                    );
                    layer_col = mul3(layer_col, (1.0 - vig * 0.35 * uf.fx_grunge).max(0.35));
                }
                col = mix3(col, layer_col, cover);
            }

            if edge_glow > 0.002 && uf.fx_glow > 0.002 {
                col = add3(col, mul3(c_acc, edge_glow * uf.fx_glow * 0.88));
            }
            if uf.cut_flash > 0.005 && uf.fx_glow > 0.05 {
                col = add3(col, mul3(c_acc, uf.cut_flash * uf.fx_glow * 0.22));
            }

            // Anamorphic horizontal lens flare streak.
            if flare_y > 0.004 {
                let flare_x = gauss(u - 0.5, 0.36);
                let flare = flare_y * flare_x;
                col = add3(col, mul3(mix3(c_acc, [1.0, 1.0, 1.0], 0.45), flare * 0.85));
            }

            // Procedural drifting ember/spark particles in accent color.
            if uf.fx_particles > 0.01 && uf.fx_env > 0.05 {
                let cell_x = (u * 26.0 + uf.t_raw * 4.5).floor();
                let cell_y = (v * 15.0 + uf.t_raw * 2.2).floor();
                let ph = hash2(cell_x, cell_y);
                if ph > 0.80 {
                    let fx = (u * 26.0 + uf.t_raw * 4.5).fract() - (0.3 + 0.4 * hash2(cell_y, 7.1));
                    let fy = (v * 15.0 + uf.t_raw * 2.2).fract() - (0.3 + 0.4 * hash2(cell_x, 3.3));
                    let spark = gauss(fx * fx + fy * fy, 0.055);
                    col = add3(col, mul3(c_acc, spark * uf.fx_particles * uf.fx_env * 1.15));
                }
            }

            // VHS scanlines & static snow.
            if uf.fx_vhs > 0.01 && uf.fx_env > 0.01 {
                col = mul3(col, scanline);
                let bar = gauss(v - vhs_bar_y, 0.032);
                let snow = hash2(u * 400.0 + uf.t_raw * 173.0, v * 240.0 + uf.t_raw * 91.0);
                col = add3(
                    col,
                    mul3(
                        [0.85, 0.90, 1.0],
                        (bar * snow * 0.55 + snow * 0.07) * uf.fx_vhs * uf.fx_env,
                    ),
                );
            }

            // Procedural Brand Frame behind logo.
            let frame_glow = eval_brand_frame(u, v, aspect, &uf);
            if frame_glow > 0.004 {
                col = add3(col, mul3(c_acc, frame_glow * (0.65 + uf.brand_glow * 0.45)));
            }

            // Centered animated logo/tagline with metallic sheen sweep during Hold.
            if has_brand && uf.brand_opacity > 0.01 {
                let half_h = (uf.brand_scale * 0.5).max(0.02);
                let half_w = half_h * brand_aspect / aspect;
                let dx = u - (0.5 + uf.brand_offset_x);
                let dy = v - (0.5 + uf.brand_offset_y);
                let rx = dx * brand_cos + dy * brand_sin;
                let ry = -dx * brand_sin + dy * brand_cos;
                let bu = rx / (half_w * 2.0) + 0.5;
                let bv = ry / (half_h * 2.0) + 0.5;
                if (0.0..1.0).contains(&bu) && (0.0..1.0).contains(&bv) {
                    if let Some(buf) = brand_rgba {
                        let bx = ((bu * brand_w as f32) as usize).min(brand_w as usize - 1);
                        let by = ((bv * brand_h as f32) as usize).min(brand_h as usize - 1);
                        let bi = (by * brand_w as usize + bx) * 4;
                        let ba = (buf[bi + 3] as f32 / 255.0) * uf.brand_opacity;
                        if ba > 0.004 {
                            let bc = [
                                buf[bi] as f32 / 255.0,
                                buf[bi + 1] as f32 / 255.0,
                                buf[bi + 2] as f32 / 255.0,
                            ];
                            let sheen_pos = uf.hold_progress * 2.2 - 0.6;
                            let sheen =
                                gauss((bu + bv * 0.45) - sheen_pos, 0.14) * uf.brand_sheen * 0.55;
                            let glow_boost = mul3(c_acc, uf.brand_glow * 0.16 * ba);
                            let lit = add3(add3(bc, glow_boost), mul3([1.0, 1.0, 1.0], sheen));
                            col = mix3(col, lit, ba);
                        }
                    }
                }
            }

            let idx = (py * w + px) * 4;
            out_rgba[idx] = (col[0].clamp(0.0, 1.0) * 255.0).round() as u8;
            out_rgba[idx + 1] = (col[1].clamp(0.0, 1.0) * 255.0).round() as u8;
            out_rgba[idx + 2] = (col[2].clamp(0.0, 1.0) * 255.0).round() as u8;
            out_rgba[idx + 3] = 255;
        }
    }
}
