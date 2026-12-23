# Changelog

All notable changes to **OBS Stinger Studio** are documented in this file.

## [1.3.1] — 2026-12-23

### Changed & Fixed
- **Lazy & async startup:** Removed boot-time secondary D3D11 device creation (shader warm-up now runs only when opening the Stinger Studio Editor), moved stereo SFX synthesis and PNG logo decode/scaling onto a joined worker thread, and scheduled deferred single-style shader prep.
- **OBS Studio 33+ flattened packaging:** Switched ZIP/installer layout to `obs-stinger-studio\obs-stinger-studio.dll` + `data\` with safe legacy `bin\64bit\` cleanup on upgrade and portable OBS ZIP instructions in `README.md`.

## [1.3.0] — 2026-12-21

### Added
- **Live Google Fonts Picker (1,900+ fonts, zero API key, zero `Qt6Network.dll`):**
  - Fetches the live Google Fonts catalog asynchronously via Windows' built-in `winhttp.dll` with a 7-day disk cache in `%APPDATA%\obs-stinger-studio\fonts\`.
  - Includes live search, category filtering (*Featured Picks*, *All*, *Display*, *Sans Serif*, *Monospace*, *Serif*, *Handwriting*), and 20 curated streamer/cyberpunk/esports featured fonts available offline.
  - Clicking any Google Font downloads its `.ttf` once in the background, validates font headers, caches it atomically offline, registers it via `QFontDatabase`, and renders a live preview immediately.
- **Windows System Fonts & Local `.ttf` / `.otf` Files:** Segmented Plexus Forge font picker also lets you search all installed Windows fonts or pick a custom font file from disk.
- **Tagline Text Styles & Letter Spacing:** 5 fills (*Chrome*, *Solid white*, *Accent*, *Accent gradient*, *Custom colour*) plus `90–145%` letter spacing.
- **Portable Recipes:** `tagline_font`, `tagline_font_source`, `tagline_font_path`, `tagline_style`, `tagline_color`, and `tagline_spacing` are stored in `StingerRecipe` (fully backward compatible with older `.json` files), preserved across preset switches, and uncached Google Fonts auto-download when imported.
- **Hardened PE Audit:** Added `Qt6Network.dll` to the forbidden dependency list alongside `Qt6Svg.dll` and debug CRTs.

## [1.2.1] — 2026-12-21

### Fixed
- **Apply to OBS reverting to default stinger:** Opening the editor via *Properties for 'Stinger Studio'* left OBS's empty Properties dialog open behind it; closing/canceling that window later triggered OBS's `oldSettings` rollback and wiped `recipe_json` back to `{}`. The plugin now cleanly accepts the matching Properties dialog before opening the editor and on apply.
- **Settings persistence & immediate save:** `stinger_apply_recipe_to_source` now applies a fresh `obs_data_t` patch, logs the applied style and duration, verifies read-back, and calls `obs_frontend_save()` immediately so changes persist to the scene collection right away.
- **Integer slider JSON serialization:** Integer controls (`layers`, `hold_ms`) now serialize as exact JSON integers instead of floats.

## [1.2.0] — 2026-12-21

### Changed
- **All 14 styles rebuilt.** Real materials, lighting and layered motion instead of flat shapes, drawn through an HDR pipeline with multi-level bloom, lens streaks and a filmic highlight roll-off. The first and last frames match your scenes exactly.
- **Studio editor redesigned.** The preview now runs the same renderer as the live transition. Presets and styles are thumbnails that play on hover, controls that a style ignores are hidden, and presets no longer erase your logo or tagline.
- Logo entrances use springs timed in seconds, *Back* and *Elastic* easing really overshoot, and logos render sharp on 4K canvases.
- *Glass Shatter* follows the picture with the shatter style: it hits on the first crack and again when the cover bursts.
- Presets retuned. Saved stingers and `.json` files from earlier versions still load, with the new look.
- GPU cost is higher than the old single pass; see the README for timings.

### Added
- **Motion Blur** and **Camera Punch** effects (10 in total).
- Timeline with draggable hold edges and cut marker, and the sound's waveform.
- Preview between your own OBS scenes, slow motion, synced sound, palettes, live colour picking, undo/redo, **Surprise me**, and a sample logo that only shows in the preview.
- The editor warns before closing or switching transitions with changes that have not been applied.
- `scripts\build-tool.ps1`: renders, checks and times everything without OBS.

### Fixed
- If the shader cannot load, viewers now get a clean cut instead of a black screen.
- Styles compile in the background when OBS starts, so the first transition does not stall.

## [1.1.0] — 2026-12-21

### Fixed
- **Critical OBS Transition Registration Bug:** Removed `OBS_SOURCE_AUDIO` from `info.output_flags` on `OBS_SOURCE_TYPE_TRANSITION` (`libobs` automatically injects `OBS_SOURCE_COMPOSITE` and rejects `OBS_SOURCE_AUDIO`, which blocked `Stinger Studio` from appearing in **Scene Transitions → `+`**). `audio_render` continues to run automatically for composite transitions.
- Added `video_get_color_space` callback delegating to `obs_transition_video_get_color_space`.

### Added
- **True 3-Phase Broadcast Timing (`In → Hold → Out`):** Duration expanded up to **`3000 ms`** (`300–3000 ms`) with configurable **Logo Hold / Hang Time** (`0–1000 ms`, default `350 ms`, `500–550 ms` on atmospheric logo presets). Logos stay locked at 100% clarity across the entire Hold plateau while Scene A swaps invisibly to Scene B.
- **4 New GPU Transition Styles (14 total):** *Shatter Glass* (Voronoi cellular burst), *CRT Power Off* (phosphor collapse beam), *Ink Bloom* (6-seed organic splatter), and *Radial Radar* (sweep wipe + HUD rings).
- **3 New Stackable FX Modifiers (8 total):** *Anamorphic Lens Flare*, *Tech Halftone Grid*, and *Ember Sparks*.
- **Brand Emblem Frames & Metallic Sheen:** 5 frame styles (*None*, *Minimal Line*, *Tech Brackets*, *Glow Halo*, *Pulse Ring*) plus diagonal metallic sheen sweeping across your logo during the Hold plateau.
- **2.5D Polish:** Cast drop shadows behind moving edges and 5-tap directional motion blur on *Whip Pan*.
- **2 New Synth SFX Engines (9 total):** *CRT Zap* (collapsing flyback whine + power snap) and *Glass Shatter* (crystalline chimes + impact thump). *Shutter Clack* impacts now snap directly to `hold_start` and `hold_end`.
- **4 New Starter Presets (14 total):** *Shatter Strike*, *CRT Shutdown*, *Ink Bloom*, and *Radar Lock* (plus refined durations, hold times & FX on all 10 existing presets).
- **Upgraded Studio Editor:** `480×270` live preview, live `IN / HOLD / OUT` phase pill, translucent blue Hold plateau highlight band on the timeline scrubber, and packed `float4` shader uniforms.

## [1.0.0] — 2026-12-21

### Added
- **Real-time GPU procedural stinger transition** (`plexus_stinger_studio`) powered by a single-pass libobs HLSL `.effect` shader (`data/effects/stinger_studio.effect`).
- **10 transition styles:** *Ribbon Slash*, *Blast Doors*, *Kinetic Chevrons*, *Cyber Tear*, *Liquid Wave*, *Geometric Iris*, *Venetian Slats*, *Whip Pan + Flash*, *Pixel Mosaic*, and *Grunge Matte*.
- **5 stackable real-time FX modifiers:** *Glitch & Tear*, *VHS Distortion* (tracking bar, wobble, scanlines, snow), *Chromatic RGB Split*, *Grunge Grain & Vignette*, and *Edge Glow / Peak Cut Flash*.
- **Animated Brand Layer:** Optional PNG logo + custom tagline composited with 7 animations (*None*, *Pop*, *Slide*, *Spin*, *Glitch In*, *Fade Pulse*, *Zoom Impact*) and configurable scale/glow.
- **Built-in Procedural SFX Synthesizer:** Pure-Rust stereo DSP generating 7 broadcast effects (*Air Whoosh*, *Sub Impact*, *Cyber Zap*, *VHS Static*, *Shutter Clack*, *Grunge Rumble*, *Soft Swish*) timed to the transition cut point, plus custom `.wav` loading (PCM16/24/float32 with resampling) and non-blocking `try_to_lock` mixing in `audio_render`.
- **10 Curated Starter Presets** & shareable `.json` import/export.
- **Plexus Forge "Smoke" Qt6 Live-Preview Studio Editor** (`Tools → Stinger Studio` & transition Properties button) with 60 fps live preview, scrubbable cut-point timeline, **Preview SFX** button, and instant **Apply to OBS**.
- **Packaging:** Portable ZIP, Inno Setup 6 installer, `SHA256SUMS.txt`, PE export/import audit (`10/10` OBS exports, `0` forbidden DLLs including `Qt6Svg.dll`), and CI workflow.
