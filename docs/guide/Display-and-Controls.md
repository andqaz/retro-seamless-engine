# Vista and Input

## Resolution, framing and pointer alignment

Select the monitor’s current resolution first. Group modes by aspect ratio and check what the game accepts. For a 4:3 title on a 16:9 monitor, compare pillarboxing with a native widescreen camera. Stretching the image can distort circles. A camera override can change how much of the level is visible.

Generals and Zero Hour store camera data in a BIGF archive. The SAGE adapter reads the game settings and prepares a local INI override in a working copy. The original archive is left intact. Compare the distance between two fixed buildings and check the top and bottom of the viewport. If the cursor misses a button, restore the previous supported mode before adjusting mouse sensitivity.

## Keyboard and mouse

Where supported, RSE translates profile keys to the engine’s own names and writes bind and unbind commands. This allows the engine to handle movement, weapon changes and freelook. A console command from one engine is not portable to every game. If the card asks you to configure the game directly, use its input menu.

For supported strategy profiles the camera helper registers four keys only while that game is in focus. F8 restores normal commands for typing. Test chat, edge scrolling and selection after changing modes.

## Controllers

SDL3 normalizes controls by physical position across Xbox and PlayStation layouts. Choose the correct button labels and adjust dead zone until the camera stays still at rest. Digital trigger actions begin around one third of the travel. If a press fires twice, check for overlapping Steam Input, engine and RSE mappings.

[Bindings](../../compat/launcher/controls.cpp) · [Gamepad](../../compat/launcher/gamepad.cpp) · [Camera keys](../../compat/launcher/camera.cpp) · [SAGE camera](../../compat/launcher/sage_camera.hpp)
