# Changelog

All notable changes to **OBS Stinger Studio** are documented in this file.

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
