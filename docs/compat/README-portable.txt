RSE Compatibility Layer 1.0.0
Windows 11 x64
Copyright (c) 2026 Andrey Komarov
RSE Source Available License 1.1 — see LICENSE.txt before use.
Free for personal use. Source code available for study.
Third-party notices are in licenses/.
Choose Settings → Language and restart RSE. The default follows Windows.

Getting started
---------------
Extract the entire RSE folder to a writable location and open RSE.exe.
Keep the DLLs, resources, modules and licenses folders together.
The launcher includes Windows App Runtime, the Visual C++ runtime and SDL3.
No Python installation or virtual machine is required.

The library starts empty. You supply your games, any required game media,
licenses, engine ports and dependencies. Steam titles require Steam.
Use Add game (Ctrl+O) to select a local EXE or Steam library for an
installed Steam game. Ctrl+F searches names and executable filenames.
Enter opens the first matching profile. Esc clears a search.

Playing and comparing
---------------------
RSE Runtime Renderer uses the same surface, lighting and atmosphere
controls in the RSE OpenGL module, D3D7 to D3D9Ex bridge and D3D11 window
filter. Select Maximum for the strongest preset. Use Original to disable
processing. Native depth shading requires a readable scene depth buffer.
The window filter works from the displayed image alone.

Select GPU post-processing and Window filter before launching a game.
Use windowed or borderless SDR. Change profiles between launches.
With effects on and Split comparison off, Ctrl+F10 saves a frame pair.

Use Prepare & play when offered. This creates a separate working copy
under user-data\compat and requires free space. Launch original starts
the original local executable. A game may share settings and saves between
copies through Windows Documents or the registry.

Preparation profiles cover compatible installations of Generals, Zero Hour,
Emperor, Quake III, DOOM (UZDoom), Quake (Ironwail), Quake II (Yamagi),
Unreal Tournament 1999 (D3D9 renderer), Dune 2000 and Command & Conquer
(VanillaTD). Detection checks installation files. Engine ports, game data
and optional texture or model packs are not included.

When preparing a compatible Yamagi Quake II or Quake III copy, RSE can
build a local model pack from your files. For an existing copy without
a pack, use Prepare 3D models, then enable Smooth 3D models. Existing packs
are kept. Missing optional textures do not disable available models.
Local packs use separate mod saves and are not for direct server joins.

Start with Original or Balanced. Available controls depend on the profile.
The optional window filter uses Windows Graphics Capture and D3D11.
Use a windowed SDR game and a current graphics driver.

Frame reconstruction is optional. Classic keeps the previous processing.
Spatial uses one frame, a compact detail model and linear-light adjustment.
Temporal compares two frames and rejects unreliable matches. Pixel grid
smooths corners in games already displaying 2x2 pixel blocks. New modes are
experimental. Enable RSE Enhance and use the window filter or a supported
in-game OpenGL profile. Select Classic to revert. These modes preserve the
output resolution. They do not generate frames. Contact shading requires
a usable depth buffer and Geometry Enhance. A window capture has color only.
 Exclusive fullscreen,
HDR and protected windows may prevent capture or give incorrect colors.
If the output looks wrong, turn off Enhance. The overlay is hidden when
the game loses focus. Filter FPS is distinct from actual game FPS.
Use built-in graphics modules only for supported offline games. Check
multiplayer rules before using any modified game installation.
Use Export diagnostics on the game page for a local troubleshooting report.

Profiles, updates and rollback
------------------------------
Settings > Profile backups > Back up now saves the library and profiles.
Restore replaces all profiles. Backups do not contain game files, saves or
screenshots. Keep a separate copy of important saves. Profile files contain
local paths and may contain network settings. Keep them private.

1. Close games and RSE. Keep the old RSE folder and a copy of user-data.
2. Extract the new release into a separate folder. Copy the entire user-data
   folder into it before starting RSE.exe. Do not merge different libraries.
3. Check your library. Use Locate game for moved EXEs or Rescan Steam.
4. To roll back, close RSE and reopen the retained version with its original
   user-data. Save newer progress separately before switching versions.
   Never force an older version to overwrite newer profile data.

components.json records runtime versions and SHA-256 file hashes. Third-party
license notices are under licenses. The archive checksum is supplied separately.

Model tools
Settings > Model tools > Choose model saves a separate, smoothed model.
Supported inputs include GoldSrc Studio MDL v10, X-Ray skeletal OGF v4
(1 or 2 influences), rigid W3D meshes and selected KFS files with a matching
SKD in the source folder. Use the new copy in an offline mod with the expected
file name and matching companion files. No automatic installation or extraction.
The converter refuses to overwrite an existing model.

Optional official models (Half-Life, offline play)
In Geometry and detail, enable the official pack for Studio OpenGL.
GPU post-processing and world lighting must be enabled. RSE checks the
installed valve_hd/models files against the supported version before launch.
Absent, incomplete or unrecognized packs leave the game's own models in use.
Disable the switch to stop using the overlay on the next Studio launch.
The profile stores only your preference. Models are cached in rse_runtime
on your PC. RSE does not download or distribute Valve files. Other games
can use their supported RSE effects without this pack.

RSE Geometry Engine (experimental, offline play)
Choose Off, Balanced (same triangle count), High (up to 12.5% more triangles)
or Ultra (format limit) in the game profile. First launch prepares a separate
GoldSrc mod or a full local copy for each selected quality. Copies can have
separate saves. Keep enough disk space. Off starts the original installation.
For external games choose an EXE in a dedicated installation folder only.
Supported Steam profiles are Half-Life, Shadow of Chernobyl and Renegade.
Geometry runs separately from screen filters. KFS and W3D keep topology at
all levels. The TSV report lists processed files and skips. Unrecognized
resources and ambiguous names are not replaced. The cache checks file sizes
and timestamps. If the source changed, back up saves and move the old copy
before rebuilding. Do not use modified copies on multiplayer servers.
Ultra+ (Dense) subdivides compatible MDL and OGF triangles into up to four
faces. Check performance before using it for large scenes. The mode is
independent of the screen filter and is disabled by default.
