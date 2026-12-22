# Where each effect runs

| Route | Information available | Appropriate use |
|---|---|---|
| GoldSrc Studio OpenGL | Level geometry, character pose, texture and lighting hooks | Half-Life room lighting and projected shadows |
| Compatible OpenGL and legacy Direct3D modules | API calls and supported GPU surfaces, sometimes depth | Material filtering, presentation timing and scene processing |
| D3D11 window filter | The visible RGB frame and optional frame history | Games without a dedicated scene adapter |

The DirectDraw path includes an x86 client and a Direct3D 9Ex backend. The D3D8 and OpenGL modules have different entry points. Availability depends on executable architecture and renderer. An API name alone does not guarantee access to depth or animation.

## Detail — frame reconstruction

Spatial mode operates on the current image. The D3D11 path reuses intermediate analysis textures at multiple scales. This lets a pass evaluate local detail in the context of a broader region without sending the full frame to the CPU. Temporal mode also uses the previous frame. Moving edges can leave a trail when the two images disagree. Try spatial mode first for rapid camera movement. Pixel grid groups samples into 2× blocks for a deliberately coarse appearance.

GPU timing queries from prior frames can inform a budget decision without blocking the CPU. Hysteresis reduces repeated switching around a threshold. Measure this on your GPU. A filter consumes GPU time even when the reported FPS stays at the cap.

## Tuning by symptom

- **A bright outline on a dark edge** — reduce sharpness and recovery, then compare a stationary edge and a pan.
- **Shadows look flat** — lower shadow lift before adding contrast. Lift reveals dark tones and can erase depth cues.
- **Tiny patterns crawl** — reduce surface detail and try smoother mip transitions.
- **Menus look altered** — RGB processing can affect the entire image, including interface pixels.

Surface changes local texture response. Geometry in the image pass affects perceived relief. Atmosphere adjusts scene shading. Glow spreads bright highlights. These controls cannot produce an accurate shadow from an occluded light without additional scene data.

[Analysis buffers](../../compat/enhance/neural_pass.hpp) · [GPU budget](../../compat/enhance/history_budget.hpp) · [Legacy backend](../../src/rse/d3d.cpp)
