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

Traditional video stingers are bulky, locked to one resolution/FPS, and force you back into After Effects every time you rebrand. **OBS Stinger Studio** renders every frame procedurally on your GPU in a single shader pass (`< 1 ms`), mixes synthesized stereo SFX in real time, and gives you a live 60 fps **Plexus Forge** editor right inside OBS.

- **10 Procedural Transition Styles:** *Ribbon Slash*, *Blast Doors*, *Kinetic Chevrons*, *Cyber Tear*, *Liquid Wave*, *Geometric Iris*, *Venetian Slats*, *Whip Pan + Flash*, *Pixel Mosaic*, and *Grunge Matte*.
- **5 Stackable Visual FX Modifiers:** Combine **Glitch & Tear**, **VHS Distortion** (tracking bar, tape wobble, scanlines, snow), **Chromatic RGB Split**, **Grunge Grain & Vignette**, and **Edge Glow / Cut Flash** freely.
- **Animated Logo & Tagline:** Drop in any PNG logo and/or tagline with 7 animations (*Pop*, *Slide*, *Spin*, *Glitch In*, *Fade Pulse*, *Zoom Impact*) timed automatically around your cut point.
- **Built-in Procedural SFX Synth (or Custom `.wav`):** Generates stereo *Air Whoosh*, *Sub Impact*, *Cyber Zap*, *VHS Static*, *Shutter Clack*, *Grunge Rumble*, and *Soft Swish* synchronized to your transition duration — zero external files needed.
- **Shareable `.json` Presets:** Tiny 1 KB preset files with 10 curated starter themes built in.
- **Zero Bloat:** Pure Rust core + C++17 libobs + Qt6 (`Core`/`Gui`/`Widgets` only — zero `Qt6Svg.dll`).

## Quick Start

1. **Install:** Download **`obs-stinger-studio-1.0.0-windows-x64-installer.exe`** from [Releases](https://github.com/Marek-Codex/obs-stinger-studio/releases), close OBS Studio, and run it *(or extract the portable zip to `C:\ProgramData\obs-studio\plugins\`)*.
2. **Add a Transition:** In OBS Studio's **Scene Transitions** dock, click **`+`** → **`Stinger Studio`**.
3. **Design It:** Click **`Open Stinger Studio Editor...`** in its Properties *(or open **`Tools → Stinger Studio`**)*.
4. Pick a starter preset, tweak styles/FX/colors/logo/SFX with live 60 fps preview, and click **Apply to OBS**.

## Curated Starter Presets

| Preset | Style | Highlight |
|---|---|---|
| **Plexus Smoke** | Ribbon Slash | Charcoal diagonal slash + `#3CA0FF` edge glow |
| **Cyber Tear** | Cyber Tear | Block tear + chromatic split + zap SFX |
| **VHS Rewind** | Whip Pan | Tracking bar, wobble, scanlines, snow, static hiss |
| **Grunge Emblem** | Grunge Matte | Dark FBM matte fading in with your logo & rumble |
| **Esports Crimson** | Ribbon Slash | Fast 4-layer crimson sweep + sub impact |
| **Blast Doors** | Blast Doors | Interlocking bulkheads + mechanical clack |
| **Kinetic Chevrons** | Kinetic Chevrons | Forward-thrust arrow ribbons |
| **Liquid Curtain** | Liquid Wave | Organic layered waves + soft swish |
| **Hex Aperture** | Geometric Iris | Hexagonal iris pop + spinning emblem |
| **Pixel Mosaic** | Pixel Mosaic | Retro block reveal + chromatic flash |

## Building from Source

```powershell
# Seed .deps\obs and .deps\qt6 (from sibling plugin workspace)
.\scripts\bootstrap-deps.ps1

# Run Rust tests + release build + CMake Ninja MSVC + PE audit + Inno Setup package
.\installer\package.ps1

# Install locally (close OBS first)
.\install.ps1
```

## Architecture

```text
obs-stinger-studio
├── crates/stinger-core      # Pure-Rust recipes, presets, easing, SFX synth, WAV I/O, CPU preview
├── crates/obs-stinger-ffi   # C ABI staticlib bridge
├── include/stinger_ffi.h    # C header shared with C++17
├── data/effects/            # Single-pass libobs HLSL shader (stinger_studio.effect)
├── ui/                      # OBS transition + Plexus Forge Qt6 Studio Editor
└── installer/               # Inno Setup 6 + PE export/import audit packaging
```

## Star History

[![Star History Chart](https://api.star-history.com/svg?repos=Marek-Codex/obs-stinger-studio&type=Date)](https://star-history.com/#Marek-Codex/obs-stinger-studio&Date)

---

<div align="center"><sub>Built by <b>Marek (Plexus Forge)</b> · MIT License</sub></div>
