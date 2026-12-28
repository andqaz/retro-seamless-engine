# RSE field guide

**Retro Seamless Engine 1.2.0 В· Windows 11 x64**

[Watch Half-Life with RSE Contour](https://youtu.be/E27AxPMgCiI) В· [Compare the new geometry](https://andqaz.github.io/retro-seamless-engine/#contour)

Start with a game you already own. Choose one question and follow it through the pipeline.

1. [Install, add a game and choose a profile](Getting-Started.md)
2. [Half-Life lab вЂ” five controlled comparisons](Half-Life.md)
3. [Renderer selection and the frame pipeline](Rendering.md)
4. [Surface reconstruction and geometry](Materials-and-Geometry.md)
5. [Lighting, moving shadows and static receivers](Lighting-and-Shadows.md)
6. [Widescreen cameras, mouse, keyboard and gamepads](Display-and-Controls.md)
7. [Frame pacing and performance measurement](Frame-Pacing.md)
8. [LAN diagnostics, backups and troubleshooting](Recovery-and-Network.md)
9. [Build the Windows application](Building.md)

### Which layer am I seeing?

```mermaid
flowchart TD
 A[Installed game] --> B[Game profile]
 B --> C[Launch configuration and input]
 B --> D[Optional preparation in a working copy]
 D --> E[Game engine]
 C --> E
 E --> F[Supported engine or API adapter]
 E --> G[Window capture]
 F --> H[Presentation]
 G --> I[RGB screen effects]
 I --> H
```

A feature can operate before launch, inside an engine adapter, or on the displayed frame. Comparing the input and output of the last step leaves earlier changes visible on both sides. Use two launches to measure the entire stack.

[Interactive demo](https://andqaz.github.io/retro-seamless-engine/) В· [Source and license](https://github.com/andqaz/retro-seamless-engine)
