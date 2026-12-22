# Lumen and Penumbra in Half-Life

## From a level to a light field

The GoldSrc path reads local BSP30 nodes and luminous surfaces. On a map change, the room field traces visibility against the BSP. A lamp behind a wall should have a different influence from an unobstructed fixture. The Studio path can combine that spatial information with engine lighting. Color and intensity depend on the data available for the room.

For switchable groups the adapter compares the engine’s LightAtPoint response with a stable previous state in illuminated cells. This gives it evidence of a lamp switching even if the player is facing away. A bright painted texture is not necessarily a functioning light. External materials and scripted events can limit detection.

## Animated actors

Studio MDL v10 exposes bone matrices for the current pose. RSE projects the active parts using directions in world coordinates. A seated actor therefore supplies a different outline from a standing one. The projection is an approximation. Check contact below shoes and chairs, especially near steps and narrow platforms.

## Fixed objects

For supported static brush geometry the floor pass chooses a visible overhead source and clips the projection against floor faces at load time. The camera is not the light source. An RGB-only screen effect cannot use these invisible faces.

## How to test

Stand beside a stationary object and rotate the camera without moving it. Use a floor seam as a reference. Walk around the object, then toggle a nearby light. Compare the direction, contact and color separately. Report the map, renderer, save position and whether the change follows the camera or the light.

[Source extraction](../../compat/goldsrc/bsp_sources.hpp) · [Room field](../../compat/goldsrc/room_field.hpp) · [Switches](../../compat/goldsrc/light_switch.hpp) · [Actors](../../compat/goldsrc/actor_shadow.hpp) · [Fixed receivers](../../compat/goldsrc/floor_shadow.hpp)
