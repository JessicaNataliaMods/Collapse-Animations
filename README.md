# Collapse Animations (GTA San Andreas)

ASI plugin for GTA San Andreas (1.0 US) that plays directional gunshot collapse animations from a native `ANP3` IFP (`Collapse_Animations.ifp`).

## Features
- Native `CAnimManager::BlendAnimation` playback (preserves game blending, facial/toe bones, and ground/world collision).
- Directional fall selection (`back`, `fwd`, `left`, `right`) based on shooter angle and hit body part.
- Triggers only on gunshot deaths outside vehicles (skips drivers, passengers, falls, explosions, fire, drowning, and car hits by default).
- Configurable via `CollapseAnimations.ini` (including optional `EnableCJ=1` toggle for CJ).

## Requirements
- GTA San Andreas 1.0 US
- Visual Studio with MSVC Win32 toolset and [Plugin-SDK](https://github.com/DK22Pac/plugin-sdk) (`PLUGIN_SDK_DIR`)

## Building
1. Run `build.bat` to compile `bin/CollapseAnimations.asi`.
2. Copy `bin/CollapseAnimations.asi`, `Collapse_Animations.ifp`, `Collapse_Animations.txt`, and `CollapseAnimations.ini` into your GTA San Andreas directory or ModLoader folder.
