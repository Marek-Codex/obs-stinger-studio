//! Recipe schema, clamping, color conversion, and JSON serialization for Stinger Studio.

use serde::{Deserialize, Serialize};

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum TransitionStyle {
    #[default]
    RibbonSlash = 0,
    BlastDoors = 1,
    KineticChevrons = 2,
    CyberTear = 3,
    LiquidWave = 4,
    GeometricIris = 5,
    VenetianSlats = 6,
    WhipPan = 7,
    PixelMosaic = 8,
    GrungeMatte = 9,
    ShatterGlass = 10,
    CrtPowerOff = 11,
    InkBloom = 12,
    RadialRadar = 13,
}

impl TransitionStyle {
    pub const ALL: [Self; 14] = [
        Self::RibbonSlash,
        Self::BlastDoors,
        Self::KineticChevrons,
        Self::CyberTear,
        Self::LiquidWave,
        Self::GeometricIris,
        Self::VenetianSlats,
        Self::WhipPan,
        Self::PixelMosaic,
        Self::GrungeMatte,
        Self::ShatterGlass,
        Self::CrtPowerOff,
        Self::InkBloom,
        Self::RadialRadar,
    ];

    pub fn id(self) -> u32 {
        self as u32
    }

    pub fn label(self) -> &'static str {
        match self {
            Self::RibbonSlash => "Ribbon Slash",
            Self::BlastDoors => "Blast Doors",
            Self::KineticChevrons => "Kinetic Chevrons",
            Self::CyberTear => "Cyber Tear",
            Self::LiquidWave => "Liquid Wave",
            Self::GeometricIris => "Geometric Iris",
            Self::VenetianSlats => "Venetian Slats",
            Self::WhipPan => "Whip Pan",
            Self::PixelMosaic => "Pixel Mosaic",
            Self::GrungeMatte => "Grunge Matte",
            Self::ShatterGlass => "Shatter Glass",
            Self::CrtPowerOff => "CRT Power Off",
            Self::InkBloom => "Ink Bloom",
            Self::RadialRadar => "Radial Radar",
        }
    }

    pub fn from_id(id: u32) -> Self {
        Self::ALL.get(id as usize).copied().unwrap_or_default()
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum EasingCurve {
    #[default]
    SnappyExpo = 0,
    BackOvershoot = 1,
    SmoothCubic = 2,
    Elastic = 3,
    Linear = 4,
}

impl EasingCurve {
    pub fn id(self) -> u32 {
        self as u32
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum LogoAnim {
    None = 0,
    #[default]
    Pop = 1,
    Slide = 2,
    Spin = 3,
    GlitchIn = 4,
    FadePulse = 5,
    ZoomImpact = 6,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum BrandFrame {
    #[default]
    None = 0,
    MinimalLine = 1,
    TechBrackets = 2,
    GlowHalo = 3,
    PulseRing = 4,
}

impl BrandFrame {
    pub fn id(self) -> u32 {
        self as u32
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum SfxKind {
    None = 0,
    #[default]
    AirWhoosh = 1,
    SubImpact = 2,
    CyberZap = 3,
    VhsStatic = 4,
    ShutterClack = 5,
    GrungeRumble = 6,
    SoftSwish = 7,
    CrtZap = 8,
    GlassShatter = 9,
    CustomWav = 10,
}

impl SfxKind {
    pub const SYNTH_KINDS: [Self; 9] = [
        Self::AirWhoosh,
        Self::SubImpact,
        Self::CyberZap,
        Self::VhsStatic,
        Self::ShutterClack,
        Self::GrungeRumble,
        Self::SoftSwish,
        Self::CrtZap,
        Self::GlassShatter,
    ];
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum AudioFadeMode {
    #[default]
    Crossfade = 0,
    FadeOutFadeIn = 1,
    CutAtPeak = 2,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum TaglineFontSource {
    #[default]
    System = 0,
    Google = 1,
    File = 2,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize, Default)]
#[serde(rename_all = "snake_case")]
pub enum TaglineStyle {
    #[default]
    Chrome = 0,
    SolidWhite = 1,
    Accent = 2,
    AccentGradient = 3,
    Custom = 4,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct StingerRecipe {
    pub schema_version: u32,
    pub style: TransitionStyle,
    pub easing: EasingCurve,
    pub primary_color: String,
    pub secondary_color: String,
    pub accent_color: String,
    pub angle_deg: f32,
    pub layers: u32,
    pub softness: f32,
    pub cut_point: f32,
    pub iris_sides: u32,
    pub hold_ms: u32,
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
    pub logo_path: String,
    pub logo_scale: f32,
    pub logo_anim: LogoAnim,
    pub logo_glow: f32,
    pub logo_sheen: f32,
    pub brand_frame: BrandFrame,
    pub tagline: String,
    pub tagline_font: String,
    pub tagline_font_source: TaglineFontSource,
    pub tagline_font_path: String,
    pub tagline_style: TaglineStyle,
    pub tagline_color: String,
    pub tagline_spacing: f32,
    pub sfx_kind: SfxKind,
    pub sfx_custom_wav_path: String,
    pub sfx_volume_db: f32,
    pub sfx_pitch: f32,
    pub audio_fade_mode: AudioFadeMode,
    pub recommended_duration_ms: u32,
}

impl Default for StingerRecipe {
    fn default() -> Self {
        Self {
            schema_version: 3,
            style: TransitionStyle::RibbonSlash,
            easing: EasingCurve::SnappyExpo,
            primary_color: "#0B0C0E".to_string(),
            secondary_color: "#17181C".to_string(),
            accent_color: "#3CA0FF".to_string(),
            angle_deg: 24.0,
            layers: 3,
            softness: 0.08,
            cut_point: 0.50,
            iris_sides: 6,
            hold_ms: 350,
            fx_glitch: 0.0,
            fx_vhs: 0.0,
            fx_chromatic: 0.16,
            fx_grunge: 0.14,
            fx_glow: 0.72,
            fx_anamorphic: 0.30,
            fx_halftone: 0.12,
            fx_particles: 0.28,
            fx_motion_blur: 0.60,
            fx_camera: 0.50,
            logo_path: String::new(),
            logo_scale: 0.44,
            logo_anim: LogoAnim::Pop,
            logo_glow: 0.60,
            logo_sheen: 0.65,
            brand_frame: BrandFrame::None,
            tagline: String::new(),
            tagline_font: String::new(),
            tagline_font_source: TaglineFontSource::System,
            tagline_font_path: String::new(),
            tagline_style: TaglineStyle::Chrome,
            tagline_color: "#FFFFFF".to_string(),
            tagline_spacing: 104.0,
            sfx_kind: SfxKind::AirWhoosh,
            sfx_custom_wav_path: String::new(),
            sfx_volume_db: -6.0,
            sfx_pitch: 1.0,
            audio_fade_mode: AudioFadeMode::Crossfade,
            recommended_duration_ms: 1400,
        }
    }
}

fn clamp_unit(v: f32) -> f32 {
    if v.is_finite() {
        v.clamp(0.0, 1.0)
    } else {
        0.0
    }
}

pub fn normalize_hex_color(raw: &str, fallback: &str) -> String {
    let trimmed = raw.trim().trim_start_matches('#');
    if trimmed.len() == 6 && trimmed.bytes().all(|b| b.is_ascii_hexdigit()) {
        format!("#{}", trimmed.to_ascii_uppercase())
    } else {
        fallback.to_string()
    }
}

/// Parses `#RRGGBB` into normalized `[r, g, b, 1.0]` floats in `0.0..=1.0`.
pub fn hex_to_rgba(raw: &str, fallback: [f32; 4]) -> [f32; 4] {
    let s = raw.trim().trim_start_matches('#');
    if s.len() != 6 || !s.bytes().all(|b| b.is_ascii_hexdigit()) {
        return fallback;
    }
    let r = u8::from_str_radix(&s[0..2], 16).unwrap_or(0) as f32 / 255.0;
    let g = u8::from_str_radix(&s[2..4], 16).unwrap_or(0) as f32 / 255.0;
    let b = u8::from_str_radix(&s[4..6], 16).unwrap_or(0) as f32 / 255.0;
    [r, g, b, 1.0]
}

fn sanitize_iris_sides(sides: u32) -> u32 {
    match sides {
        0 | 3 | 4 | 6 | 8 => sides,
        s if s < 2 => 0,
        2 => 3,
        5 => 6,
        _ => 8,
    }
}

impl StingerRecipe {
    pub fn sanitized(&self) -> Self {
        let mut r = self.clone();
        r.schema_version = 3;
        r.primary_color = normalize_hex_color(&r.primary_color, "#0B0C0E");
        r.secondary_color = normalize_hex_color(&r.secondary_color, "#17181C");
        r.accent_color = normalize_hex_color(&r.accent_color, "#3CA0FF");
        r.angle_deg = if r.angle_deg.is_finite() {
            r.angle_deg.clamp(0.0, 360.0)
        } else {
            24.0
        };
        r.layers = r.layers.clamp(1, 5);
        r.softness = clamp_unit(r.softness);
        r.cut_point = if r.cut_point.is_finite() {
            r.cut_point.clamp(0.25, 0.75)
        } else {
            0.50
        };
        r.iris_sides = sanitize_iris_sides(r.iris_sides);
        r.hold_ms = r.hold_ms.clamp(0, 1000);
        r.fx_glitch = clamp_unit(r.fx_glitch);
        r.fx_vhs = clamp_unit(r.fx_vhs);
        r.fx_chromatic = clamp_unit(r.fx_chromatic);
        r.fx_grunge = clamp_unit(r.fx_grunge);
        r.fx_glow = clamp_unit(r.fx_glow);
        r.fx_anamorphic = clamp_unit(r.fx_anamorphic);
        r.fx_halftone = clamp_unit(r.fx_halftone);
        r.fx_particles = clamp_unit(r.fx_particles);
        r.fx_motion_blur = clamp_unit(r.fx_motion_blur);
        r.fx_camera = clamp_unit(r.fx_camera);
        r.logo_scale = if r.logo_scale.is_finite() {
            r.logo_scale.clamp(0.15, 0.90)
        } else {
            0.44
        };
        r.logo_glow = clamp_unit(r.logo_glow);
        r.logo_sheen = clamp_unit(r.logo_sheen);
        r.sfx_volume_db = if r.sfx_volume_db.is_finite() {
            r.sfx_volume_db.clamp(-30.0, 0.0)
        } else {
            -6.0
        };
        r.sfx_pitch = if r.sfx_pitch.is_finite() {
            r.sfx_pitch.clamp(0.6, 1.6)
        } else {
            1.0
        };
        r.recommended_duration_ms = r.recommended_duration_ms.clamp(300, 3000);
        if r.tagline.len() > 80 {
            let mut end = 80;
            while !r.tagline.is_char_boundary(end) {
                end -= 1;
            }
            r.tagline.truncate(end);
        }
        r.tagline_font = r.tagline_font.trim().to_string();
        if r.tagline_font.len() > 80 {
            let mut end = 80;
            while !r.tagline_font.is_char_boundary(end) {
                end -= 1;
            }
            r.tagline_font.truncate(end);
        }
        r.tagline_font_path = r.tagline_font_path.trim().to_string();
        r.tagline_color = normalize_hex_color(&r.tagline_color, "#FFFFFF");
        r.tagline_spacing = if r.tagline_spacing.is_finite() {
            r.tagline_spacing.clamp(90.0, 145.0)
        } else {
            104.0
        };
        r
    }

    pub fn from_json_lossy(json: &str) -> Self {
        serde_json::from_str::<StingerRecipe>(json)
            .unwrap_or_default()
            .sanitized()
    }

    pub fn to_json(&self) -> String {
        serde_json::to_string_pretty(&self.sanitized()).unwrap_or_else(|_| "{}".to_string())
    }
}
