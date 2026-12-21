//! Fast CPU preview renderer mirroring `data/effects/stinger_studio.effect` for the Studio Editor.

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
    // Stylized "GAMEPLAY" dark teal/emerald grid frame with horizon glow.
    let mut c = mix3([0.05, 0.10, 0.16], [0.09, 0.24, 0.32], v);
    let horizon = (-((v - 0.62) / 0.10).powi(2)).exp();
    c = add3(c, mul3([0.06, 0.42, 0.48], horizon * 0.55));
    let gx = ((u * 12.0).fract() - 0.5).abs();
    let gy = ((v * 7.0).fract() - 0.5).abs();
    if v > 0.62 && (gx > 0.47 || gy > 0.46) {
        c = add3(c, [0.05, 0.28, 0.34]);
    }
    // Crisp mock HUD badge in top-left corner.
    if u > 0.05 && u < 0.26 && v > 0.08 && v < 0.18 {
        c = mix3(c, [0.10, 0.62, 0.55], 0.65);
    }
    // Mock crosshair center glow.
    let dx = u - 0.5;
    let dy = v - 0.48;
    if dx * dx + dy * dy < 0.0012 {
        c = add3(c, [0.25, 0.70, 0.85]);
    }
    c
}

fn sample_mock_scene_b(u: f32, v: f32) -> [f32; 3] {
    // Stylized "JUST CHATTING" warm violet/indigo studio backdrop.
    let mut c = mix3([0.11, 0.07, 0.18], [0.24, 0.12, 0.28], u * 0.6 + v * 0.4);
    let bokeh1 = (-(((u - 0.25).powi(2) + (v - 0.35).powi(2)) / 0.055)).exp();
    let bokeh2 = (-(((u - 0.78).powi(2) + (v - 0.64).powi(2)) / 0.075)).exp();
    c = add3(c, mul3([0.55, 0.22, 0.75], bokeh1 * 0.38));
    c = add3(c, mul3([0.92, 0.45, 0.32], bokeh2 * 0.32));
    // Mock chat panel on right side.
    if u > 0.72 && u < 0.95 && v > 0.10 && v < 0.88 {
        c = mix3(c, [0.07, 0.05, 0.11], 0.72);
        let row = (v * 14.0).fract();
        if row > 0.25 && row < 0.58 && u > 0.75 && u < 0.91 {
            c = add3(c, [0.16, 0.10, 0.22]);
        }
    }
    // Mock facecam badge in bottom-left.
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

/// Evaluates the stinger cover mask `(cover_alpha, layer_color_index, edge_glow)`.
fn eval_style(u: f32, v: f32, uf: &FrameUniforms, aspect: f32) -> (f32, f32, f32) {
    let ca = uf.angle_rad.cos();
    let sa = uf.angle_rad.sin();
    let cx = u - 0.5;
    let cy = v - 0.5;
    let rot_p = cx * ca + cy * sa + 0.5;
    let soft = 0.015 + uf.softness * 0.18;
    let n_layers = uf.layers.clamp(1, 5) as f32;
    let t = uf.t_raw;
    let cp = uf.cut_point;

    // Symmetric progress: 0 -> 1 covering at cp, then 1 -> 0 revealing.
    let phase_in = (t / cp).clamp(0.0, 1.0);
    let phase_out = ((t - cp) / (1.0 - cp)).clamp(0.0, 1.0);
    let is_in = t <= cp;

    let mut cover = 0.0_f32;
    let mut layer_idx = 0.0_f32;
    let mut edge = 0.0_f32;

    match uf.style_id {
        // 0: Ribbon Slash
        0 => {
            for li in 0..uf.layers.clamp(1, 5) {
                let lf = li as f32 / n_layers;
                let stagger = lf * 0.24;
                let head = if is_in {
                    ((phase_in - stagger) / (1.0 - stagger * 0.5).max(0.25)).clamp(0.0, 1.25) * 1.45
                        - 0.22
                } else {
                    1.28
                };
                let tail = if is_in {
                    -0.35
                } else {
                    ((phase_out - stagger * 0.8) / (1.0 - stagger * 0.4).max(0.25)).clamp(0.0, 1.25)
                        * 1.55
                        - 0.22
                };
                let m = smoothstep(tail - soft, tail + soft, rot_p)
                    * (1.0 - smoothstep(head - soft, head + soft, rot_p));
                if m > cover {
                    cover = m;
                    layer_idx = lf;
                }
                let e_head = (-((rot_p - head) / (0.025 + soft * 0.4)).powi(2)).exp();
                let e_tail = (-((rot_p - tail) / (0.025 + soft * 0.4)).powi(2)).exp();
                edge = edge.max((e_head + e_tail) * uf.fx_env.max(0.2));
            }
        }
        // 1: Blast Doors
        1 => {
            let dist = cx.abs() * 2.0;
            let amt = uf.fx_env;
            let thresh = 1.0 - amt * 1.08;
            cover = smoothstep(thresh - soft, thresh + soft, dist);
            layer_idx = if dist > thresh + 0.14 { 0.0 } else { 0.65 };
            edge = (-((dist - thresh) / (0.03 + soft * 0.35)).powi(2)).exp() * (amt * 1.1).min(1.0);
        }
        // 2: Kinetic Chevrons
        2 => {
            let chev = rot_p + (cy.abs() * 0.65);
            for li in 0..uf.layers.clamp(1, 5) {
                let lf = li as f32 / n_layers;
                let stagger = lf * 0.22;
                let head = if is_in {
                    ((phase_in - stagger) / 0.80).clamp(0.0, 1.3) * 1.65 - 0.18
                } else {
                    1.65
                };
                let tail = if is_in {
                    -0.25
                } else {
                    ((phase_out - stagger * 0.7) / 0.80).clamp(0.0, 1.3) * 1.75 - 0.18
                };
                let m = smoothstep(tail - soft, tail + soft, chev)
                    * (1.0 - smoothstep(head - soft, head + soft, chev));
                if m > cover {
                    cover = m;
                    layer_idx = lf;
                }
                let e = (-((chev - head) / 0.032).powi(2)).exp()
                    + (-((chev - tail) / 0.032).powi(2)).exp();
                edge = edge.max(e * uf.fx_env.max(0.15));
            }
        }
        // 3: Cyber Tear
        3 => {
            let band = (v * (10.0 + n_layers * 4.0)).floor();
            let j = hash2(band, (t * 18.0).floor()) - 0.5;
            let amt = uf.fx_env;
            let thresh = 1.0 - amt * 1.35 + j * 0.55;
            cover = smoothstep(
                thresh - soft * 0.4,
                thresh + soft * 0.4,
                cx.abs() * 2.0 + 0.05,
            )
            .max(smoothstep(0.62, 0.94, amt));
            layer_idx = hash2(band, 3.7);
            edge = (-((cx.abs() * 2.0 - thresh) / 0.04).powi(2)).exp() * amt;
        }
        // 4: Liquid Wave
        4 => {
            let wave = (v * (6.0 + n_layers * 1.5) + t * 5.0).sin() * 0.08
                + (v * 13.0 - t * 3.5).cos() * 0.035;
            let p = rot_p + wave;
            let head = if is_in { phase_in * 1.38 - 0.18 } else { 1.38 };
            let tail = if is_in {
                -0.25
            } else {
                phase_out * 1.45 - 0.18
            };
            cover = smoothstep(tail - soft, tail + soft, p)
                * (1.0 - smoothstep(head - soft, head + soft, p));
            layer_idx = smoothstep(0.0, 0.35, (p - tail).min(head - p));
            edge = ((-((p - head) / (0.03 + soft * 0.4)).powi(2)).exp()
                + (-((p - tail) / (0.03 + soft * 0.4)).powi(2)).exp())
                * uf.fx_env.max(0.2);
        }
        // 5: Geometric Iris
        5 => {
            let d = polygon_sdf(cx * aspect, cy, uf.iris_sides);
            let max_r = (0.5 * aspect).hypot(0.5) + 0.15;
            let r_open = (1.0 - uf.fx_env) * max_r;
            cover = smoothstep(r_open - soft, r_open + soft, d);
            layer_idx = if d > r_open + 0.12 { 0.0 } else { 0.65 };
            edge = (-((d - r_open) / (0.03 + soft * 0.3)).powi(2)).exp() * uf.fx_env;
        }
        // 6: Venetian Slats
        6 => {
            let slats = 4.0 + n_layers * 2.0;
            let local = (v * slats).fract();
            let amt = uf.fx_env;
            let slat_fill = amt * 1.08;
            let d = (local - 0.5).abs() * 2.0;
            cover = 1.0 - smoothstep(slat_fill - soft * 0.5, slat_fill + soft * 0.5, d);
            layer_idx = ((v * slats).floor() % 3.0) * 0.35;
            edge = (-((d - slat_fill) / 0.08).powi(2)).exp() * amt;
        }
        // 7: Whip Pan + Flash Curtain
        7 => {
            let amt = uf.fx_env;
            cover = smoothstep(0.18, 0.90, amt);
            layer_idx = ((u * 0.6 + v * 0.4).clamp(0.0, 1.0)) * 0.65;
            edge = (-((t - cp) / 0.16).powi(2)).exp();
        }
        // 8: Pixel Mosaic
        8 => {
            let cols = 16.0 + n_layers * 4.0;
            let rows = (cols / aspect).max(6.0);
            let cell_x = (u * cols).floor() / cols;
            let cell_y = (v * rows).floor() / rows;
            let n = hash2(cell_x * 17.0, cell_y * 31.0);
            let amt = uf.fx_env;
            let thresh = n * 0.72 + cell_x * 0.28;
            cover = smoothstep(thresh - 0.06, thresh + 0.06, amt * 1.25);
            layer_idx = n;
            edge = (-((amt * 1.25 - thresh) / 0.08).powi(2)).exp() * amt * 0.85;
        }
        // 9: Grunge Matte
        _ => {
            let n = fbm3(u * 4.8 + 1.3, v * 4.8 + 2.7);
            let vig = ((cx * cx + cy * cy) * 1.8).clamp(0.0, 1.0);
            let amt = uf.fx_env;
            let val = n * 0.68 + vig * 0.32;
            cover = smoothstep(1.0 - amt * 1.45 - soft, 1.0 - amt * 1.45 + soft, val)
                .max(smoothstep(0.75, 0.98, amt));
            layer_idx = n;
            edge = (-((val - (1.0 - amt * 1.45)) / 0.08).powi(2)).exp() * amt * 0.7;
        }
    }

    (
        cover.clamp(0.0, 1.0),
        layer_idx.clamp(0.0, 1.0),
        edge.clamp(0.0, 1.0),
    )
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

    let uf = FrameUniforms::compute(recipe, t_raw);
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

    // VHS tracking bar position sweeping down the screen.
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
            + (-((v - vhs_bar_y) / 0.06).powi(2)).exp() * 0.032)
            * uf.fx_vhs
            * uf.fx_env;
        let scanline = 1.0 - (0.22 * uf.fx_vhs * uf.fx_env * if py % 2 == 0 { 1.0 } else { 0.0 });
        let ca_off = 0.018 * uf.fx_chromatic * uf.fx_env;

        for px in 0..w {
            let u = (px as f32 + 0.5) / w as f32;
            let su = (u + row_tear + vhs_wobble).clamp(0.0, 1.0);

            // Base Scene A or B with chromatic RGB split.
            let sample_scene = |sx: f32, sy: f32| {
                if show_b {
                    sample_mock_scene_b(sx, sy)
                } else {
                    sample_mock_scene_a(sx, sy)
                }
            };
            let mut col = if ca_off > 0.0005 {
                let cr = sample_scene((su + ca_off).clamp(0.0, 1.0), v)[0];
                let cg = sample_scene(su, v)[1];
                let cb = sample_scene((su - ca_off).clamp(0.0, 1.0), v)[2];
                [cr, cg, cb]
            } else {
                sample_scene(su, v)
            };

            // Evaluate procedural stinger cover layer.
            let (cover, layer_idx, edge_glow) = eval_style(u, v, &uf, aspect);
            if cover > 0.001 {
                let mut layer_col = mix3(c_pri, c_sec, layer_idx * 0.85);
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

            // Neon edge glow + cut flash.
            if edge_glow > 0.002 && uf.fx_glow > 0.002 {
                col = add3(col, mul3(c_acc, edge_glow * uf.fx_glow * 0.85));
            }
            if uf.cut_flash > 0.005 && uf.fx_glow > 0.05 {
                col = add3(col, mul3(c_acc, uf.cut_flash * uf.fx_glow * 0.22));
            }

            // VHS scanlines & static snow.
            if uf.fx_vhs > 0.01 && uf.fx_env > 0.01 {
                col = mul3(col, scanline);
                let bar = (-((v - vhs_bar_y) / 0.032).powi(2)).exp();
                let snow = hash2(u * 400.0 + uf.t_raw * 173.0, v * 240.0 + uf.t_raw * 91.0);
                col = add3(
                    col,
                    mul3(
                        [0.85, 0.90, 1.0],
                        (bar * snow * 0.55 + snow * 0.07) * uf.fx_vhs * uf.fx_env,
                    ),
                );
            }

            // Centered animated logo/tagline overlay.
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
                            let glow_boost = mul3(c_acc, uf.brand_glow * 0.14 * ba);
                            col = mix3(col, add3(bc, glow_boost), ba);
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
