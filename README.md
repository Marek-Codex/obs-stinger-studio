<div align="center">

![visitors](https://count.getloli.com/@Marek-Codex-obs-stinger-studio?name=Marek-Codex-obs-stinger-studio&theme=booru-lewd&padding=7&offset=0&align=top&scale=1&pixelated=1&darkmode=auto)

# OBS Stinger Studio

**Create custom, real-time GPU scene transitions right inside OBS Studio — no After Effects, no 150 MB `.webm` files, no external audio clips.**

[![Release](https://img.shields.io/github/v/release/Marek-Codex/obs-stinger-studio?color=3CA0FF&style=flat-square)](https://github.com/Marek-Codex/obs-stinger-studio/releases)
[![CI](https://img.shields.io/github/actions/workflow/status/Marek-Codex/obs-stinger-studio/ci.yml?branch=main&style=flat-square)](https://github.com/Marek-Codex/obs-stinger-studio/actions)
[![Platform](https://img.shields.io/badge/OBS%20Studio-33%2B%20(Windows%20x64)-17181C?style=flat-square&logo=obsstudio&logoColor=3CA0FF)](#installation)
[![License](https://img.shields.io/badge/license-MIT-A4A7AE?style=flat-square)](LICENSE)

</div>

---

## Why Stinger Studio?

Traditional video stingers are bulky, locked to one resolution/FPS, and force you back into After Effects every time you rebrand. **OBS Stinger Studio** renders every frame procedurally on your GPU through a small HDR pipeline (scene, bloom, lens streaks, grade), mixes synthesized stereo SFX in real time, and gives you a live editor right inside OBS that previews with the exact same renderer.

- **14 Procedural Transition Styles:** *Ribbon Slash*, *Blast Doors*, *Kinetic Chevrons*, *Cyber Tear*, *Liquid Wave*, *Geometric Iris*, *Venetian Slats*, *Whip Pan*, *Pixel Mosaic*, *Dry Brush*, *Shatter Glass*, *CRT Power Off*, *Ink Bloom*, and *Radial Radar*.
- **True 3-Phase Timing (`In → Hold → Out`):** Up to **`3000 ms`** total duration with configurable **`0–1000 ms` Logo Hold / Hang Time** so emblems stay crystal-clear over the invisible cut.
- **10 Stackable Effects:** **Motion Blur**, **Camera Punch**, **Glow**, **Lens Streaks**, **Sparks and Dust**, **Colour Fringing**, **Film Grain**, **Halftone**, **Glitch**, and **VHS**.
- **Studio Editor:** Presets and styles as thumbnails that play on hover, a timeline with draggable hold and cut plus the sound's waveform, preview between your own OBS scenes, slow motion, palettes, undo/redo and **Surprise me**.
- **Animated Logo, Live Google Fonts & Metallic Sheen:** PNG logo + tagline with **1,900+ live Google Fonts** (cached offline via built-in `winhttp.dll`, zero API key), installed Windows fonts, or local `.ttf`/`.otf` files, **5 tagline text styles** (*Chrome*, *Solid white*, *Accent*, *Accent gradient*, *Custom colour*), letter spacing, 7 animations, 5 **Emblem Frames**, and a diagonal **metallic light sheen** sweeping during the Hold plateau.
- **Built-in Procedural SFX Synth (or Custom `.wav`):** 9 stereo effects (*Air Whoosh*, *Sub Impact*, *Cyber Zap*, *VHS Static*, *Shutter Clack*, *Grunge Rumble*, *Soft Swish*, *CRT Zap*, *Glass Shatter*) synced directly to `hold_start` / `cut_point` / `hold_end`.
- **14 Curated Presets + Shareable `.json`:** Tiny 1 KB preset files, zero bloat (`Qt6::Core/Gui/Widgets` only — zero `Qt6Svg.dll`, zero `Qt6Network.dll`).

## Quick Start

1. **Install:** Download **the latest `obs-stinger-studio-…-windows-x64-installer.exe`** from [Releases](https://github.com/Marek-Codex/obs-stinger-studio/releases), close OBS Studio, and run it.
   - Or use the portable `.zip`: extract `obs-stinger-studio` (`obs-stinger-studio.dll` + `data\`) into `C:\ProgramData\obs-studio\plugins\` for standard Windows OBS, or into `<OBS root>\plugins\` for **Portable OBS (`portable_mode` / `--portable`)** *(which ignores `ProgramData`)*. If upgrading via ZIP from an older release, delete any legacy `obs-stinger-studio\bin\64bit\` folder after extracting.
2. **Add a Transition:** In OBS Studio's **Scene Transitions** dock, click **`+`** → **`Stinger Studio`**.
3. **Design It:** Click **`Open Stinger Studio Editor...`** in its Properties *(or open **`Tools → Stinger Studio`**)*.
4. Pick a starter preset, adjust style, effects, colours, logo and sound with the live preview, and click **Apply to OBS**.

## Curated Starter Presets

| Preset | Style | Highlight |
|---|---|---|
| **Plexus Smoke** | Ribbon Slash | Charcoal diagonal slash + `#3CA0FF` edge glow |
| **Cyber Tear** | Cyber Tear | Picture tears into blocks and re-forms + zap SFX |
| **VHS Rewind** | Whip Pan | Tracking bar, wobble, scanlines, snow, static hiss |
| **Grunge Emblem** | Dry Brush | Brush strokes paint the screen, then peel away + rumble |
| **Esports Crimson** | Ribbon Slash | Fast 4-layer crimson sweep + sub impact |
| **Blast Doors** | Blast Doors | Armoured doors slam, lock and blow open + clack |
| **Kinetic Chevrons** | Kinetic Chevrons | Forward-thrust arrow ribbons |
| **Liquid Curtain** | Liquid Wave | Glossy overlapping waves + soft swish |
| **Hex Aperture** | Geometric Iris | Machined blades close to a hexagon + spinning emblem |
| **Pixel Mosaic** | Pixel Mosaic | Lit tiles flip in a diagonal wave |
| **Shatter Strike** | Shatter Glass | Scene cracks on impact and bursts into glass, sound in sync |
| **CRT Shutdown** | CRT Power Off | Tube collapses to a line, then a dot + flyback zap |
| **Ink Bloom** | Ink Bloom | Pigment blooming through water + 550 ms logo hold |
| **Radar Lock** | Radial Radar | Tactical sweep wipe + HUD rings & tech brackets |

## Building from Source

```powershell
# Seed .deps\obs and .deps\qt6 (from sibling plugin workspace)
.\scripts\bootstrap-deps.ps1

# Run Rust tests + release build + CMake Ninja MSVC + PE audit + Inno Setup package
.\installer\package.ps1

# Install locally (close OBS first)
.\install.ps1
```

### Working on the look

`scripts\build-tool.ps1` runs the real shader, transition and editor outside OBS (after one full build):

```powershell
.\scripts\build-tool.ps1 sheet sheet.png all - "LIVE NOW"   # every preset as a contact sheet
.\scripts\build-tool.ps1 check                              # exact pass-through at both ends, invisible cut
.\scripts\build-tool.ps1 bench                              # GPU time per style at 1080p
.\scripts\build-tool.ps1 ui                                 # drives the editor and checks the result
```

GPU time at 1080p on an RTX 5060 Ti: about 1.6 to 5.4 ms per frame while a stinger is moving, 0.6 to 1.5 ms during the hold, nothing between transitions. Lower Motion Blur first if you need to save GPU.

## Architecture

```text
obs-stinger-studio
├── crates/stinger-core      # Pure-Rust recipes, presets, easing, SFX synth, WAV I/O
├── crates/obs-stinger-ffi   # C ABI staticlib bridge
├── include/stinger_ffi.h    # C header shared with C++17
├── data/effects/            # The libobs HLSL effect (stinger_studio.effect)
├── ui/                      # OBS transition, shared GPU renderer, Qt6 Studio editor
├── tools/                   # stinger_render: contact sheets, checks and GPU timings without OBS
└── installer/               # Inno Setup 6 + PE export/import audit packaging
```

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=Marek-Codex/obs-stinger-studio&type=Date)](https://star-history.com/#Marek-Codex/obs-stinger-studio&Date)

---

<div align="center"><sub>Built by <b>Marek (Plexus Forge)</b> · MIT License</sub></div>
