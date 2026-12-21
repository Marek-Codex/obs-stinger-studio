# Changelog

All notable changes to **OBS Stinger Studio** are documented in this file.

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
