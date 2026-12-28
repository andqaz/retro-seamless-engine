# Retro Seamless Engine

**RSE 1.2.0 · Windows 11 x64 · Free for personal use**

[Interactive Half-Life comparison](https://andqaz.github.io/retro-seamless-engine/) · [Technical wiki](https://github.com/andqaz/retro-seamless-engine/wiki) · [License](LICENSE)

Use a game you already own. RSE keeps a per-game profile for rendering, display modes, controls, camera and frame pacing. The WinUI 3 launcher selects a route based on the executable and the features the renderer exposes. A local EXE does not automatically gain every engine-specific feature.

## What's new in 1.2.0

[![Half-Life in real time with RSE Contour](docs/images/contour-video.jpg)](https://youtu.be/E27AxPMgCiI)

[Watch the Half-Life walkthrough on YouTube](https://youtu.be/E27AxPMgCiI) · [Switch between captures](https://andqaz.github.io/retro-seamless-engine/#contour) · [Technical guide](docs/guide/Materials-and-Geometry.md)

- **RSE Contour** uses a small neural network trained on regions of classic and Valve HD models to guide selective smoothing. The character keeps its original skeleton and animation.
- **Curved level geometry** rounds eligible connected surfaces on pipes and moving mechanisms. Flat panels and hard corners have their own rejection checks.
- **Studio lighting and Clear** reduce bright facets on faces, false dark patches along counters and grain on finely patterned surfaces. The video also shows Lumen 2, moving shadows and cached neural textures.

These Half-Life improvements run in memory on the Studio OpenGL path. They leave the original map, model and texture files untouched. Valve HD is optional and must already be installed. Enable geometry and turn off split view to see mesh changes.

The wireframes below are diagnostic views. The piston and desk compare two RSE builds. Separate game captures can differ slightly in pose.

| Area | Before | After |
|---|---|---|
| The scientist | ![The scientist, Base mesh](docs/images/contour-scientist-before.jpg) Base mesh | ![The scientist, Contour](docs/images/contour-scientist-after.jpg) Contour |
| The Houndeye | ![The Houndeye, Base mesh](docs/images/contour-houndeye-before.jpg) Base mesh | ![The Houndeye, Contour](docs/images/contour-houndeye-after.jpg) Contour |
| The airlock piston | ![The airlock piston, Earlier RSE](docs/images/contour-piston-before.jpg) Earlier RSE | ![The airlock piston, Rounded BSP](docs/images/contour-piston-after.jpg) Rounded BSP |
| The security desk | ![The security desk, Earlier RSE](docs/images/contour-desk-before.jpg) Earlier RSE | ![The security desk, Corrected lighting](docs/images/contour-desk-after.jpg) Corrected lighting |

## Also introduced in 1.1.0

- Browse your games by cover on Home. Combine local, Steam and GOG filters and keep your preferred sort order between launches.
- Import games on a dedicated page. Pick the cover and banner independently from Steam, GOG, Wikipedia or local files.
- Find settings by tab, scroll through all control bindings on one page and toggle the FPS counter for each game.
- Use widescreen camera, sidebar and cursor corrections in supported builds of Emperor: Battle for Dune.
- On supported strategy renderers, RSE estimates local light from visible headlights, fires and flashes. The result depends on the scene and graphics profile.

## Clear profiles

Clear is for scenes where sharpening makes a wall look gritty or adds a bright outline to a sleeve. It reduces texture noise while keeping the lighting and texture upscaling available for your game.

Choose **Clean lighting** for a lighter touch. **Clean max** starts with Maximum, switches on noise reduction and sets detail, surface enhancement and recovery to zero. It also lowers the atmosphere setting from 80 to 48 when lighting is active. Use **Reduce texture noise** to tune a custom profile.

### [Half-Life — watch the comparison on YouTube](https://youtu.be/1_gkBRdLdls)

Compare the floor between the consoles, then the lettering and seams on the cabinets.

| Original | RSE | RSE + Clear |
| :---: | :---: | :---: |
| [![Half-Life Original](docs/images/clear-hl-original.jpg)](docs/images/clear-hl-original.jpg) | [![Half-Life RSE](docs/images/clear-hl-rse.jpg)](docs/images/clear-hl-rse.jpg) | [![Half-Life RSE + Clear](docs/images/clear-hl-clear.jpg)](docs/images/clear-hl-clear.jpg) |

### [Quake — watch the comparison on YouTube](https://youtu.be/iIUM33QAOp0)

Look at the stone arch and the light on the walkway. Enhanced is the official re-release. Both RSE runs use classic Quake.

| Original | Enhanced | RSE | RSE + Clear |
| :---: | :---: | :---: | :---: |
| [![Quake Original](docs/images/clear-quake-original.jpg)](docs/images/clear-quake-original.jpg) | [![Quake Enhanced](docs/images/clear-quake-enhanced.jpg)](docs/images/clear-quake-enhanced.jpg) | [![Quake RSE](docs/images/clear-quake-rse.jpg)](docs/images/clear-quake-rse.jpg) | [![Quake RSE + Clear](docs/images/clear-quake-clear.jpg)](docs/images/clear-quake-clear.jpg) |

These are separate gameplay recordings. Camera positions differ slightly. The lighting was rendered in game. Texture processing depends on the renderer and is unavailable on some games. [Switch between full-size captures on the website](https://andqaz.github.io/retro-seamless-engine/#clear).

Classic Quake can use the bundled RSE build of [Ironwail](https://github.com/andrei-drexler/ironwail). It uses your installed game data. Its license and corresponding source are in `modules/ports/quake/`. The Enhanced footage shows the official release on its own.

## RSE Lumen 2 in Half-Life

Look at the floor beside the desk and the walls near the monitors. Lumen 2 estimates the color and reach of each light, then carries some of that color into shadow via nearby surfaces.

| RSE Lumen · 1.0.3 | RSE Lumen 2 · 1.0.4 |
|:--|:--|
| [![Security desk, RSE Lumen · 1.0.3](docs/images/light-desk-classic.png)](docs/images/light-desk-classic.png) | [![Security desk, RSE Lumen 2 · 1.0.4](docs/images/light-desk-new.png)](docs/images/light-desk-new.png) |
| [![Control room, RSE Lumen · 1.0.3](docs/images/light-screens-classic.png)](docs/images/light-screens-classic.png) | [![Control room, RSE Lumen 2 · 1.0.4](docs/images/light-screens-new.png)](docs/images/light-screens-new.png) |

Both versions use the same Maximum settings and optional Valve HD models. Separate in-game captures at 1920 × 1080. Characters may move between shots. [Open the lighting gallery](https://andqaz.github.io/retro-seamless-engine/#lighting).

In Half-Life with Studio OpenGL, Maximum selects RSE Lumen 2. High keeps RSE Lumen. You can also switch lighting models in the graphics settings.

A small neural classifier scores potential emitters from texture statistics. The renderer combines these estimates with level lights and BSP visibility, estimates surface reflectance and roughness, and propagates diffuse light in three passes. Directional bounce and short volumetric samples approximate scattered light. Material colors and light sources can be misidentified.

This release also fixes a launcher startup crash while loading game icons. Local executable icons are now read off the UI thread.

## Half-Life in the same room

| Valve · RSE off | RSE Studio OpenGL |
|:--|:--|
| ![Security desk before](docs/images/desk-before.png) | ![Security desk after](docs/images/desk-after.png) |
| ![Scientist before](docs/images/scientist-before.png) | ![Scientist after](docs/images/scientist-after.png) |
| ![Control room before](docs/images/hall-before.png) | ![Control room after](docs/images/hall-after.png) |

Look at the guard’s uniform, the scientist’s cheek, then the shadows below the two walking characters. The comparison uses **classic models in both runs**, no HD pack, 1280 × 720. The control uses Valve rendering with `r_shadows 0` and RSE disabled. The second run uses Studio OpenGL. Animation can advance between captures. The brighter exposure is part of the combined result. [All five pairs and original PNGs](docs/guide/Half-Life.md).

## Download for Windows 11 x64

[Installer](https://github.com/andqaz/retro-seamless-engine/releases/download/v1.2.0/RSE-1.2.0-Setup-x64.exe) · [Portable ZIP](https://github.com/andqaz/retro-seamless-engine/releases/download/v1.2.0/RSE-1.2.0-win-x64.zip) · [SHA-256 checksums](https://github.com/andqaz/retro-seamless-engine/releases/download/v1.2.0/SHA256SUMS.txt)

**Already using 1.0.0?** Install 1.2.0 once or extract the ZIP over your portable copy with RSE closed. Starting with 1.0.1, open **Settings → Updates** to check manually or turn off automatic updates. RSE checks GitHub at startup and every six hours, verifies the signed release manifest and installer, and installs the update on exit when no game is running. Portable copies stay portable.

Both editions include the local Windows App Runtime, Visual C++ runtime and SDL3. The installer runs per user and preserves user-data on uninstall. For the portable edition, extract the entire folder before launch. The binaries are unsigned. Supply your own games, drivers and any game-specific prerequisites.

## Quick start

1. Install RSE, extract the portable ZIP to a writable directory, or [build from source](docs/guide/Building.md).
2. Open **RSE.exe → Library**. Select an installed Steam game, choose **Add a local game** (Ctrl+O), or import an RSE profile. Games and Steam credentials are never part of the distribution.
3. Start with **Original**, then try **Balanced**. Inspect the active effects below the banner. Change one setting at a time between launches.
4. Set the screen mode and frame cap. Check the control bindings before starting. Keep a backup of saves before preparing a working copy.
5. For a controlled comparison use the same save, camera and resolution. A captured input frame may already contain engine lighting. See [measurement notes](docs/guide/Half-Life.md).

## How it works

| System | What changes | Implementation |
|---|---|---|
| Compatibility | Selects native launch, working copy or a supported rendering module | [Launch paths](compat/launcher/run.cpp) |
| World lighting | BSP visibility, emissive surfaces, switchable light groups | [Room field](compat/goldsrc/room_field.hpp) |
| Character shadows | Uses animated Studio poses and world-space light directions | [Actor projection](compat/goldsrc/actor_shadow.hpp) |
| Surface reconstruction | Reuses eligible GPU textures and evaluates learned filters | [Material processing](compat/enhance/material_gl.cpp) |
| Frame processing | Spatial detail, temporal history, exposure and contour controls | [D3D11 passes](compat/enhance/neural_pass.hpp) |
| Geometry | Runtime Contour for Half-Life and separate pre-launch tools for supported formats | [Tessellation](compat/launcher/model_tessellation.cpp) |
| Controls | Native bindings, focused RTS camera keys, SDL3 gamepads | [Controls](compat/launcher/controls.cpp) |
| Frame pacing | QPC deadlines and frame-interval tracing | [Clock](compat/frame_clock.hpp) |
| Widescreen | Game-specific camera overrides, separate from resolution | [SAGE](compat/launcher/sage_camera.hpp) |
| Profiles | Versioned settings, recovery and portable artwork | [Storage](compat/launcher/profile_store.cpp) |

[Read the complete guide](docs/guide/Home.md) for renderer limits, camera and input setup, diagnostics, networking and rollback. Some paths are experimental. Use modified copies offline. RSE does not supply games, engine ports or a way around ownership checks.

## Terms

Source available for study under the [RSE Source Available License 1.1](LICENSE). Personal use is free. Commercial use, independent releases and resale require permission. This is a source-available project. Third-party components retain their own terms. Half-Life and the gameplay imagery belong to Valve. RSE is an independent project by Andrey Komarov.
