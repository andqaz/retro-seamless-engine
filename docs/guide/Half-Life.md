# Half-Life lab

**RSE 1.2.0** · [Watch the full walkthrough](https://youtu.be/E27AxPMgCiI) · [Contour and lighting comparisons](https://andqaz.github.io/retro-seamless-engine/#contour)

## Archived lighting comparisons


[Move the divider on the live site](https://andqaz.github.io/retro-seamless-engine/). Select a scene and move the slider with the mouse, touch or arrow keys. Open the PNG links to examine the native pixels.

These are archived gameplay captures from two separate GoldSrc runs at **1280 × 720**. Both use classic character models. The control uses Valve rendering with RSE disabled and `r_shadows 0`. The comparison uses RSE Studio OpenGL. These are test views, not a claim that every installation starts with the same settings. Animation and light state may differ slightly.

## Security desk

Compare the helmet edge, the cheek under the visor and the vent slots. Capture ID `rse_desk`.

| Original | RSE |
|---|---|
| ![desk original](../images/desk-before.png) | ![desk RSE](../images/desk-after.png) |

## Scientist

The wall remains soft even where the face gains contrast. Look at the tie and ear. Capture ID `rse_view`.

| Original | RSE |
|---|---|
| ![scientist original](../images/scientist-before.png) | ![scientist RSE](../images/scientist-after.png) |

## Control room

Follow the floor seams across the shadows. Check how much brighter the white coats become. Capture ID `rse_match`.

| Original | RSE |
|---|---|
| ![hall original](../images/hall-before.png) | ![hall RSE](../images/hall-after.png) |

## Canteen

Compare chair contact and dark tiles. The white table is a useful check for lost highlight detail. Capture ID `rsecafe`.

| Original | RSE |
|---|---|
| ![canteen original](../images/canteen-before.png) | ![canteen RSE](../images/canteen-after.png) |

## Workstation

Inspect the dark backrest and cabinet edge. Observe the remaining low-poly silhouette. Capture ID `rse_guard`.

| Original | RSE |
|---|---|
| ![guard original](../images/guard-before.png) | ![guard RSE](../images/guard-after.png) |

## Capture your own pair

For the complete stack, take a screenshot in the original game, exit, then reload the same save with enhancements. Keep FOV, resolution, brightness, model pack and camera constant. For a screen-filter-only pair, enable GPU post-processing and Window filter in windowed or borderless SDR. Turn off Split comparison and press Ctrl+F10. That input may already include Studio lighting. Label it accordingly.
